#pragma once

#include <stdint.h>
#include <stddef.h>

namespace vd {

struct DetourHook {
    uintptr_t target_addr = 0;
    void*     trampoline  = nullptr;
    size_t    trampoline_size = 0;
    uint8_t   saved_bytes[5] = {};
    bool      installed = false;
    bool      chained_e9 = false;
};

bool InstallChainedDetour(
    uintptr_t target_addr,
    const uint8_t* expected_prologue6,
    void* detour_fn,
    DetourHook* out_hook,
    void** out_original_fn);

void RemoveDetour(DetourHook* hook);

} // namespace vd
