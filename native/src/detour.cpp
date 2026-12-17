#include "detour.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <string.h>

namespace vd {

namespace {

void* AllocNearTarget(uintptr_t target, size_t size) {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    uintptr_t gran = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000;
    uintptr_t min_addr = target > 0x70000000ULL ? (target - 0x70000000ULL) : gran;
    uintptr_t max_addr = target + 0x70000000ULL;

    // Scan upwards then downwards in 64 KB steps for a free page within +/-2 GB
    for (uintptr_t a = (target & ~(gran - 1)) + gran; a < max_addr; a += gran) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<void*>(a), &mbi, sizeof(mbi)) == 0) break;
        if (mbi.State == MEM_FREE) {
            void* p = VirtualAlloc(reinterpret_cast<void*>(a), size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            if (p) return p;
        }
        a = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize - gran;
    }
    for (uintptr_t a = (target & ~(gran - 1)) - gran; a >= min_addr; a -= gran) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<void*>(a), &mbi, sizeof(mbi)) == 0) break;
        if (mbi.State == MEM_FREE) {
            void* p = VirtualAlloc(reinterpret_cast<void*>(a), size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            if (p) return p;
        }
        if (a < gran) break;
    }
    return nullptr;
}

void WriteAbsJump64(uint8_t* dst, uintptr_t target) {
    // mov rax, imm64; jmp rax (12 bytes)
    dst[0] = 0x48;
    dst[1] = 0xB8;
    memcpy(dst + 2, &target, sizeof(target));
    dst[10] = 0xFF;
    dst[11] = 0xE0;
}

} // namespace

bool InstallChainedDetour(
    uintptr_t target_addr,
    const uint8_t* expected_prologue6,
    void* detour_fn,
    DetourHook* out_hook,
    void** out_original_fn)
{
    if (!target_addr || !detour_fn || !out_hook || !out_original_fn) return false;

    uint8_t* target = reinterpret_cast<uint8_t*>(target_addr);
    memcpy(out_hook->saved_bytes, target, 5);

    const bool is_existing_e9 = (target[0] == 0xE9);
    if (!is_existing_e9 && expected_prologue6) {
        if (memcmp(target, expected_prologue6, 6) != 0) {
            return false;
        }
    }

    // Allocate 128-byte RWX trampoline near target (within +/-2 GB for E9 rel32)
    uint8_t* tramp = static_cast<uint8_t*>(AllocNearTarget(target_addr, 128));
    if (!tramp) return false;

    if (is_existing_e9) {
        // Chain directly to the previous hook handler
        int32_t prev_rel = 0;
        memcpy(&prev_rel, target + 1, 4);
        uintptr_t prev_dst = target_addr + 5 + static_cast<intptr_t>(prev_rel);
        WriteAbsJump64(tramp, prev_dst);
        out_hook->chained_e9 = true;
    } else {
        // Copy exact 6-byte prologue (no RIP-relative instructions in our 4 hooks) + jump back
        memcpy(tramp, target, 6);
        WriteAbsJump64(tramp + 6, target_addr + 6);
        out_hook->chained_e9 = false;
    }

    // Relay stub inside trampoline -> absolute jump to detour_fn (in case DLL >2 GB away)
    uint8_t* relay = tramp + 32;
    WriteAbsJump64(relay, reinterpret_cast<uintptr_t>(detour_fn));

    intptr_t rel_to_relay = reinterpret_cast<intptr_t>(relay) - static_cast<intptr_t>(target_addr + 5);
    if (rel_to_relay < INT32_MIN || rel_to_relay > INT32_MAX) {
        VirtualFree(tramp, 0, MEM_RELEASE);
        return false;
    }

    DWORD old_prot = 0;
    if (!VirtualProtect(target, 6, PAGE_EXECUTE_READWRITE, &old_prot)) {
        VirtualFree(tramp, 0, MEM_RELEASE);
        return false;
    }

    target[0] = 0xE9;
    int32_t r32 = static_cast<int32_t>(rel_to_relay);
    memcpy(target + 1, &r32, 4);
    if (!is_existing_e9) {
        target[5] = 0x90; // NOP pad of 6th prologue byte
    }

    DWORD dummy = 0;
    VirtualProtect(target, 6, old_prot, &dummy);
    FlushInstructionCache(GetCurrentProcess(), target, 6);
    FlushInstructionCache(GetCurrentProcess(), tramp, 128);

    out_hook->target_addr = target_addr;
    out_hook->trampoline = tramp;
    out_hook->trampoline_size = 128;
    out_hook->installed = true;
    *out_original_fn = tramp;
    return true;
}

void RemoveDetour(DetourHook* hook) {
    if (!hook || !hook->installed) return;
    uint8_t* target = reinterpret_cast<uint8_t*>(hook->target_addr);
    DWORD old_prot = 0;
    if (VirtualProtect(target, 6, PAGE_EXECUTE_READWRITE, &old_prot)) {
        // Restore only if we're still the head E9
        if (target[0] == 0xE9) {
            memcpy(target, hook->saved_bytes, 5);
        }
        DWORD dummy = 0;
        VirtualProtect(target, 6, old_prot, &dummy);
        FlushInstructionCache(GetCurrentProcess(), target, 6);
    }
    if (hook->trampoline) {
        VirtualFree(hook->trampoline, 0, MEM_RELEASE);
        hook->trampoline = nullptr;
    }
    hook->installed = false;
}

} // namespace vd
