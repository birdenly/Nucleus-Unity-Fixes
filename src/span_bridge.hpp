#pragma once
#include <cstdint>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <unordered_set>
#include <stdexcept>
namespace nuf {
// Unity's retained ManagedSpanWrapper: pointer + signed UTF-16 code-unit count.
struct ManagedSpan {void* begin;int32_t length;};
static_assert(offsetof(ManagedSpan,length)==sizeof(void*));
class OwnedSpanBuffers {
    std::mutex mutex;
    std::unordered_set<void*> buffers;
public:
    ManagedSpan make(const void* utf16,int32_t length) {
        if(length<=0 || length>16*1024*1024 || !utf16)throw std::runtime_error("Invalid output span");
        auto p=std::malloc((size_t(length)+1)*2);
        if(!p)throw std::bad_alloc();
        std::memcpy(p,utf16,size_t(length)*2);
        std::memset(static_cast<char*>(p)+size_t(length)*2,0,2);
        try {std::lock_guard<std::mutex> lock(mutex);buffers.insert(p);}
        catch(...) {std::free(p);throw;}
        return {p,length};
    }
    bool release(void* p) {
        {std::lock_guard<std::mutex> lock(mutex);if(!buffers.erase(p))return false;}
        std::free(p);return true;
    }
};
}
