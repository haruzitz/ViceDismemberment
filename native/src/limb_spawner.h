#pragma once

#include "config.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdint.h>

namespace vd {

bool InitLimbSpawner(HMODULE self_module, uintptr_t game_base, const PluginConfig& cfg);
void ShutdownLimbSpawner();

} // namespace vd
