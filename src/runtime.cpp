#include "runtime.hpp"
#include <algorithm>
#include <stdexcept>

namespace nuf {

Api api{};

bool Api::loadMono(HMODULE mod) {
    kind = RuntimeKind::Mono;
#define M_REQ(field, name)                                                         \
    {                                                                              \
        auto proc = GetProcAddress(mod, "mono_" name);                             \
        static_assert(sizeof(field) == sizeof(proc));                              \
        std::memcpy(&field, &proc, sizeof(field));                                 \
        if (!field) { error("Missing export mono_" name); return false; }          \
    }
#define M_OPT(field, name)                                                         \
    {                                                                              \
        auto proc = GetProcAddress(mod, "mono_" name);                             \
        static_assert(sizeof(field) == sizeof(proc));                              \
        std::memcpy(&field, &proc, sizeof(field));                                 \
    }

    M_REQ(domain_get, "domain_get")
    M_REQ(mono_assembly_foreach, "assembly_foreach")
    M_REQ(assembly_get_image, "assembly_get_image")
    M_REQ(image_get_name, "image_get_name")
    M_REQ(class_from_name, "class_from_name")
    M_REQ(class_get_methods, "class_get_methods")
    M_REQ(class_get_name, "class_get_name")
    M_REQ(class_get_namespace, "class_get_namespace")
    M_REQ(method_get_class, "method_get_class")
    M_REQ(class_get_parent, "class_get_parent")
    M_REQ(class_get_type, "class_get_type")
    M_REQ(method_get_name, "method_get_name")
    M_REQ(mono_method_signature, "method_signature")
    M_REQ(mono_signature_get_param_count, "signature_get_param_count")
    M_REQ(mono_signature_get_params, "signature_get_params")
    M_REQ(mono_signature_get_return_type, "signature_get_return_type")
    M_REQ(method_get_flags, "method_get_flags")
    M_REQ(type_get_name, "type_get_name")
    M_REQ(mono_type_get_object, "type_get_object")
    M_REQ(free_mem, "free")
    M_REQ(invoke, "runtime_invoke")
    M_REQ(mono_lookup_internal_call, "lookup_internal_call")
    M_REQ(object_unbox, "object_unbox")
    M_REQ(object_get_class, "object_get_class")
    M_REQ(mono_string_new_len, "string_new_len")
    M_REQ(string_length, "string_length")
    M_REQ(string_chars, "string_chars")
    M_REQ(mono_array_length, "array_length")

    M_OPT(monoGc.createV2, "gchandle_new_v2")
    M_OPT(monoGc.targetV2, "gchandle_get_target_v2")
    M_OPT(monoGc.freeV2, "gchandle_free_v2")
    M_OPT(monoGc.createLegacy, "gchandle_new")
    M_OPT(monoGc.targetLegacy, "gchandle_get_target")
    M_OPT(monoGc.freeLegacy, "gchandle_free")
    M_OPT(mono_type_get_name_full, "type_get_name_full")

    monoGc.select();
    log(monoGc.v2 ? "GCHANDLE_API: v2 pointer-width handles" : "GCHANDLE_API: legacy 32-bit handles");

    M_REQ(class_get_field_from_name, "class_get_field_from_name")
    M_REQ(field_get_type, "field_get_type")
    M_REQ(field_get_flags, "field_get_flags")
    M_REQ(field_get_offset, "field_get_offset")
    M_REQ(class_value_size, "class_value_size")
    M_REQ(field_set_value, "field_set_value")

#undef M_REQ
#undef M_OPT
    return true;
}

bool Api::loadIl2Cpp(HMODULE mod) {
    kind = RuntimeKind::Il2Cpp;
#define I_REQ(field, name)                                                         \
    {                                                                              \
        auto proc = GetProcAddress(mod, "il2cpp_" name);                           \
        static_assert(sizeof(field) == sizeof(proc));                              \
        std::memcpy(&field, &proc, sizeof(field));                                 \
        if (!field) { error("Missing export il2cpp_" name); return false; }        \
    }
#define I_OPT(field, name)                                                         \
    {                                                                              \
        auto proc = GetProcAddress(mod, "il2cpp_" name);                           \
        static_assert(sizeof(field) == sizeof(proc));                              \
        std::memcpy(&field, &proc, sizeof(field));                                 \
    }

    I_REQ(domain_get, "domain_get")
    I_REQ(il2cpp_domain_get_assemblies, "domain_get_assemblies")
    I_REQ(assembly_get_image, "assembly_get_image")
    I_REQ(image_get_name, "image_get_name")
    I_REQ(class_from_name, "class_from_name")
    I_REQ(class_get_methods, "class_get_methods")
    I_REQ(class_get_name, "class_get_name")
    I_REQ(class_get_parent, "class_get_parent")
    I_REQ(class_get_type, "class_get_type")
    I_REQ(class_get_namespace, "class_get_namespace")
    I_REQ(method_get_class, "method_get_class")
    I_REQ(method_get_name, "method_get_name")
    I_REQ(il2cpp_method_get_param_count, "method_get_param_count")
    I_REQ(il2cpp_method_get_param, "method_get_param")
    I_REQ(il2cpp_method_get_return_type, "method_get_return_type")
    I_REQ(method_get_flags, "method_get_flags")
    I_REQ(type_get_name, "type_get_name")
    I_REQ(il2cpp_type_get_object, "type_get_object")
    I_REQ(free_mem, "free")
    I_REQ(invoke, "runtime_invoke")
    I_REQ(object_unbox, "object_unbox")
    I_REQ(object_get_class, "object_get_class")
    I_REQ(il2cpp_string_new_len, "string_new_len")
    I_REQ(string_length, "string_length")
    I_REQ(string_chars, "string_chars")
    I_REQ(il2cpp_array_length, "array_length")
    I_REQ(il2cpp_gchandle_new, "gchandle_new")
    I_REQ(il2cpp_gchandle_get_target, "gchandle_get_target")
    I_REQ(il2cpp_gchandle_free, "gchandle_free")

    // Optional field exports for CanvasScaler field fallback when setters are stripped
    I_OPT(class_get_field_from_name, "class_get_field_from_name")
    I_OPT(field_get_type, "field_get_type")
    I_OPT(field_get_flags, "field_get_flags")
    I_OPT(field_get_offset, "field_get_offset")
    I_OPT(class_value_size, "class_value_size")
    I_OPT(field_set_value, "field_set_value")

#undef I_REQ
#undef I_OPT
    return true;
}

Class* Api::klass(const char* ns, const char* name, const char* hint) {
    if (isMono()) {
        // Collect assemblies first; never throw or resolve inside Mono's foreach callback.
        struct Context { std::vector<const Assembly*> list; bool failed = false; } context;
        mono_assembly_foreach([](void* assembly, void* user) {
            auto& c = *static_cast<Context*>(user);
            try { c.list.push_back(static_cast<const Assembly*>(assembly)); }
            catch (...) { c.failed = true; }
        }, &context);
        if (context.failed) throw std::runtime_error("Cannot enumerate Mono assemblies");
        for (auto a : context.list) {
            auto image = assembly_get_image(a);
            if (!image) continue;
            const char* imName = image_get_name(image);
            if (hint && (!imName || std::string(imName) != hint)) continue;
            if (auto c = class_from_name(image, ns, name)) return c;
        }
        return nullptr;
    }

    size_t count = 0;
    const auto** a = il2cpp_domain_get_assemblies(domain_get(), &count);
    for (size_t i = 0; i < count; ++i) {
        auto im = assembly_get_image(a[i]);
        if (!im) continue;
        const char* imName = image_get_name(im);
        if (hint && (!imName || std::string(imName) != hint)) continue;
        if (auto c = class_from_name(im, ns, name)) return c;
    }
    return nullptr;
}

uint32_t Api::method_get_param_count(const Method* m) {
    if (isMono()) {
        auto sig = mono_method_signature(m);
        return sig ? mono_signature_get_param_count(sig) : 0;
    }
    return il2cpp_method_get_param_count(m);
}

Object* Api::type_get_object(const Type* t) {
    if (isMono()) return mono_type_get_object(domain_get(), t);
    return il2cpp_type_get_object(t);
}

uintptr_t Api::array_length(Object* arr) {
    if (isMono()) return mono_array_length(arr);
    return uintptr_t(il2cpp_array_length(arr));
}

std::string Api::typeName(const Type* t) {
    if (!t) return {};
    char* p = (isMono() && mono_type_get_name_full) ? mono_type_get_name_full(t, 1) : type_get_name(t);
    if (!p) return {};
    std::string s(p);
    free_mem(p);
    std::replace(s.begin(), s.end(), '/', '+');
    return s;
}

const Method* Api::method(Class* c, const char* name, std::initializer_list<const char*> params,
                          const char* ret, bool isStatic) {
    if (!c) return nullptr;
    std::string expectedRet(ret);
    std::replace(expectedRet.begin(), expectedRet.end(), '/', '+');

    void* it = nullptr;
    while (auto m = class_get_methods(c, &it)) {
        if (std::strcmp(method_get_name(m), name) != 0) continue;
        uint32_t impl = 0;
        if (((method_get_flags(m, &impl) & 0x10) != 0) != isStatic) continue;

        if (isMono()) {
            auto sig = mono_method_signature(m);
            if (!sig || mono_signature_get_param_count(sig) != params.size()) continue;
            if (typeName(mono_signature_get_return_type(sig)) != expectedRet) continue;
            void* pit = nullptr;
            bool matches = true;
            for (auto expected : params) {
                auto actual = mono_signature_get_params(sig, &pit);
                std::string normalized(expected);
                std::replace(normalized.begin(), normalized.end(), '/', '+');
                if (!actual || typeName(actual) != normalized) { matches = false; break; }
            }
            if (matches) return m;
        } else {
            if (il2cpp_method_get_param_count(m) != params.size()) continue;
            if (typeName(il2cpp_method_get_return_type(m)) != expectedRet) continue;
            uint32_t i = 0;
            bool matches = true;
            for (auto expected : params) {
                std::string normalized(expected);
                std::replace(normalized.begin(), normalized.end(), '/', '+');
                if (typeName(il2cpp_method_get_param(m, i++)) != normalized) { matches = false; break; }
            }
            if (matches) return m;
        }
    }
    return nullptr;
}

Field* Api::field(Class* c, const char* name, const char* type) {
    if (!c || !class_get_field_from_name || !field_get_type || !field_get_flags || !field_set_value)
        return nullptr;
    auto f = class_get_field_from_name(c, name);
    std::string expected(type);
    std::replace(expected.begin(), expected.end(), '/', '+');
    if (!f || (field_get_flags(f) & 0x10) || typeName(field_get_type(f)) != expected)
        return nullptr;
    return f;
}

bool Api::hasMethod(Class* c, const char* name) {
    if (!c) return false;
    void* it = nullptr;
    while (auto m = class_get_methods(c, &it)) {
        if (std::strcmp(method_get_name(m), name) == 0) return true;
    }
    return false;
}

Object* Api::call(const Method* m, void* obj, void** args) {
    if (!m) throw std::runtime_error("Unavailable Unity method");
    Object* exception = nullptr;
    Object* result = invoke(m, obj, args, &exception);
    if (exception) {
        throw std::runtime_error(std::string("Unity exception in ") + method_get_name(m) + ": " +
                                 class_get_name(object_get_class(exception)));
    }
    return result;
}

std::string Api::str(String* s) {
    if (!s) throw std::runtime_error("Null managed string");
    auto n = string_length(s);
    if (n < 0 || n > 16 * 1024 * 1024) throw std::runtime_error("String length out of range");
    return utf8(std::wstring(string_chars(s), size_t(n)));
}

String* Api::string(const std::string& s) {
    if (isMono()) {
        auto domain = domain_get();
        if (!domain) throw std::runtime_error("No active Mono domain");
        return mono_string_new_len(domain, s.data(), uint32_t(s.size()));
    }
    return il2cpp_string_new_len(s.data(), uint32_t(s.size()));
}

uintptr_t Api::gcCreate(Object* p) {
    if (isMono()) return monoGc.create(p);
    return il2cpp_gchandle_new(p, false);
}

Object* Api::gcTarget(uintptr_t h) {
    if (isMono()) return monoGc.target(h);
    return il2cpp_gchandle_get_target(h);
}

void Api::gcRelease(uintptr_t h) {
    if (isMono()) monoGc.release(h);
    else il2cpp_gchandle_free(h);
}

void* internalCallPointer(const Method* m) {
    if (!m || !api.isMono()) return nullptr;
    uint32_t impl = 0;
    api.method_get_flags(m, &impl);
    if (!(impl & 0x1000)) return nullptr; // METHOD_IMPL_ATTRIBUTE_INTERNAL_CALL
    auto ptr = api.mono_lookup_internal_call(m);
    return executable(ptr) ? ptr : nullptr;
}

void* methodPointer(const Method* m) {
    if (!m || !api.isIl2Cpp()) return nullptr;
    MEMORY_BASIC_INFORMATION mem{};
    if (!VirtualQuery(m, &mem, sizeof mem) || mem.State != MEM_COMMIT ||
        (mem.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
        return nullptr;
    void* p = nullptr;
    std::memcpy(&p, m, sizeof p);
    return executable(p) ? p : nullptr;
}

}
