#pragma once

#include <stdint.h>

namespace vd {

enum class DetachMode : uint8_t {
    OriginalNpcClone = 0, // Clones original NPC appearance+outfit + inverse crSkeleton mask
    PropLimb         = 1, // Uses Blender/VFS .zdr prop
    Hybrid           = 2  // OriginalNpcClone + optional stump cap attachment
};

struct PluginConfig {
    bool       enabled                    = true;
    DetachMode mode                       = DetachMode::OriginalNpcClone;
    bool       preserve_original_appearance = true;
    bool       attach_stump_cap           = false;
    uint32_t   max_active_limbs           = 16;
    uint32_t   limb_lifetime_sec          = 90;
    float      impulse_scale              = 1.0f;
    bool       blood_trail_ptfx           = true;
    bool       ground_blood_pools         = true;
    bool       bypass_clothing_block      = false;
    bool       debug_hotkeys              = true;
    uint32_t   test_sever_vk              = 0x2Du; // VK_INSERT
    uint32_t   cycle_zone_vk              = 0x2Eu; // VK_DELETE
    uint32_t   dump_anatomy_vk            = 0x23u; // VK_END
};

void LoadPluginConfig(const char* ini_path, PluginConfig* out_cfg);

void LogInit(const char* log_path);
void LogShutdown();
void LogInfo(const char* fmt, ...);

} // namespace vd
