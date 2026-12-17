#include "dismember_hook.h"
#include "detour.h"
#include "rva_1021.h"
#include "skeleton_mask.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <string.h>

namespace vd {

namespace {

uintptr_t g_game_base = 0;
PluginConfig g_cfg{};

DetourHook g_hook_dismember{};
DetourHook g_hook_pose_fused{};
DetourHook g_hook_skel_update{};

using DismemberExecFn  = uint8_t (__fastcall*)(void* mgr, rva::CDismembermentRequest* req);
using PoseFusedFn      = void    (__fastcall*)(void* skel, void* a2, void* a3);
using SkelUpdateFn     = void    (__fastcall*)(void* skel);

using DismemberCtorFn  = void*   (__fastcall*)(rva::CDismembermentRequest* req);
using DismemberSetFn   = void    (__fastcall*)(rva::CDismembermentRequest* req, uint32_t bit);
using GetEntitySkelFn  = void*   (__fastcall*)(void* entity);
using GetBoneIdxFn     = uint8_t (__fastcall*)(void* skel, uint32_t tag, int32_t* out_idx);
using GetGlobalMtxFn   = void    (__fastcall*)(void* skel, float* out_pos_vec4, int32_t bone_idx);
using EntityToRefFn    = void    (__fastcall*)(void* entity, void* out_ref16, int mode);
using HandleToPedFn    = void*   (__fastcall*)(const void* ref16);

DismemberExecFn g_orig_dismember  = nullptr;
PoseFusedFn     g_orig_pose_fused = nullptr;
SkelUpdateFn    g_orig_skel_upd   = nullptr;

// Thread-safe event ring buffer
constexpr uint32_t EVENT_RING_CAP = 128;
SRWLOCK g_event_lock = SRWLOCK_INIT;
vd_dismember_event_t g_events[EVENT_RING_CAP] = {};
uint32_t g_ev_head = 0;
uint32_t g_ev_tail = 0;

// Thread-safe callback table
constexpr uint32_t MAX_CALLBACKS = 16;
struct CallbackSlot {
    vd_on_dismember_fn fn;
    void* user_data;
};
SRWLOCK g_cb_lock = SRWLOCK_INIT;
CallbackSlot g_callbacks[MAX_CALLBACKS] = {};

void* ResolvePedFromPool(uint32_t ref) {
    if (!g_game_base || ref == 0x1FFFFu || ref == 0xFFFFFFFFu) return nullptr;
    const uint8_t* pool = *reinterpret_cast<const uint8_t* const*>(g_game_base + rva::G_PED_POOL);
    if (!pool) return nullptr;

    uint32_t idx = ref & 0x1FFFFu;
    const uint32_t* flags_arr = *reinterpret_cast<const uint32_t* const*>(pool + 0x28);
    uint32_t mask = *reinterpret_cast<const uint32_t*>(pool + 0x30);
    if (!flags_arr) return nullptr;

    uint32_t flags = flags_arr[idx];
    if ((~flags & mask) != 0) return nullptr;
    if ((flags & 0x7FE0000u) != (ref & 0xFFFE0000u)) return nullptr;

    const uint8_t* base_ptr = *reinterpret_cast<const uint8_t* const*>(pool + 0x00);
    uint32_t stride = *reinterpret_cast<const uint32_t*>(pool + 0x08);
    if (!base_ptr || !stride) return nullptr;
    return const_cast<uint8_t*>(base_ptr + static_cast<uint64_t>(idx) * stride);
}

bool PedPtrToPoolRef(void* ped_ptr, uint32_t* out_ref) {
    if (!g_game_base || !ped_ptr || !out_ref) return false;
    const uint8_t* pool = *reinterpret_cast<const uint8_t* const*>(g_game_base + rva::G_PED_POOL);
    if (!pool) return false;

    const uint8_t* base_ptr   = *reinterpret_cast<const uint8_t* const*>(pool + 0x00);
    uint32_t stride           = *reinterpret_cast<const uint32_t*>(pool + 0x08);
    uint32_t capacity         = *reinterpret_cast<const uint32_t*>(pool + 0x0C);
    const uint32_t* flags_arr = *reinterpret_cast<const uint32_t* const*>(pool + 0x28);
    uint32_t mask             = *reinterpret_cast<const uint32_t*>(pool + 0x30);
    if (!base_ptr || !stride || !flags_arr) return false;

    const uint8_t* p = reinterpret_cast<const uint8_t*>(ped_ptr);
    if (p < base_ptr) return false;
    uint64_t offset = static_cast<uint64_t>(p - base_ptr);
    if (offset % stride != 0) return false;
    uint64_t idx = offset / stride;
    if (idx >= capacity || idx >= 0x1FFFFu) return false;

    uint32_t flags = flags_arr[idx];
    if ((~flags & mask) != 0) return false;
    *out_ref = static_cast<uint32_t>(idx) | (flags & 0x7FE0000u);
    return true;
}

bool TryGetPedBoneWorldPos(void* ped_ptr, uint32_t bone_tag, vd_vec3_t* out_pos) {
    if (!g_game_base || !ped_ptr || !out_pos) return false;
    auto get_skel = reinterpret_cast<GetEntitySkelFn>(g_game_base + rva::GET_ENTITY_SKELETON);
    auto get_idx  = reinterpret_cast<GetBoneIdxFn>(g_game_base + rva::GET_BONE_IDX_FROM_TAG);
    auto get_pos  = reinterpret_cast<GetGlobalMtxFn>(g_game_base + rva::CRSKELETON_GET_GLOBAL_MTX);

    void* skel = get_skel(ped_ptr);
    if (!skel) return false;
    int32_t bone_idx = -1;
    if (!get_idx(skel, bone_tag, &bone_idx) || bone_idx < 0) return false;

    alignas(16) float vec4[4] = {};
    get_pos(skel, vec4, bone_idx);
    out_pos->x = vec4[0];
    out_pos->y = vec4[1];
    out_pos->z = vec4[2];
    return true;
}

void DispatchCallbacks(const vd_dismember_event_t& ev) {
    CallbackSlot local[MAX_CALLBACKS];
    uint32_t n = 0;
    AcquireSRWLockShared(&g_cb_lock);
    for (uint32_t i = 0; i < MAX_CALLBACKS; ++i) {
        if (g_callbacks[i].fn) local[n++] = g_callbacks[i];
    }
    ReleaseSRWLockShared(&g_cb_lock);

    for (uint32_t i = 0; i < n; ++i) {
        local[i].fn(&ev, local[i].user_data);
    }
}

uint8_t __fastcall DetourDismembermentExecute(void* mgr, rva::CDismembermentRequest* req) {
    if (!req || !g_orig_dismember) {
        return g_orig_dismember ? g_orig_dismember(mgr, req) : 0;
    }

    if (g_cfg.bypass_clothing_block) {
        req->force_flag = 1;
    }

    void* victim_ped   = ResolvePedFromPool(req->victim_ped_ref);
    void* attacker_ped = ResolvePedFromPool(req->attacker_ped_ref);
    uint64_t mask      = req->part_bitmask;

    // Pre-snapshot world positions for each requested dismemberment bit before original collapses bounds
    vd_vec3_t pre_pos[24] = {};
    bool      has_pos[24] = {};
    if (victim_ped) {
        for (uint32_t bit = 0; bit < 24; ++bit) {
            if (mask & (1ULL << bit)) {
                const vd_bone_zone_t* z = FindBoneZoneByBit(bit);
                if (z) {
                    has_pos[bit] = TryGetPedBoneWorldPos(victim_ped, z->root_bone_tag, &pre_pos[bit]);
                }
            }
        }
    }

    uint8_t ok = g_orig_dismember(mgr, req);
    if (ok && g_cfg.enabled && victim_ped) {
        uint64_t now_ms = GetTickCount64();
        for (uint32_t bit = 0; bit < 24; ++bit) {
            if (!(mask & (1ULL << bit))) continue;
            const vd_bone_zone_t* z = FindBoneZoneByBit(bit);
            if (!z) continue;

            vd_dismember_event_t ev{};
            ev.timestamp_ms     = now_ms;
            ev.victim_ped_ptr   = reinterpret_cast<uint64_t>(victim_ped);
            ev.attacker_ped_ptr = reinterpret_cast<uint64_t>(attacker_ped);
            ev.victim_ped_ref   = req->victim_ped_ref;
            ev.part_bit         = bit;
            ev.root_bone_tag    = z->root_bone_tag;
            ev.weapon_hash      = req->weapon_hash;
            ev.world_pos        = has_pos[bit]
                ? pre_pos[bit]
                : vd_vec3_t{ req->impact_pos[0], req->impact_pos[1], req->impact_pos[2] };
            ev.impact_dir       = vd_vec3_t{
                req->impact_dir[0] * g_cfg.impulse_scale,
                req->impact_dir[1] * g_cfg.impulse_scale,
                req->impact_dir[2] * g_cfg.impulse_scale
            };
            ev.force_flag = req->force_flag;

            PushEvent(ev);
            DispatchCallbacks(ev);
            LogInfo("Dismembered ped=0x%llX bit=%u (%s) pos=(%.2f, %.2f, %.2f) wpn=0x%08X",
                static_cast<unsigned long long>(ev.victim_ped_ptr),
                bit, z->zone_id, ev.world_pos.x, ev.world_pos.y, ev.world_pos.z, ev.weapon_hash);
        }
    }
    return ok;
}

void __fastcall DetourPoseAndUpdateFused(void* skel, void* a2, void* a3) {
    if (g_orig_pose_fused) {
        g_orig_pose_fused(skel, a2, a3);
    }
    if (g_cfg.enabled) {
        ProcessSkeletonMaskIfCarrier(skel);
    }
}

void __fastcall DetourSkeletonUpdate(void* skel) {
    if (g_orig_skel_upd) {
        g_orig_skel_upd(skel);
    }
    if (g_cfg.enabled) {
        ProcessSkeletonMaskIfCarrier(skel);
    }
}

} // namespace

bool InstallAllHooks(uintptr_t game_base, const PluginConfig& cfg) {
    g_game_base = game_base;
    g_cfg = cfg;
    InitCarrierRegistry();

    bool ok1 = InstallChainedDetour(
        game_base + rva::DISMEMBERMENT_EXECUTE,
        rva::PROLOGUE_DISMEMBER_EXEC,
        reinterpret_cast<void*>(&DetourDismembermentExecute),
        &g_hook_dismember,
        reinterpret_cast<void**>(&g_orig_dismember));

    bool ok2 = InstallChainedDetour(
        game_base + rva::CRSKELETON_POSE_FUSED,
        rva::PROLOGUE_POSE_FUSED,
        reinterpret_cast<void*>(&DetourPoseAndUpdateFused),
        &g_hook_pose_fused,
        reinterpret_cast<void**>(&g_orig_pose_fused));

    bool ok3 = InstallChainedDetour(
        game_base + rva::CRSKELETON_UPDATE,
        rva::PROLOGUE_SKEL_UPDATE,
        reinterpret_cast<void*>(&DetourSkeletonUpdate),
        &g_hook_skel_update,
        reinterpret_cast<void**>(&g_orig_skel_upd));

    LogInfo("Hooks installed: DismemberExec=%d (chain=%d) PoseFused=%d (chain=%d) SkelUpd=%d (chain=%d)",
        ok1, g_hook_dismember.chained_e9,
        ok2, g_hook_pose_fused.chained_e9,
        ok3, g_hook_skel_update.chained_e9);

    return ok1 && ok2 && ok3;
}

void UninstallAllHooks() {
    RemoveDetour(&g_hook_skel_update);
    RemoveDetour(&g_hook_pose_fused);
    RemoveDetour(&g_hook_dismember);
}

uintptr_t GetGameBase() { return g_game_base; }

bool AreHooksReady() {
    return g_hook_dismember.installed && g_hook_pose_fused.installed && g_hook_skel_update.installed;
}

void PushEvent(const vd_dismember_event_t& ev) {
    AcquireSRWLockExclusive(&g_event_lock);
    uint32_t next = (g_ev_head + 1u) % EVENT_RING_CAP;
    if (next == g_ev_tail) {
        g_ev_tail = (g_ev_tail + 1u) % EVENT_RING_CAP;
    }
    g_events[g_ev_head] = ev;
    g_ev_head = next;
    ReleaseSRWLockExclusive(&g_event_lock);
}

int PopEvent(vd_dismember_event_t* out_ev) {
    if (!out_ev) return 0;
    int got = 0;
    AcquireSRWLockExclusive(&g_event_lock);
    if (g_ev_tail != g_ev_head) {
        *out_ev = g_events[g_ev_tail];
        g_ev_tail = (g_ev_tail + 1u) % EVENT_RING_CAP;
        got = 1;
    }
    ReleaseSRWLockExclusive(&g_event_lock);
    return got;
}

int AddCallback(vd_on_dismember_fn fn, void* user_data) {
    if (!fn) return 0;
    int ok = 0;
    AcquireSRWLockExclusive(&g_cb_lock);
    for (uint32_t i = 0; i < MAX_CALLBACKS; ++i) {
        if (g_callbacks[i].fn == fn || g_callbacks[i].fn == nullptr) {
            g_callbacks[i].fn = fn;
            g_callbacks[i].user_data = user_data;
            ok = 1;
            break;
        }
    }
    ReleaseSRWLockExclusive(&g_cb_lock);
    return ok;
}

int RemoveCallback(vd_on_dismember_fn fn) {
    if (!fn) return 0;
    int removed = 0;
    AcquireSRWLockExclusive(&g_cb_lock);
    for (uint32_t i = 0; i < MAX_CALLBACKS; ++i) {
        if (g_callbacks[i].fn == fn) {
            g_callbacks[i].fn = nullptr;
            g_callbacks[i].user_data = nullptr;
            removed = 1;
        }
    }
    ReleaseSRWLockExclusive(&g_cb_lock);
    return removed;
}

int TriggerDismemberment(
    void* ped_ptr,
    uint32_t part_bit,
    const vd_vec3_t* impact_pos,
    const vd_vec3_t* impact_dir,
    uint32_t weapon_hash,
    int force)
{
    if (!g_game_base || !ped_ptr || part_bit >= 24) return 0;

    void* mgr = *reinterpret_cast<void* const*>(g_game_base + rva::G_DISMEMBERMENT_MGR);
    if (!mgr) return 0;

    auto ctor      = reinterpret_cast<DismemberCtorFn>(g_game_base + rva::DISMEMBER_REQ_CTOR);
    auto set_bit   = reinterpret_cast<DismemberSetFn>(g_game_base + rva::DISMEMBER_SET_BIT);

    uint32_t ped_ref = 0x1FFFFu;
    if (!PedPtrToPoolRef(ped_ptr, &ped_ref) || ped_ref == 0x1FFFFu) {
        LogInfo("TriggerDismemberment: could not map ped=0x%llX to pool ref.",
            static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(ped_ptr)));
        return 0;
    }

