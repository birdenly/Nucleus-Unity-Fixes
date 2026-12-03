#include "features.hpp"
#include "span_bridge.hpp"
#include "prefs_state.hpp"
#include <MinHook.h>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace nuf {
namespace {

std::mutex prefsMutex;
PrefsState prefs;
PrefsData& data = prefs.data;
fs::path prefsPath;
std::string savePath;
HANDLE saveLock = INVALID_HANDLE_VALUE;
std::atomic<unsigned> observed{0};

void hit(unsigned bit, const char* name) noexcept {
    try {
        if (!(observed.fetch_or(bit) & bit))
            log(std::string("SAVE_HOOK_HIT: ") + name);
    } catch (...) {}
}

void flush() {
    prefs.flush([](const std::string& bytes) {
        if (bytes.size() > 16 * 1024 * 1024)
            throw std::runtime_error("prefs.json exceeds the 16 MiB persistence limit");
        atomicWrite(prefsPath, bytes);
    });
}

template <class F>
bool edit(F operation) noexcept {
    try {
        std::lock_guard<std::mutex> lock(prefsMutex);
        operation();
        return true;
    } catch (const std::exception& ex) {
        error(std::string("PlayerPrefs write failed (no fallback to shared prefs): ") + ex.what());
        return false;
    } catch (...) {
        error("PlayerPrefs write failed");
        return false;
    }
}

template <class T>
T read(String* key, T fallback) noexcept {
    try {
        std::lock_guard<std::mutex> lock(prefsMutex);
        return data.get(api.str(key), fallback);
    } catch (...) {
        error("PlayerPrefs read failed");
        return fallback;
    }
}

// --- Mono InternalCall detours ---
namespace mono_prefs {
int32_t setI(String* k, int v) { hit(4, "SetInt"); return edit([&] { prefs.set(api.str(k), v); }) ? 1 : 0; }
int32_t setF(String* k, float v) { hit(16, "SetFloat"); return edit([&] { prefs.set(api.str(k), v); }) ? 1 : 0; }
int32_t setS(String* k, String* v) { hit(64, "SetString"); return edit([&] { prefs.set(api.str(k), v ? api.str(v) : std::string{}); }) ? 1 : 0; }
int getI(String* k, int d) { hit(2, "GetInt"); return read(k, d); }
float getF(String* k, float d) { hit(8, "GetFloat"); return read(k, d); }
String* getS(String* k, String* d) {
    hit(32, "GetString");
    try {
        std::lock_guard<std::mutex> lock(prefsMutex);
        auto key = api.str(k);
        if (!data.strings.contains(key)) return d;
        return api.string(data.get(key, std::string{}));
    } catch (...) { error("PlayerPrefs string read failed"); return d; }
}
int32_t has(String* k) {
    hit(128, "HasKey");
    try { std::lock_guard<std::mutex> lock(prefsMutex); return data.has(api.str(k)) ? 1 : 0; }
    catch (...) { error("PlayerPrefs HasKey failed"); return 0; }
}
void erase(String* k) { hit(256, "DeleteKey"); edit([&] { prefs.erase(api.str(k)); }); }
void clear() { hit(512, "DeleteAll"); edit([] { prefs.clear(); }); }
void save() { hit(1024, "Save"); edit([] { flush(); }); }
String* path() {
    hit(1, "persistentDataPath");
    try { return api.string(savePath); }
    catch (...) { error("persistentDataPath replacement failed"); return nullptr; }
}

OwnedSpanBuffers outputStrings;
using BindingsFree = void (*)(void*);
BindingsFree originalBindingsFree = nullptr;

void onBindingsFree(void* p) noexcept {
    try { if (outputStrings.release(p)) return; }
    catch (...) { error("String buffer ownership check failed; retaining buffer"); return; }
    originalBindingsFree(p);
}

void pathInjected(ManagedSpan* result) noexcept {
    if (!result) return;
    *result = {nullptr, 0};
    hit(1, "persistentDataPath_Injected");
    try { auto w = wide(savePath); *result = outputStrings.make(w.data(), int32_t(w.size())); }
    catch (...) { error("persistentDataPath_Injected allocation failed"); }
}

std::string spanKey(const ManagedSpan* span) {
    if (!span || !span->begin || span->length < 0 || span->length > 16 * 1024 * 1024)
        throw std::runtime_error("Invalid PlayerPrefs key span");
    std::wstring w(size_t(span->length), L'\0');
    if (span->length) std::memcpy(w.data(), span->begin, size_t(span->length) * 2);
    return utf8(w);
}

int getIInjected(const ManagedSpan* k, int d) noexcept {
    hit(2, "GetInt_Injected");
    try { auto key = spanKey(k); std::lock_guard<std::mutex> lock(prefsMutex); return data.get(key, d); }
    catch (...) { error("PlayerPrefs span GetInt failed"); return d; }
}

int32_t hasInjected(const ManagedSpan* k) noexcept {
    hit(128, "HasKey_Injected");
    try { auto key = spanKey(k); std::lock_guard<std::mutex> lock(prefsMutex); return data.has(key) ? 1 : 0; }
    catch (...) { error("PlayerPrefs span HasKey failed"); return 0; }
}

void validateSpan() {
    auto cls = api.klass("UnityEngine.Bindings", "ManagedSpanWrapper");
    auto begin = api.field(cls, "begin", "System.Void*");
    auto length = api.field(cls, "length", "System.Int32");
    uint32_t align = 0;
    if (!begin || !length || api.class_value_size(cls, &align) != sizeof(ManagedSpan) ||
        api.field_get_offset(length) - api.field_get_offset(begin) != offsetof(ManagedSpan, length))
        throw std::runtime_error("Unsupported ManagedSpanWrapper layout");
}

void installStringOwnershipHook() {
    validateSpan();
    auto marshaller = api.klass("UnityEngine.Bindings", "OutStringMarshaller");
    if (!api.method(marshaller, "GetStringAndDispose", {"UnityEngine.Bindings.ManagedSpanWrapper"}, "System.String", true))
        throw std::runtime_error("Missing OutStringMarshaller contract");
    auto cls = api.klass("UnityEngine.Bindings", "BindingsAllocator");
    auto ptr = internalCallPointer(api.method(cls, "Free", {"System.Void*"}, "System.Void", true));
    if (!ptr) throw std::runtime_error("BindingsAllocator.Free unavailable");
    auto r = MH_CreateHook(ptr, reinterpret_cast<void*>(&onBindingsFree), reinterpret_cast<void**>(&originalBindingsFree));
    if (r == MH_OK) r = MH_EnableHook(ptr);
    if (r != MH_OK) throw std::runtime_error(std::string("BindingsAllocator.Free hook: ") + MH_StatusToString(r));
    log("SPAN_STRING_BRIDGE_READY: owned UTF-16 buffers; Unity buffers use original allocator");
}
} // namespace mono_prefs

// --- IL2CPP MethodInfo::methodPointer detours ---
namespace il2cpp_prefs {
bool setI(String* k, int v, const Method*) { hit(4, "SetInt"); return edit([&] { prefs.set(api.str(k), v); }); }
bool setF(String* k, float v, const Method*) { hit(16, "SetFloat"); return edit([&] { prefs.set(api.str(k), v); }); }
bool setS(String* k, String* v, const Method*) { hit(64, "SetString"); return edit([&] { prefs.set(api.str(k), v ? api.str(v) : std::string{}); }); }
void setIV(String* k, int v, const Method* m) { setI(k, v, m); }
void setFV(String* k, float v, const Method* m) { setF(k, v, m); }
void setSV(String* k, String* v, const Method* m) { setS(k, v, m); }
int getI(String* k, int d, const Method*) { hit(2, "GetInt"); return read(k, d); }
int getI0(String* k, const Method* m) { return getI(k, 0, m); }
float getF(String* k, float d, const Method*) { hit(8, "GetFloat"); return read(k, d); }
float getF0(String* k, const Method* m) { return getF(k, 0.f, m); }
String* getS(String* k, String* d, const Method*) {
    hit(32, "GetString");
    try {
        std::lock_guard<std::mutex> lock(prefsMutex);
        auto key = api.str(k);
        if (!data.strings.contains(key)) return d;
        return api.string(data.get(key, std::string{}));
    } catch (...) { error("PlayerPrefs string read failed"); return d; }
}
String* getS0(String* k, const Method* m) {
    try {
        Root empty(reinterpret_cast<Object*>(api.string("")));
        return getS(k, reinterpret_cast<String*>(empty.get()), m);
    } catch (...) { error("PlayerPrefs default string failed"); return nullptr; }
}
bool has(String* k, const Method*) {
    hit(128, "HasKey");
    try { std::lock_guard<std::mutex> lock(prefsMutex); return data.has(api.str(k)); }
    catch (...) { error("PlayerPrefs HasKey failed"); return false; }
}
void erase(String* k, const Method*) { hit(256, "DeleteKey"); edit([&] { prefs.erase(api.str(k)); }); }
void clear(const Method*) { hit(512, "DeleteAll"); edit([] { prefs.clear(); }); }
void save(const Method*) { hit(1024, "Save"); edit([] { flush(); }); }
String* path(const Method*) {
    hit(1, "persistentDataPath");
    try { return api.string(savePath); }
    catch (...) { error("persistentDataPath replacement failed"); return nullptr; }
}
} // namespace il2cpp_prefs

struct Hook { void* target; void* replacement; std::string name; };

void collectMonoHooks(Class* pp, Class* app, std::vector<Hook>& hooks, bool& injectedPath) {
    auto add = [&](Class* c, const char* name, std::initializer_list<const char*> params,
                   const char* ret, void* replacement, bool required) {
        auto m = api.method(c, name, params, ret, true);
        if (!m) { if (required) throw std::runtime_error(std::string("Missing required save method: ") + name); return false; }
        auto ptr = internalCallPointer(m);
        if (!ptr) { if (required) throw std::runtime_error(std::string("No supported Mono InternalCall target: ") + name); return false; }
        hooks.push_back({ptr, replacement, name});
        return true;
    };

    if (!add(app, "get_persistentDataPath", {}, "System.String", reinterpret_cast<void*>(&mono_prefs::path), false)) {
        add(app, "get_persistentDataPath_Injected", {"UnityEngine.Bindings.ManagedSpanWrapper&"}, "System.Void",
            reinterpret_cast<void*>(&mono_prefs::pathInjected), true);
        injectedPath = true;
    }

    auto retained = [&](std::initializer_list<const char*> names) {
        for (auto name : names) if (api.hasMethod(pp, name)) return true;
        log(std::string("SAVE_API_STRIPPED: ") + *names.begin());
        return false;
    };

    if (retained({"GetInt", "GetInt_Injected"}) &&
        !add(pp, "GetInt", {"System.String", "System.Int32"}, "System.Int32", reinterpret_cast<void*>(&mono_prefs::getI), false)) {
        mono_prefs::validateSpan();
        add(pp, "GetInt_Injected", {"UnityEngine.Bindings.ManagedSpanWrapper&", "System.Int32"}, "System.Int32",
            reinterpret_cast<void*>(&mono_prefs::getIInjected), true);
    }
    if (retained({"HasKey", "HasKey_Injected"}) &&
        !add(pp, "HasKey", {"System.String"}, "System.Boolean", reinterpret_cast<void*>(&mono_prefs::has), false)) {
        mono_prefs::validateSpan();
        add(pp, "HasKey_Injected", {"UnityEngine.Bindings.ManagedSpanWrapper&"}, "System.Boolean",
            reinterpret_cast<void*>(&mono_prefs::hasInjected), true);
    }
    if (retained({"GetFloat", "GetFloat_Injected"}))
        add(pp, "GetFloat", {"System.String", "System.Single"}, "System.Single", reinterpret_cast<void*>(&mono_prefs::getF), true);
    if (retained({"GetString", "GetString_Injected"}))
        add(pp, "GetString", {"System.String", "System.String"}, "System.String", reinterpret_cast<void*>(&mono_prefs::getS), true);
    if (retained({"SetInt", "TrySetInt", "TrySetInt_Injected"}))
        add(pp, "TrySetInt", {"System.String", "System.Int32"}, "System.Boolean", reinterpret_cast<void*>(&mono_prefs::setI), true);
    if (retained({"SetFloat", "TrySetFloat", "TrySetFloat_Injected"}))
        add(pp, "TrySetFloat", {"System.String", "System.Single"}, "System.Boolean", reinterpret_cast<void*>(&mono_prefs::setF), true);
    if (retained({"SetString", "TrySetString", "TrySetSetString", "TrySetString_Injected", "TrySetSetString_Injected"})) {
        bool a = add(pp, "TrySetSetString", {"System.String", "System.String"}, "System.Boolean", reinterpret_cast<void*>(&mono_prefs::setS), false);
        bool b = add(pp, "TrySetString", {"System.String", "System.String"}, "System.Boolean", reinterpret_cast<void*>(&mono_prefs::setS), false);
        if (!a && !b) throw std::runtime_error("Unsupported retained PlayerPrefs string setter");
    }
    if (retained({"DeleteKey", "DeleteKey_Injected"}))
        add(pp, "DeleteKey", {"System.String"}, "System.Void", reinterpret_cast<void*>(&mono_prefs::erase), true);
    if (retained({"DeleteAll"}))
        add(pp, "DeleteAll", {}, "System.Void", reinterpret_cast<void*>(&mono_prefs::clear), true);
    if (retained({"Save"}))
        add(pp, "Save", {}, "System.Void", reinterpret_cast<void*>(&mono_prefs::save), true);
}

void collectIl2CppHooks(Class* pp, Class* app, std::vector<Hook>& hooks) {
    auto add = [&](Class* c, const char* name, std::initializer_list<const char*> params,
                   const char* ret, void* replacement, bool required) {
        auto m = api.method(c, name, params, ret, true);
        if (!m) { if (required) throw std::runtime_error(std::string("Missing required save method: ") + name); return false; }
        auto ptr = methodPointer(m);
        if (!ptr) throw std::runtime_error(std::string("No executable methodPointer: ") + name);
        hooks.push_back({ptr, replacement, name});
        return true;
    };

    add(app, "get_persistentDataPath", {}, "System.String", reinterpret_cast<void*>(&il2cpp_prefs::path), true);
    add(pp, "GetInt", {"System.String", "System.Int32"}, "System.Int32", reinterpret_cast<void*>(&il2cpp_prefs::getI), true);
    add(pp, "GetFloat", {"System.String", "System.Single"}, "System.Single", reinterpret_cast<void*>(&il2cpp_prefs::getF), true);
    add(pp, "GetString", {"System.String", "System.String"}, "System.String", reinterpret_cast<void*>(&il2cpp_prefs::getS), true);
    add(pp, "GetInt", {"System.String"}, "System.Int32", reinterpret_cast<void*>(&il2cpp_prefs::getI0), false);
    add(pp, "GetFloat", {"System.String"}, "System.Single", reinterpret_cast<void*>(&il2cpp_prefs::getF0), false);
    add(pp, "GetString", {"System.String"}, "System.String", reinterpret_cast<void*>(&il2cpp_prefs::getS0), false);

    bool i = add(pp, "TrySetInt", {"System.String", "System.Int32"}, "System.Boolean", reinterpret_cast<void*>(&il2cpp_prefs::setI), false);
    bool f = add(pp, "TrySetFloat", {"System.String", "System.Single"}, "System.Boolean", reinterpret_cast<void*>(&il2cpp_prefs::setF), false);
    bool s = add(pp, "TrySetSetString", {"System.String", "System.String"}, "System.Boolean", reinterpret_cast<void*>(&il2cpp_prefs::setS), false);
    s = add(pp, "TrySetString", {"System.String", "System.String"}, "System.Boolean", reinterpret_cast<void*>(&il2cpp_prefs::setS), false) || s;
    i = add(pp, "SetInt", {"System.String", "System.Int32"}, "System.Void", reinterpret_cast<void*>(&il2cpp_prefs::setIV), false) || i;
    f = add(pp, "SetFloat", {"System.String", "System.Single"}, "System.Void", reinterpret_cast<void*>(&il2cpp_prefs::setFV), false) || f;
    s = add(pp, "SetString", {"System.String", "System.String"}, "System.Void", reinterpret_cast<void*>(&il2cpp_prefs::setSV), false) || s;
    if (!i || !f || !s) throw std::runtime_error("Missing one or more PlayerPrefs setters");

    add(pp, "HasKey", {"System.String"}, "System.Boolean", reinterpret_cast<void*>(&il2cpp_prefs::has), true);
    add(pp, "DeleteKey", {"System.String"}, "System.Void", reinterpret_cast<void*>(&il2cpp_prefs::erase), true);
    add(pp, "DeleteAll", {}, "System.Void", reinterpret_cast<void*>(&il2cpp_prefs::clear), true);
    add(pp, "Save", {}, "System.Void", reinterpret_cast<void*>(&il2cpp_prefs::save), true);
}

} // namespace

