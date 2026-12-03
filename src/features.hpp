#pragma once
#include "runtime.hpp"

namespace nuf {
bool installPrefs();
void flushPrefs() noexcept;
void prefsTick() noexcept;
void discoverVisuals();
void visualTick();
void installRuntime(bool earlyScene);
}
