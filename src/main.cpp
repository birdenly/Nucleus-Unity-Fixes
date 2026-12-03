#include "features.hpp"
#include <MinHook.h>
#include <atomic>
#include <tlhelp32.h>

namespace nuf {
namespace {

Invoke originalInvoke = nullptr;
std::atomic<bool> attempted{false};
std::atomic<bool> setupFinished{false};
std::atomic<bool> visualReady{false};
std::atomic<bool> started{false};
std::atomic<Domain*> activeDomain{nullptr};
thread_local bool inside = false;
ULONGLONG lastTick = 0;

bool callback(const Method* m) {
    if (api.method_get_param_count(m) != 0) return false;
    const char* n = api.method_get_name(m);
    if (!n) return false;
    return std::strcmp(n, "Update") == 0 || std::strcmp(n, "LateUpdate") == 0 ||
           std::strcmp(n, "FixedUpdate") == 0 || std::strcmp(n, "Awake") == 0 ||
           std::strcmp(n, "Start") == 0;
}

bool sceneEvent(const Method* m) {
    const char* n = api.method_get_name(m);
    if (!n || std::strcmp(n, "Internal_ActiveSceneChanged") != 0) return false;
    auto c = api.method_get_class(m);
    if (!c) return false;
    const char* cn = api.class_get_name(c);
    const char* ns = api.class_get_namespace(c);
    return cn && ns && std::strcmp(cn, "SceneManager") == 0 &&
           std::strcmp(ns, "UnityEngine.SceneManagement") == 0;
}

Object* onInvoke(const Method* m, void* obj, void** args, Object** exception) {
    if (inside || !m) return originalInvoke(m, obj, args, exception);
    if (api.isMono() && visualReady.load() && GetCurrentThreadId() == mainThread.load() &&
        api.domain_get() != activeDomain.load()) {
        visualReady.store(false);
        error("MONO_DOMAIN_CHANGED: visual metadata invalidated; restart the game to reinitialize this plugin");
    }

    struct Guard { Guard() { inside = true; } ~Guard() { inside = false; } } guard;
    bool tick = false;
    try {
        bool scene = sceneEvent(m);
        bool message = callback(m);
        if (!attempted.load() && (scene || message)) {
            DWORD known = mainThread.load();
            if (!known) { known = unityWindowThread(); if (known) mainThread.store(known); }
            if (!known && scene) { known = GetCurrentThreadId(); mainThread.store(known); }
            if (known && known == GetCurrentThreadId()) installRuntime(scene);
        }
        tick = message && visualReady.load() && GetCurrentThreadId() == mainThread.load();
    } catch (const std::exception& ex) {
        error(std::string("Runtime callback setup: ") + ex.what());
    }

    bool quitting = false;
    auto owner = api.method_get_class(m);
    if (owner) {
        const char* ns = api.class_get_namespace(owner);
        const char* cn = api.class_get_name(owner);
        const char* mn = api.method_get_name(m);
        if (ns && cn && mn &&
            std::strcmp(ns, "UnityEngine") == 0 &&
            std::strcmp(cn, "Application") == 0) {
            quitting = std::strcmp(mn, "Internal_ApplicationQuit") == 0;
        }
    }
    if (quitting) flushPrefs();

    auto result = originalInvoke(m, obj, args, exception);

    if (quitting) flushPrefs();

    if (tick && (!exception || !*exception)) {
        auto now = GetTickCount64();
        if (now - lastTick >= 10) {
            lastTick = now;
            try {
                Root root(result);
                visualTick();
                result = root.get();
            } catch (const std::exception& ex) {
                visualReady.store(false);
                error(std::string("Visual callback stopped: ") + ex.what());
            }
        }
    }
    return result;
}

void loadExtraDlls() {
    for (const auto& value : config.dlls) {
        auto p = fs::path(wide(value));
        if (p.is_relative()) p = baseDir / p;
        p = fs::absolute(p).lexically_normal();
        HMODULE h = LoadLibraryExW(p.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!h) error("Extra DLL failed: " + utf8(p.wstring()) + " Win32=" + std::to_string(GetLastError()));
        else log("Extra DLL loaded: " + utf8(p.wstring()));
    }
}

HMODULE findMonoRuntime(bool scan) {
    for (auto name : {L"mono-2.0-bdwgc.dll", L"mono-2.0-sgen.dll", L"mono.dll", L"monosgen-2.0.dll", L"mono-2.0.dll"}) {
        auto h = GetModuleHandleW(name);
        if (h && GetProcAddress(h, "mono_runtime_invoke") && GetProcAddress(h, "mono_domain_get")) return h;
    }
    if (!scan) return nullptr;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, GetCurrentProcessId());
    if (snapshot == INVALID_HANDLE_VALUE) return nullptr;
    MODULEENTRY32W entry{};
    entry.dwSize = sizeof entry;
    HMODULE found = nullptr;
    if (Module32FirstW(snapshot, &entry)) {
        do {
            if (GetProcAddress(entry.hModule, "mono_runtime_invoke") && GetProcAddress(entry.hModule, "mono_domain_get")) {
                found = entry.hModule;
                break;
            }
        } while (Module32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return found;
}

HMODULE findIl2CppRuntime() {
    auto h = GetModuleHandleW(L"GameAssembly.dll");
    if (h && GetProcAddress(h, "il2cpp_runtime_invoke") && GetProcAddress(h, "il2cpp_domain_get")) return h;
    return nullptr;
}

DWORD WINAPI worker(void*) {
    struct BootstrapLogGuard { ~BootstrapLogGuard() { try { openLog(false); } catch (...) {} } } bootstrapLogGuard;
    try {
        // Pin for process lifetime: live hooks cannot safely survive FreeLibrary.
        HMODULE pinned = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                reinterpret_cast<LPCWSTR>(&worker), &pinned))
            return 1;

        baseDir = fs::current_path();
        log("NucleusUnityFixes 1.0.0 ("
#ifdef _WIN64
            "x64"
#else
            "x86"
#endif
            "); unified Mono + IL2CPP ASI");
        log("Base directory: " + utf8(baseDir.wstring()));

        config = parseArgs(commandLine());
        log("CONFIG: " + std::to_string(config.width) + "x" + std::to_string(config.height) +
            " aspect=" + std::to_string(config.aspect) + " fov=" + std::to_string(config.fov) +
            " fps=" + std::to_string(config.fps) + " screenLock=" + std::to_string(config.screenLock) +
            " uiAuto=" + std::to_string(config.uiAuto) + " uiScale=" + std::to_string(config.uiScale) +
            " player=" + config.player);

        HMODULE mod = nullptr;
        RuntimeKind detected = RuntimeKind::None;
        for (unsigned i = 0; i < 1200 && !mod; ++i) {
            if ((mod = findIl2CppRuntime()) != nullptr) {
                detected = RuntimeKind::Il2Cpp;
                break;
            }
            if ((mod = findMonoRuntime(i % 20 == 0)) != nullptr) {
                detected = RuntimeKind::Mono;
                break;
            }
            Sleep(50);
        }
        if (!mod)
            throw std::runtime_error("No Unity Mono or IL2CPP runtime loaded within 60 seconds");

        wchar_t modulePath[32768]{};
        if (GetModuleFileNameW(mod, modulePath, 32768))
            log(std::string(detected == RuntimeKind::Mono ? "MONO_RUNTIME: " : "IL2CPP_RUNTIME: ") + utf8(modulePath));

        bool loaded = (detected == RuntimeKind::Mono) ? api.loadMono(mod) : api.loadIl2Cpp(mod);
        if (!loaded) return 1;

        auto mh = MH_Initialize();
        if (mh != MH_OK && mh != MH_ERROR_ALREADY_INITIALIZED)
            throw std::runtime_error(MH_StatusToString(mh));

        auto target = reinterpret_cast<void*>(api.invoke);
        mh = MH_CreateHook(target, reinterpret_cast<void*>(&onInvoke), reinterpret_cast<void**>(&originalInvoke));
        if (mh != MH_OK) throw std::runtime_error(std::string("runtime_invoke hook: ") + MH_StatusToString(mh));
        api.invoke = originalInvoke; // Internal calls use the trampoline, never recurse into the hook.
        mh = MH_EnableHook(target);
        if (mh != MH_OK) throw std::runtime_error(std::string("Enable runtime_invoke: ") + MH_StatusToString(mh));

        status.fetch_or(FrameHookReady);
        log("FRAME_HOOK_READY: waiting for a Unity SceneManager/main-thread callback");
        loadExtraDlls();

        for (unsigned i = 0; i < 1200 && !(status.load() & FirstTick); ++i) {
            if (setupFinished.load() && !(status.load() & RuntimeReady)) break;
            Sleep(50);
        }
        if (setupFinished.load() && !(status.load() & RuntimeReady)) {
            error("INITIALIZATION_FAILED: Unity callback received; runtime setup failed. See setup error above");
            return 1;
        }
        if (!(status.load() & RuntimeReady))
            error("No supported Unity main-thread callback in 60s; fixes are not active");
        else if (!(status.load() & FirstTick)) {
            status.fetch_or(VisualPartial);
            log("NO_FRAME_CALLBACK: no visual updates observed in 60s; saves may still be active");
        }
        return 0;
    } catch (const std::exception& ex) {
        error(ex.what());
        return 1;
    } catch (...) {
        error("Unexpected bootstrap failure");
        return 1;
    }
}

bool isIgnoredHelperProcess() {
    wchar_t exePath[MAX_PATH * 2]{};
    DWORD n = GetModuleFileNameW(nullptr, exePath, DWORD(std::size(exePath)));
    if (!n || n >= std::size(exePath)) return false;
    const wchar_t* name = exePath;
    for (const wchar_t* p = exePath; *p; ++p)
        if (*p == L'\\' || *p == L'/') name = p + 1;
    return _wcsnicmp(name, L"UnityCrashHandler", 17) == 0 ||
           _wcsnicmp(name, L"CrashReport", 11) == 0;
}

} // namespace

