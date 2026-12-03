#pragma once
#include <cstdint>
#include <stdexcept>
namespace nuf {
struct Object;
// Never narrow pointer-sized Mono v2 handles to the legacy 32-bit API.
struct GcHandles {
    uintptr_t (*createV2)(Object*,int32_t)=nullptr;
    Object* (*targetV2)(uintptr_t)=nullptr;
    void (*freeV2)(uintptr_t)=nullptr;
    uint32_t (*createLegacy)(Object*,int32_t)=nullptr;
    Object* (*targetLegacy)(uint32_t)=nullptr;
    void (*freeLegacy)(uint32_t)=nullptr;
    bool v2=false;
    void select() {
        if(createV2 || targetV2 || freeV2) {
            if(!createV2 || !targetV2 || !freeV2)throw std::runtime_error("Incomplete Mono GCHandle v2 exports");
            v2=true;
        } else if(!createLegacy || !targetLegacy || !freeLegacy)throw std::runtime_error("Missing Mono GCHandle exports");
    }
    uintptr_t create(Object* p) const {return v2?createV2(p,1):uintptr_t(createLegacy(p,1));}
    Object* target(uintptr_t h) const {return v2?targetV2(h):targetLegacy(uint32_t(h));}
    void release(uintptr_t h) const {if(v2)freeV2(h);else freeLegacy(uint32_t(h));}
};
}