void flushPrefs() noexcept {
    if (!(status.load() & SavesReady)) return;
    try {
        std::lock_guard<std::mutex> lock(prefsMutex);
        flush();
    } catch (const std::exception& ex) {
        error(std::string("PlayerPrefs flush failed; pending changes retained: ") + ex.what());
    } catch (...) {
        error("PlayerPrefs flush failed; pending changes retained");
    }
}

void prefsTick() noexcept {
    static ULONGLONG next = 0;
    auto now = GetTickCount64();
    if (now < next) return;
    next = now + 2000;
    flushPrefs();
}

bool installPrefs() {
    if (config.player.empty()) {
        log("Saves: disabled (no -playersave); original storage retained");
        return true;
    }
    std::vector<void*> created;
    try {
        auto dir = baseDir / L"NC_Saves" / wide(config.player);
        fs::create_directories(dir);
        savePath = utf8(dir.wstring());
        prefsPath = dir / L"prefs.json";
        saveLock = CreateFileW((dir / L"prefs.lock").c_str(), GENERIC_READ | GENERIC_WRITE, 0,
                               nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (saveLock == INVALID_HANDLE_VALUE)
            throw std::runtime_error("Player folder is in use or not writable; use a unique -playersave for each instance");

        if (fs::exists(prefsPath)) {
            if (fs::file_size(prefsPath) > 16 * 1024 * 1024)
                throw std::runtime_error("prefs.json exceeds 16 MiB");
            std::ifstream file(prefsPath, std::ios::binary);
            if (!file) throw std::runtime_error("Cannot read prefs.json");
            std::ostringstream bytes;
            bytes << file.rdbuf();
            data = PrefsData::parse(bytes.str()); // Corrupt files are never overwritten.
        }

        auto probe = dir / L".nuf-write-test";
        atomicWrite(probe, "ok");
        fs::remove(probe);

        auto pp = api.klass("UnityEngine", "PlayerPrefs");
        auto app = api.klass("UnityEngine", "Application");
        if (!pp || !app) throw std::runtime_error("PlayerPrefs or Application metadata unavailable");

        std::vector<Hook> hooks;
        bool injectedPath = false;
        if (api.isMono()) collectMonoHooks(pp, app, hooks, injectedPath);
        else collectIl2CppHooks(pp, app, hooks);

        if (injectedPath) mono_prefs::installStringOwnershipHook();

        std::map<void*, void*> unique;
        for (auto& h : hooks) {
            auto existing = unique.find(h.target);
            if (existing != unique.end()) {
                if (existing->second != h.replacement)
                    throw std::runtime_error("Shared native method address; refusing ambiguous ABI");
                continue;
            }
            unique.emplace(h.target, h.replacement);
            auto result = MH_CreateHook(h.target, h.replacement, nullptr);
            if (result != MH_OK) throw std::runtime_error(h.name + ": " + MH_StatusToString(result));
            created.push_back(h.target);
        }
        for (auto p : created)
            if (MH_QueueEnableHook(p) != MH_OK) throw std::runtime_error("Cannot queue save hook");
        auto result = MH_ApplyQueued();
        if (result != MH_OK) throw std::runtime_error(std::string("Cannot enable save hooks: ") + MH_StatusToString(result));

        status.fetch_or(SavesReady);
        log("SAVES_READY: " + savePath + "; " + std::to_string(created.size()) +
            (api.isMono() ? " Mono InternalCall" : " IL2CPP method") + " hooks installed");
        return true;
    } catch (const std::exception& ex) {
        for (auto p : created) MH_QueueDisableHook(p);
        if (!created.empty()) MH_ApplyQueued();
        for (auto p : created) MH_RemoveHook(p);
        if (saveLock != INVALID_HANDLE_VALUE) { CloseHandle(saveLock); saveLock = INVALID_HANDLE_VALUE; }
        error(std::string("SAVES_NOT_ISOLATED; stop this instance. ") + ex.what());
        return false;
    }
}

}
