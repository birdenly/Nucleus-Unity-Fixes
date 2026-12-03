#pragma once
#include "runtime.hpp"

namespace nuf {
extern thread_local bool screenWriteAllowed;
struct ScreenWriteScope {
    bool previous;
    ScreenWriteScope() : previous(screenWriteAllowed) { screenWriteAllowed = true; }
    ~ScreenWriteScope() { screenWriteAllowed = previous; }
    ScreenWriteScope(const ScreenWriteScope&) = delete;
    ScreenWriteScope& operator=(const ScreenWriteScope&) = delete;
};
void installScreenHooks(Class* screen);
void armScreenHooks();
}
