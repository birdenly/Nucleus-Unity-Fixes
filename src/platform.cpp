#include "platform.hpp"
#include <shellapi.h>
#include <stdexcept>
#include <vector>
namespace nuf {
std::atomic<unsigned> status{0};
std::atomic<DWORD> mainThread{0};
Config config;
fs::path baseDir;
HMODULE selfModule = nullptr;
static std::mutex logMutex;
static HANDLE logFile = INVALID_HANDLE_VALUE;
static bool logOpened = false;
static std::vector<std::string> pendingLog;

std::string utf8(const std::wstring& s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    if (!n) throw std::runtime_error("Invalid UTF-16");
    std::string out(n, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s.data(), int(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), nullptr, 0);
    if (!n) throw std::runtime_error("Invalid UTF-8");
    std::wstring out(n, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), out.data(), n);
    return out;
}

void openLog(bool confirmedUnitySession) {
    std::lock_guard<std::mutex> lock(logMutex);
    if (logOpened) return;
    logOpened = true;
    // Only a verified Unity main-thread callback may clear the previous session.
    // Loader/helper processes and bootstrap failures can append, never truncate.
    const wchar_t* filename = L"NucleusUnityFixes.log";
    const DWORD access = confirmedUnitySession ? GENERIC_WRITE : FILE_APPEND_DATA;
    const DWORD creation = confirmedUnitySession ? CREATE_ALWAYS : OPEN_ALWAYS;
    wchar_t modulePath[32768]{};
    DWORD pathLength = selfModule ? GetModuleFileNameW(selfModule, modulePath, 32768) : 0;
    if (!pathLength || pathLength >= 32768) {
        OutputDebugStringW(L"[NUF] Cannot resolve DLL directory for log\n");
        return;
    }
    logFile = CreateFileW((fs::path(modulePath).parent_path() / filename).c_str(),
                          access, FILE_SHARE_READ, nullptr, creation,
                          FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
    if (logFile == INVALID_HANDLE_VALUE) {
        OutputDebugStringW(L"[NUF] Cannot open log beside DLL; no alternate log path used\n");
    } else {
        DWORD written = 0;
        for (const auto& line : pendingLog)
            WriteFile(logFile, line.data(), DWORD(line.size()), &written, nullptr);
        FlushFileBuffers(logFile);
    }
    pendingLog.clear();
}

void closeLogForExit() noexcept {
    // Process-detach path: no mutex, allocation or C++ logging under loader lock.
    if (logFile != INVALID_HANDLE_VALUE) {
        static const char end[] = "[NUF] PROCESS_EXIT: closing log without truncation\r\n";
        DWORD written = 0;
        WriteFile(logFile, end, sizeof(end) - 1, &written, nullptr);
        FlushFileBuffers(logFile);
        CloseHandle(logFile);
        logFile = INVALID_HANDLE_VALUE;
    }
}

void log(const std::string& message) noexcept {
    DWORD savedErr = GetLastError();
    try {
        std::lock_guard<std::mutex> lock(logMutex);
        std::string line = "[NUF " + std::to_string(GetTickCount64()) +
                           " P" + std::to_string(GetCurrentProcessId()) +
                           " T" + std::to_string(GetCurrentThreadId()) + "] " + message + "\r\n";
        OutputDebugStringA(line.c_str());
        if (logFile != INVALID_HANDLE_VALUE) {
            DWORD written;
            WriteFile(logFile, line.data(), DWORD(line.size()), &written, nullptr);
            FlushFileBuffers(logFile);
        } else if (!logOpened && pendingLog.size() < 256) {
            pendingLog.push_back(line);
        }
    } catch (...) {}
    SetLastError(savedErr);
}

void error(const std::string& msg) noexcept {
    status.fetch_or(Error);
    log("ERROR: " + msg);
}

std::vector<std::string> commandLine() {
    int n = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &n);
    if (!argv) throw std::runtime_error("CommandLineToArgvW failed");
    std::vector<std::string> result;
    try {
        for (int i = 0; i < n; ++i) result.push_back(utf8(argv[i]));
    } catch (...) {
        LocalFree(argv);
        throw;
    }
    LocalFree(argv);
    return result;
}

void atomicWrite(const fs::path& path, const std::string& bytes) {
    // Caller serializes writers and owns the player-folder lock.
    auto tmp = path;
    tmp += L".tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        throw std::runtime_error("Cannot create temporary prefs file, Win32=" + std::to_string(GetLastError()));
    DWORD count = 0;
    bool ok = bytes.size() <= MAXDWORD &&
              WriteFile(f, bytes.data(), DWORD(bytes.size()), &count, nullptr) &&
              count == bytes.size() &&
              FlushFileBuffers(f);
    DWORD e = GetLastError();
    CloseHandle(f);
    if (ok) {
        ok = MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
        e = GetLastError();
    }
    if (!ok) {
        DeleteFileW(tmp.c_str());
        throw std::runtime_error("Cannot commit prefs file, Win32=" + std::to_string(e));
    }
}

bool executable(const void* p) {
    MEMORY_BASIC_INFORMATION m{};
    if (!p || !VirtualQuery(p, &m, sizeof m) || m.State != MEM_COMMIT || (m.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
        return false;
    return (m.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
}

static BOOL CALLBACK enumWindow(HWND h, LPARAM result) {
    DWORD pid = 0;
    DWORD tid = GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;
    wchar_t c[128]{};
    GetClassNameW(h, c, 128);
    if (wcscmp(c, L"UnityWndClass") == 0) {
        *reinterpret_cast<DWORD*>(result) = tid;
        return FALSE;
    }
    return TRUE;
}

DWORD unityWindowThread() {
    DWORD t = 0;
    EnumWindows(enumWindow, reinterpret_cast<LPARAM>(&t));
    return t;
}
}
