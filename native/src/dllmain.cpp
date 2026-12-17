#define VD_EXPORTS
#include "vice_dismember_api.h"
#include "config.h"
#include "dismember_hook.h"
#include "limb_spawner.h"
#include "rva_1021.h"
#include "skeleton_mask.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdio.h>
#include <string.h>

namespace {

HMODULE g_self_module = nullptr;
HANDLE  g_init_thread = nullptr;
volatile LONG g_shutting_down = 0;

void BuildSiblingPath(HMODULE mod, const char* filename, char* out_buf, size_t out_cap) {
    char path[MAX_PATH] = {};
    DWORD len = GetModuleFileNameA(mod, path, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        char* slash = strrchr(path, '\\');
        if (!slash) slash = strrchr(path, '/');
        if (slash) {
            *(slash + 1) = '\0';
            snprintf(out_buf, out_cap, "%s%s", path, filename);
            return;
        }
    }
    snprintf(out_buf, out_cap, "%s", filename);
}

bool IsPageReadableProtect(DWORD protect) {
    if (protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
    const DWORD base_prot = protect & 0xFFu;
    return base_prot == PAGE_READONLY ||
           base_prot == PAGE_READWRITE ||
           base_prot == PAGE_WRITECOPY ||
           base_prot == PAGE_EXECUTE_READ ||
           base_prot == PAGE_EXECUTE_READWRITE ||
           base_prot == PAGE_EXECUTE_WRITECOPY;
}

bool ValidateTargetImage(uintptr_t base, size_t max_header_bytes) {
    if (!base || max_header_bytes < sizeof(IMAGE_DOS_HEADER)) return false;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    if (dos->e_lfanew <= 0 || static_cast<size_t>(dos->e_lfanew) + sizeof(IMAGE_NT_HEADERS64) > max_header_bytes) {
        return false;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    if (nt->FileHeader.TimeDateStamp != vd::rva::TARGET_COFF_TIMESTAMP) return false;
    if (nt->OptionalHeader.SizeOfImage != vd::rva::TARGET_IMAGE_SIZE) return false;
    return true;
}

uintptr_t FindGameImageBase() {
    // 1. Prefer ViceHook's own mapped game base when present
    if (HMODULE vh = GetModuleHandleA("ViceHook.dll")) {
        using GetGameBaseFn = void* (*)();
        auto fn = reinterpret_cast<GetGameBaseFn>(GetProcAddress(vh, "getGameBase"));
        if (fn) {
            uintptr_t cand = reinterpret_cast<uintptr_t>(fn());
            MEMORY_BASIC_INFORMATION mbi{};
            if (cand && VirtualQuery(reinterpret_cast<LPCVOID>(cand), &mbi, sizeof(mbi)) &&
                mbi.State == MEM_COMMIT && IsPageReadableProtect(mbi.Protect) &&
                ValidateTargetImage(cand, mbi.RegionSize)) {
                return cand;
            }
        }
    }

    // 2. Direct module lookup (when hosted natively or mapped as module)
    const char* module_names[2] = { "game_scarlett_master.exe", nullptr };
    for (int i = 0; i < 2; ++i) {
        if (HMODULE mod = GetModuleHandleA(module_names[i])) {
            uintptr_t cand = reinterpret_cast<uintptr_t>(mod);
            MEMORY_BASIC_INFORMATION mbi{};
            if (cand && VirtualQuery(reinterpret_cast<LPCVOID>(cand), &mbi, sizeof(mbi)) &&
                mbi.State == MEM_COMMIT && IsPageReadableProtect(mbi.Protect) &&
                ValidateTargetImage(cand, mbi.RegionSize)) {
                return cand;
            }
        }
    }

    // 3. Safe VirtualQuery scan across runner-mapped PE images (Victory / Clancy / Kelvaroq / VODKA)
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    uintptr_t cur = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress);
    const uintptr_t max_addr = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);

    while (cur < max_addr) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<LPCVOID>(cur), &mbi, sizeof(mbi)) == 0) {
            break;
        }
        const uintptr_t region_base = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
        const size_t region_size = mbi.RegionSize;
        if (region_size == 0) break;

        if (mbi.State == MEM_COMMIT && IsPageReadableProtect(mbi.Protect) && region_size >= 0x1000) {
            if (ValidateTargetImage(region_base, region_size)) {
                return region_base;
            }
        }

        if (region_base + region_size <= cur) break;
        cur = region_base + region_size;
    }
    return 0;
}

