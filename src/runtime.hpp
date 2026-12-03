#pragma once
#include "platform.hpp"
#include "gc_handles.hpp"
#include <initializer_list>
#include <vector>
#include <cstring>

namespace nuf {

struct Field;
struct Object;
struct String;
struct Class;
struct Type;
struct Method;
struct Image;
struct Assembly;
struct Domain;
struct Signature;

using Invoke = Object* (*)(const Method*, void*, void**, Object**);

enum class RuntimeKind { None, Mono, Il2Cpp };

struct Api {
    RuntimeKind kind = RuntimeKind::None;

    // Common exports
    Domain* (*domain_get)() = nullptr;
    const Image* (*assembly_get_image)(const Assembly*) = nullptr;
    const char* (*image_get_name)(const Image*) = nullptr;
    Class* (*class_from_name)(const Image*, const char*, const char*) = nullptr;
    const Method* (*class_get_methods)(Class*, void**) = nullptr;
    const char* (*class_get_name)(Class*) = nullptr;
    const char* (*class_get_namespace)(Class*) = nullptr;
    Class* (*method_get_class)(const Method*) = nullptr;
    Class* (*class_get_parent)(Class*) = nullptr;
    const Type* (*class_get_type)(Class*) = nullptr;
    const char* (*method_get_name)(const Method*) = nullptr;
    uint32_t (*method_get_flags)(const Method*, uint32_t*) = nullptr;
    char* (*type_get_name)(const Type*) = nullptr;
    void (*free_mem)(void*) = nullptr;
    Invoke invoke = nullptr;
    void* (*object_unbox)(Object*) = nullptr;
    Class* (*object_get_class)(Object*) = nullptr;
    int32_t (*string_length)(String*) = nullptr;
    const wchar_t* (*string_chars)(String*) = nullptr;

    // Optional / shared field reflection exports
    Field* (*class_get_field_from_name)(Class*, const char*) = nullptr;
    const Type* (*field_get_type)(Field*) = nullptr;
    uint32_t (*field_get_flags)(Field*) = nullptr;
    uint32_t (*field_get_offset)(Field*) = nullptr;
    int32_t (*class_value_size)(Class*, uint32_t*) = nullptr;
    void (*field_set_value)(Object*, Field*, void*) = nullptr;

    // Mono-specific exports
    void (*mono_assembly_foreach)(void (*)(void*, void*), void*) = nullptr;
    Signature* (*mono_method_signature)(const Method*) = nullptr;
    uint32_t (*mono_signature_get_param_count)(Signature*) = nullptr;
    const Type* (*mono_signature_get_params)(Signature*, void**) = nullptr;
    const Type* (*mono_signature_get_return_type)(Signature*) = nullptr;
    char* (*mono_type_get_name_full)(const Type*, int) = nullptr;
    Object* (*mono_type_get_object)(Domain*, const Type*) = nullptr;
    void* (*mono_lookup_internal_call)(const Method*) = nullptr;
    String* (*mono_string_new_len)(Domain*, const char*, uint32_t) = nullptr;
    uintptr_t (*mono_array_length)(Object*) = nullptr;
    GcHandles monoGc{};

    // IL2CPP-specific exports
    const Assembly** (*il2cpp_domain_get_assemblies)(const Domain*, size_t*) = nullptr;
    uint32_t (*il2cpp_method_get_param_count)(const Method*) = nullptr;
    const Type* (*il2cpp_method_get_param)(const Method*, uint32_t) = nullptr;
    const Type* (*il2cpp_method_get_return_type)(const Method*) = nullptr;
    Object* (*il2cpp_type_get_object)(const Type*) = nullptr;
    String* (*il2cpp_string_new_len)(const char*, uint32_t) = nullptr;
    uint32_t (*il2cpp_array_length)(Object*) = nullptr;
    uintptr_t (*il2cpp_gchandle_new)(Object*, bool) = nullptr;
    Object* (*il2cpp_gchandle_get_target)(uintptr_t) = nullptr;
    void (*il2cpp_gchandle_free)(uintptr_t) = nullptr;

    // Initialization
    bool loadMono(HMODULE module);
    bool loadIl2Cpp(HMODULE module);

    bool isMono() const { return kind == RuntimeKind::Mono; }
    bool isIl2Cpp() const { return kind == RuntimeKind::Il2Cpp; }

    // Unified operations
    Class* klass(const char* ns, const char* name, const char* imageHint = nullptr);
    uint32_t method_get_param_count(const Method* m);
    Object* type_get_object(const Type* t);
    uintptr_t array_length(Object* arr);
    std::string typeName(const Type* t);
    const Method* method(Class* c, const char* name, std::initializer_list<const char*> params,
                         const char* ret, bool isStatic);
    Field* field(Class* c, const char* name, const char* type);
    bool hasMethod(Class* c, const char* name);
    Object* call(const Method* m, void* obj = nullptr, void** args = nullptr);
    std::string str(String* s);
    String* string(const std::string& s);

    uintptr_t gcCreate(Object* p);
    Object* gcTarget(uintptr_t h);
    void gcRelease(uintptr_t h);
};

extern Api api;

// Mono: returns native registered InternalCall target pointer (no JIT ABI guesses).
void* internalCallPointer(const Method* m);

// IL2CPP: reads MethodInfo's leading methodPointer safely.
void* methodPointer(const Method* m);

struct Root {
    uintptr_t handle = 0;
    explicit Root(Object* p) {
        if (p) {
            handle = api.gcCreate(p);
            if (!handle) throw std::runtime_error("Cannot root managed object");
        }
    }
    ~Root() {
        if (handle) api.gcRelease(handle);
    }
    Root(const Root&) = delete;
    Root& operator=(const Root&) = delete;
    Object* get() const { return handle ? api.gcTarget(handle) : nullptr; }
};

template <class T>
T unbox(Object* p) {
    if (!p) throw std::runtime_error("Null boxed result");
    T result;
    std::memcpy(&result, api.object_unbox(p), sizeof(T));
    return result;
}

}