void installRuntime(bool earlyScene) {
    if (attempted.exchange(true)) return;
    openLog(true);
    wchar_t exePath[32768]{};
    GetModuleFileNameW(nullptr, exePath, 32768);
    log("LOG_SESSION_BEGIN: Unity callback confirmed (" +
        std::string(api.isMono() ? "Mono" : "IL2CPP") + "); executable=" + utf8(exePath));
    struct SetupGuard { ~SetupGuard() { setupFinished.store(true); } } setupGuard;

    if (!earlyScene) {
        status.fetch_or(LateAttach);
        log("LATE_ATTACH: scene initialization event was missed; earlier save reads/writes cannot be redirected retroactively");
    }
    log("Runtime setup on Unity thread " + std::to_string(GetCurrentThreadId()));

    if (!api.domain_get()) { error("Unity runtime domain unavailable"); return; }
    if (api.isMono()) activeDomain.store(api.domain_get());

    auto app = api.klass("UnityEngine", "Application");
    auto version = api.method(app, "get_unityVersion", {}, "System.String", true);
    if (version) {
        Root value(api.call(version));
        auto text = api.str(reinterpret_cast<String*>(value.get()));
        log("Unity version: " + text);
        auto dot = text.find('.');
        int major = std::stoi(text.substr(0, dot));
        int minMajor = api.isMono() ? 5 : 2019;
        if (major < minMajor) {
            error("Unity before " + std::to_string(minMajor) + " is outside the supported target for this backend");
            return;
        }
    } else {
        auto ver = api.method(app, "get_unityVersionVer", {}, "System.Int32", true);
        auto maj = api.method(app, "get_unityVersionMaj", {}, "System.Int32", true);
        if (ver && maj)
            log("UNITY_VERSION_COMPONENTS: Ver=" + std::to_string(unbox<int>(api.call(ver))) +
                " Maj=" + std::to_string(unbox<int>(api.call(maj))) + "; string getter stripped");
        else
            log("Unity version metadata unavailable; ABI compatibility must be verified in this game");
    }

    if (!installPrefs()) return;
    discoverVisuals();
    status.fetch_or(RuntimeReady);
    visualReady.store(true);
    log("RUNTIME_READY");
}

bool start() noexcept {
    if (started.exchange(true)) return true;
    HANDLE thread = CreateThread(nullptr, 0, worker, nullptr, 0, nullptr);
    if (!thread) { started.store(false); status.fetch_or(Error); return false; }
    CloseHandle(thread);
    status.fetch_or(Started);
    return true;
}

} // namespace nuf

extern "C" __declspec(dllexport) unsigned __cdecl NUF_GetStatus() { return nuf::status.load(); }
extern "C" __declspec(dllexport) const char* __cdecl NUF_GetVersion() {
#ifdef _WIN64
    return "1.0.0-unified-x64";
#else
    return "1.0.0-unified-x86";
#endif
}
extern "C" __declspec(dllexport) BOOL __cdecl NUF_Initialize() { return nuf::start() ? TRUE : FALSE; }

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_DETACH && reserved) nuf::closeLogForExit();
    if (reason == DLL_PROCESS_ATTACH) {
        if (nuf::isIgnoredHelperProcess()) return TRUE;
        nuf::selfModule = h;
        // Static CRT / thread_local may require thread notifications. Do not disable them.
        // No joins, runtime calls, filesystem operations or LoadLibrary under loader lock.
        return nuf::start() ? TRUE : FALSE;
    }
    return TRUE;
}
