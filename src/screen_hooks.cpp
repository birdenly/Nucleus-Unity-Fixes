#include "screen_hooks.hpp"
#include <MinHook.h>
#include <map>
#include <set>
#include <vector>

namespace nuf {

thread_local bool screenWriteAllowed = false;

namespace {

struct Refresh { uint32_t numerator, denominator; };

std::atomic<bool> bypass{true};
std::atomic<unsigned> observed{0};
unsigned installed = 0;

bool allow(unsigned bit, const char* name) noexcept {
    if (bypass.load() || screenWriteAllowed) return true;
    try {
        if (!(observed.fetch_or(bit) & bit))
            log(std::string("SCREEN_REQUEST_BLOCKED: ") + name);
    } catch (...) {}
    return false;
}

// --- Mono InternalCall detours (no hidden MethodInfo* parameter) ---
namespace mono_hooks {
using Enum4        = void (*)(int, int, int, int);
using EnumRate     = void (*)(int, int, int, Refresh);
using EnumInjected = void (*)(int, int, int, Refresh*);
using Bool4        = void (*)(int, int, bool, int);
using SetMode      = void (*)(int);
using SetFull      = void (*)(bool);

Enum4 enum4 = nullptr;
EnumRate enumRate = nullptr;
EnumInjected enumInjected = nullptr;
Bool4 bool4 = nullptr;
SetMode setMode = nullptr;
SetFull setFull = nullptr;

void onEnum4(int w, int h, int mode, int rate) { if (allow(1, "SetResolution(enum,int)")) enum4(w, h, mode, rate); }
void onEnumRate(int w, int h, int mode, Refresh rate) { if (allow(2, "SetResolution(enum,RefreshRate)")) enumRate(w, h, mode, rate); }
void onInjected(int w, int h, int mode, Refresh* rate) { if (allow(4, "SetResolution_Injected")) enumInjected(w, h, mode, rate); }
void onBool4(int w, int h, bool full, int rate) { if (allow(8, "SetResolution(bool,int)")) bool4(w, h, full, rate); }
void onMode(int mode) { if (allow(16, "set_fullScreenMode")) setMode(mode); }
void onFull(bool full) { if (allow(32, "set_fullScreen")) setFull(full); }
}

// --- IL2CPP MethodInfo::methodPointer detours (trailing const Method*) ---
namespace il2cpp_hooks {
using Enum3    = void (*)(int, int, int, const Method*);
using Enum4    = void (*)(int, int, int, int, const Method*);
using EnumRate = void (*)(int, int, int, Refresh, const Method*);
using Bool3    = void (*)(int, int, bool, const Method*);
using Bool4    = void (*)(int, int, bool, int, const Method*);
using SetMode  = void (*)(int, const Method*);
using SetFull  = void (*)(bool, const Method*);

Enum3 enum3 = nullptr;
Enum4 enum4 = nullptr;
EnumRate enumRate = nullptr;
Bool3 bool3 = nullptr;
Bool4 bool4 = nullptr;
SetMode setMode = nullptr;
SetFull setFull = nullptr;

void onEnum3(int w, int h, int mode, const Method* m) { if (allow(1, "SetResolution(enum,3)")) enum3(w, h, mode, m); }
void onEnum4(int w, int h, int mode, int rate, const Method* m) { if (allow(2, "SetResolution(enum,int)")) enum4(w, h, mode, rate, m); }
void onEnumRate(int w, int h, int mode, Refresh rate, const Method* m) { if (allow(4, "SetResolution(enum,RefreshRate)")) enumRate(w, h, mode, rate, m); }
void onBool3(int w, int h, bool full, const Method* m) { if (allow(8, "SetResolution(bool,3)")) bool3(w, h, full, m); }
void onBool4(int w, int h, bool full, int rate, const Method* m) { if (allow(16, "SetResolution(bool,int)")) bool4(w, h, full, rate, m); }
void onMode(int mode, const Method* m) { if (allow(32, "set_fullScreenMode")) setMode(mode, m); }
void onFull(bool full, const Method* m) { if (allow(64, "set_fullScreen")) setFull(full, m); }
}

void installScreenHooksMono(Class* screen) {
    struct Hook { void* target; void* detour; void** original; std::string name; };
    std::vector<Hook> hooks;
    auto add = [&](Class* cls, const char* name, std::initializer_list<const char*> params, void* detour, void** original) {
        auto m = api.method(cls, name, params, "System.Void", true);
        auto ptr = internalCallPointer(m);
        if (ptr) hooks.push_back({ptr, detour, original, name});
    };

    // Recent Unity routes Screen through EditorScreen; inspect both containers.
    for (auto c : {screen, api.klass("UnityEngine", "EditorScreen")}) {
        if (!c) continue;
        add(c, "SetResolution", {"System.Int32", "System.Int32", "UnityEngine.FullScreenMode", "System.Int32"}, reinterpret_cast<void*>(&mono_hooks::onEnum4), reinterpret_cast<void**>(&mono_hooks::enum4));
        add(c, "SetResolution", {"System.Int32", "System.Int32", "UnityEngine.FullScreenMode", "UnityEngine.RefreshRate"}, reinterpret_cast<void*>(&mono_hooks::onEnumRate), reinterpret_cast<void**>(&mono_hooks::enumRate));
        add(c, "SetResolution_Injected", {"System.Int32", "System.Int32", "UnityEngine.FullScreenMode", "UnityEngine.RefreshRate&"}, reinterpret_cast<void*>(&mono_hooks::onInjected), reinterpret_cast<void**>(&mono_hooks::enumInjected));
        add(c, "SetResolution", {"System.Int32", "System.Int32", "System.Boolean", "System.Int32"}, reinterpret_cast<void*>(&mono_hooks::onBool4), reinterpret_cast<void**>(&mono_hooks::bool4));
        add(c, "set_fullScreenMode", {"UnityEngine.FullScreenMode"}, reinterpret_cast<void*>(&mono_hooks::onMode), reinterpret_cast<void**>(&mono_hooks::setMode));
        add(c, "set_fullScreen", {"System.Boolean"}, reinterpret_cast<void*>(&mono_hooks::onFull), reinterpret_cast<void**>(&mono_hooks::setFull));
    }

    std::set<void*> targets;
    std::set<void**> slots;
    std::map<void*, void*> signatures;
    std::set<void*> ambiguous;
    for (const auto& h : hooks) {
        auto entry = signatures.emplace(h.target, h.detour);
        if (!entry.second && entry.first->second != h.detour) ambiguous.insert(h.target);
    }

    unsigned resolutionHooks = 0;
    for (auto& h : hooks) {
        if (ambiguous.count(h.target)) {
            status.fetch_or(VisualPartial);
            log("SCREEN_HOOK_UNAVAILABLE: ambiguous native signature for " + h.name);
            continue;
        }
        if (targets.count(h.target)) continue;
        if (slots.count(h.original)) {
            status.fetch_or(VisualPartial);
            log("SCREEN_HOOK_UNAVAILABLE: multiple targets for " + h.name);
            continue;
        }
        auto result = MH_CreateHook(h.target, h.detour, h.original);
        if (result == MH_OK) result = MH_EnableHook(h.target);
        if (result == MH_OK) {
            targets.insert(h.target);
            slots.insert(h.original);
            ++installed;
            if (h.name.find("SetResolution") == 0) ++resolutionHooks;
        } else {
            status.fetch_or(VisualPartial);
            log("SCREEN_HOOK_UNAVAILABLE: " + h.name + " " + MH_StatusToString(result));
        }
    }
    if (!resolutionHooks) {
        status.fetch_or(VisualPartial);
        log("SCREEN_LOCK_PARTIAL: no compatible resolution InternalCall; initial apply only for resolution");
    }
    log("SCREEN_LOCK_READY: " + std::to_string(installed) + " Mono InternalCall hooks; waiting for initial screen setup");
}

void installScreenHooksIl2Cpp(Class* screen) {
    struct Hook { void* target; void* detour; void** original; std::string name; };
    std::vector<Hook> hooks;
    auto add = [&](const char* name, std::initializer_list<const char*> params, void* detour, void** original) {
        auto m = api.method(screen, name, params, "System.Void", true);
        if (!m) return;
        auto target = methodPointer(m);
        if (!target) {
            status.fetch_or(VisualPartial);
            log(std::string("SCREEN_HOOK_UNAVAILABLE: ") + name);
            return;
        }
        hooks.push_back({target, detour, original, name});
    };

    add("SetResolution", {"System.Int32", "System.Int32", "UnityEngine.FullScreenMode"}, reinterpret_cast<void*>(&il2cpp_hooks::onEnum3), reinterpret_cast<void**>(&il2cpp_hooks::enum3));
    add("SetResolution", {"System.Int32", "System.Int32", "UnityEngine.FullScreenMode", "System.Int32"}, reinterpret_cast<void*>(&il2cpp_hooks::onEnum4), reinterpret_cast<void**>(&il2cpp_hooks::enum4));
    add("SetResolution", {"System.Int32", "System.Int32", "UnityEngine.FullScreenMode", "UnityEngine.RefreshRate"}, reinterpret_cast<void*>(&il2cpp_hooks::onEnumRate), reinterpret_cast<void**>(&il2cpp_hooks::enumRate));
    add("SetResolution", {"System.Int32", "System.Int32", "System.Boolean"}, reinterpret_cast<void*>(&il2cpp_hooks::onBool3), reinterpret_cast<void**>(&il2cpp_hooks::bool3));
    add("SetResolution", {"System.Int32", "System.Int32", "System.Boolean", "System.Int32"}, reinterpret_cast<void*>(&il2cpp_hooks::onBool4), reinterpret_cast<void**>(&il2cpp_hooks::bool4));
    add("set_fullScreenMode", {"UnityEngine.FullScreenMode"}, reinterpret_cast<void*>(&il2cpp_hooks::onMode), reinterpret_cast<void**>(&il2cpp_hooks::setMode));
    add("set_fullScreen", {"System.Boolean"}, reinterpret_cast<void*>(&il2cpp_hooks::onFull), reinterpret_cast<void**>(&il2cpp_hooks::setFull));

    std::multiset<void*> addresses;
    for (const auto& h : hooks) addresses.insert(h.target);
    unsigned active = 0;
    for (auto& h : hooks) {
        if (addresses.count(h.target) != 1) {
            status.fetch_or(VisualPartial);
            log("SCREEN_HOOK_UNAVAILABLE: shared address; all aliases skipped");
            continue;
        }
        auto result = MH_CreateHook(h.target, h.detour, h.original);
        if (result == MH_OK) result = MH_EnableHook(h.target);
        if (result == MH_OK) ++active;
        else {
            status.fetch_or(VisualPartial);
            log("SCREEN_HOOK_UNAVAILABLE: " + h.name + " " + MH_StatusToString(result));
        }
    }
    installed = active;
    if (!active) status.fetch_or(VisualPartial);
    log("SCREEN_LOCK_READY: " + std::to_string(active) + " IL2CPP method hooks; waiting for initial screen setup");
}

} // namespace

void installScreenHooks(Class* screen) {
    if (!config.screenLock) {
        log("SCREEN_LOCK_DISABLED: initial apply only");
        return;
    }
    if (api.isMono()) installScreenHooksMono(screen);
    else installScreenHooksIl2Cpp(screen);
}

void armScreenHooks() {
    if (installed && bypass.exchange(false))
        log("SCREEN_LOCK_ARMED: blocking intercepted game requests; no resize loop");
}

}
