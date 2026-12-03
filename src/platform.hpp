#pragma once
#include <windows.h>
#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>
#include "core.hpp"
namespace nuf {
namespace fs = std::filesystem;
enum Status : unsigned {
    Started        = 1,
    RuntimeReady   = 2,
    FrameHookReady = 4,
    FirstTick      = 8,
    SavesReady     = 16,
    LateAttach     = 32,
    Error          = 64,
    VisualPartial  = 128
};
extern std::atomic<unsigned> status;
extern std::atomic<DWORD> mainThread;
extern Config config;
extern fs::path baseDir;
extern HMODULE selfModule;
std::string utf8(const std::wstring& text);
std::wstring wide(const std::string& text);
void openLog(bool confirmedUnitySession);
void closeLogForExit() noexcept;
void log(const std::string& message) noexcept;
void error(const std::string& message) noexcept;
void atomicWrite(const fs::path& path, const std::string& bytes);
std::vector<std::string> commandLine();
bool executable(const void* p);
DWORD unityWindowThread();
}