DWORD WINAPI InitWorkerThread(LPVOID) {
    char log_path[MAX_PATH] = {};
    char ini_path[MAX_PATH] = {};
    BuildSiblingPath(g_self_module, "ViceDismemberment.log", log_path, sizeof(log_path));
    BuildSiblingPath(g_self_module, "ViceDismemberment.ini", ini_path, sizeof(ini_path));

    vd::LogInit(log_path);
    vd::LogInfo("ViceDismemberment v1.1.0 initializing...");

    vd::PluginConfig cfg{};
    vd::LoadPluginConfig(ini_path, &cfg);
    vd::LogInfo("Config: enabled=%d mode=%d preserve_appearance=%d max_limbs=%u lifetime=%us impulse=%.2f test_vk=0x%02X",
        cfg.enabled, static_cast<int>(cfg.mode), cfg.preserve_original_appearance,
        cfg.max_active_limbs, cfg.limb_lifetime_sec, cfg.impulse_scale, cfg.test_sever_vk);

    uintptr_t game_base = 0;
    for (int attempt = 0; attempt < 120 && !g_shutting_down; ++attempt) {
        game_base = FindGameImageBase();
        if (game_base) {
            break;
        }
        Sleep(250);
    }

    if (!game_base) {
        vd::LogInfo("ERROR: Target image GTA VI 1.0.2.1 (COFF 0x%08X) not matched; hooks aborted safely.",
            vd::rva::TARGET_COFF_TIMESTAMP);
        return 0;
    }

    if (!vd::InstallAllHooks(game_base, cfg)) {
        vd::LogInfo("WARNING: One or more hooks could not be verified; check prologue/build version.");
    } else {
        vd::InitLimbSpawner(g_self_module, game_base, cfg);
        vd::LogInfo("ViceDismemberment ready (base=0x%llX).", static_cast<unsigned long long>(game_base));
    }
    return 0;
}

} // namespace

// Public C-ABI Exports
extern "C" {

VD_API uint32_t __cdecl vd_get_api_version(void) {
    return VD_API_VERSION;
}

VD_API int __cdecl vd_get_runtime_status(uint32_t* out_hooks_ok, uint32_t* out_active_limbs) {
    if (out_hooks_ok)     *out_hooks_ok = vd::AreHooksReady() ? 1u : 0u;
    if (out_active_limbs) *out_active_limbs = vd::GetActiveCarrierCount();
    return 1;
}

VD_API int __cdecl vd_sever_ped_limb(
    void* ped_ptr,
    uint32_t part_bit,
    const vd_vec3_t* impact_pos,
    const vd_vec3_t* impact_dir,
    uint32_t weapon_hash,
    int force)
{
    return vd::TriggerDismemberment(ped_ptr, part_bit, impact_pos, impact_dir, weapon_hash, force);
}

VD_API int __cdecl vd_register_callback(vd_on_dismember_fn fn, void* user_data) {
    return vd::AddCallback(fn, user_data);
}

VD_API int __cdecl vd_unregister_callback(vd_on_dismember_fn fn) {
    return vd::RemoveCallback(fn);
}

VD_API int __cdecl vd_register_limb_carrier(uint64_t carrier_ped_ptr, uint32_t part_bit, uint32_t root_bone_tag) {
    return vd::RegisterLimbCarrierImpl(carrier_ped_ptr, part_bit, root_bone_tag);
}

VD_API int __cdecl vd_register_limb_carrier_by_handle(const void* handle_16_bytes, uint32_t part_bit, uint32_t root_bone_tag) {
    if (!handle_16_bytes) return 0;
    uint64_t raw0 = *reinterpret_cast<const uint64_t*>(handle_16_bytes);
    uint64_t ped_ptr = raw0 & ~0xFULL; // Verified HandleToEntity_5310CD0
    return vd::RegisterLimbCarrierImpl(ped_ptr, part_bit, root_bone_tag);
}

VD_API int __cdecl vd_unregister_limb_carrier(uint64_t carrier_ped_ptr) {
    return vd::UnregisterCarrier(carrier_ped_ptr);
}

VD_API int __cdecl vd_pop_dismember_event(vd_dismember_event_t* out_event) {
    return vd::PopEvent(out_event);
}

VD_API int __cdecl vd_get_bone_zones(const vd_bone_zone_t** out_zones, uint32_t* out_count) {
    if (!out_zones || !out_count) return 0;
    *out_zones = vd::GetBoneZoneTable(out_count);
    return 1;
}

VD_API int __cdecl vd_dump_live_anatomy(const char* output_json_path) {
    return vd::DumpLiveAnatomyJson(vd::GetGameBase(), output_json_path);
}

VD_API void __cdecl InitializeASI(void) {
    if (!g_init_thread) {
        g_init_thread = CreateThread(nullptr, 0, InitWorkerThread, nullptr, 0, nullptr);
    }
}

} // extern "C"

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        g_self_module = hModule;
        DisableThreadLibraryCalls(hModule);
        g_init_thread = CreateThread(nullptr, 0, InitWorkerThread, nullptr, 0, nullptr);
    } else if (ul_reason_for_call == DLL_PROCESS_DETACH) {
        InterlockedExchange(&g_shutting_down, 1);
        vd::ShutdownLimbSpawner();
        vd::UninstallAllHooks();
        vd::LogInfo("ViceDismemberment unloaded cleanly.");
        vd::LogShutdown();
        if (g_init_thread) {
            CloseHandle(g_init_thread);
            g_init_thread = nullptr;
        }
    }
    return TRUE;
}