    alignas(16) rva::CDismembermentRequest req{};
    ctor(&req);
    req.victim_ped_ref   = ped_ref;
    req.attacker_ped_ref = 0x1FFFFu;
    if (impact_pos) {
        req.impact_pos[0] = impact_pos->x;
        req.impact_pos[1] = impact_pos->y;
        req.impact_pos[2] = impact_pos->z;
    }
    if (impact_dir) {
        req.impact_dir[0] = impact_dir->x;
        req.impact_dir[1] = impact_dir->y;
        req.impact_dir[2] = impact_dir->z;
    }
    if (weapon_hash != 0) req.weapon_hash = weapon_hash;
    req.flag_6c    = 1;
    req.flag_6d    = 1;
    req.force_flag = force ? 1 : 0;

    set_bit(&req, part_bit);
    return DetourDismembermentExecute(mgr, &req) ? 1 : 0;
}

int RegisterLimbCarrierImpl(uint64_t ped_ptr, uint32_t part_bit, uint32_t root_bone_tag) {
    if (!g_game_base || !ped_ptr) return 0;
    const vd_bone_zone_t* z = FindBoneZoneByBit(part_bit);
    uint32_t tag = root_bone_tag ? root_bone_tag : (z ? z->root_bone_tag : 0);
    if (!tag) return 0;

    auto get_skel = reinterpret_cast<GetEntitySkelFn>(g_game_base + rva::GET_ENTITY_SKELETON);
    auto get_idx  = reinterpret_cast<GetBoneIdxFn>(g_game_base + rva::GET_BONE_IDX_FROM_TAG);

    void* ped = reinterpret_cast<void*>(ped_ptr);
    void* skel = get_skel(ped);
    if (!skel) return 0;

    int32_t bone_idx = -1;
    if (!get_idx(skel, tag, &bone_idx) || bone_idx < 0) return 0;

    int res = RegisterCarrier(ped_ptr, skel, part_bit, tag, bone_idx, GetTickCount64());
    if (res) {
        LogInfo("Carrier registered: ped=0x%llX skel=0x%llX bit=%u root_idx=%d",
            static_cast<unsigned long long>(ped_ptr),
            static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(skel)),
            part_bit, bone_idx);
    }
    return res;
}

void* ResolveHandleToPed(const void* ref16) {
    if (!g_game_base || !ref16) return nullptr;
    auto fn = reinterpret_cast<HandleToPedFn>(g_game_base + rva::HANDLE_TO_PED);
    return fn(ref16);
}

bool ConvertPedPtrToRef16(void* ped_ptr, uint64_t out_ref[2]) {
    if (!g_game_base || !ped_ptr || !out_ref) return false;
    out_ref[0] = 0;
    out_ref[1] = 0;
    auto to_ref16 = reinterpret_cast<EntityToRefFn>(g_game_base + rva::ENTITY_TO_REF16);
    to_ref16(ped_ptr, out_ref, 2);
    return (out_ref[0] != 0 || out_ref[1] != 0);
}

} // namespace vd
