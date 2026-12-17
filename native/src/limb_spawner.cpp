#include "limb_spawner.h"
#include "dismember_hook.h"
#include "rva_1021.h"
#include "skeleton_mask.h"

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <vector>

namespace vd {

namespace {

#pragma pack(push, 1)
struct VhEntity {
    uint64_t a = 0;
    uint64_t b = 0;
    bool valid() const { return a != 0 || b != 0; }
    bool operator==(const VhEntity& o) const { return a == o.a && b == o.b; }
    bool operator!=(const VhEntity& o) const { return !(*this == o); }
};

struct VhVec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float _w = 0.0f;
};
#pragma pack(pop)

static_assert(sizeof(VhEntity) == 16, "VhEntity must be 16 bytes");
static_assert(sizeof(VhVec3) == 16, "VhVec3 must be 16 bytes");

using VhKeyboardHandler = void (*)(
    DWORD key, WORD repeats, BYTE scanCode, BOOL isExtended,
    BOOL isWithAlt, BOOL wasDownBefore, BOOL isUpNow);

using ScriptRegisterFn      = void (*)(HMODULE module, void (*main)());
using ScriptUnregisterFn    = void (*)(HMODULE module);
using ScriptWaitFn          = void (*)(DWORD ms);
using NativeInitFn          = void (*)(uint64_t id);
using NativePush64Fn        = void (*)(uint64_t cell);
using NativeCallFn          = uint64_t* (*)();
using NativeExistsFn        = BOOL (*)(uint64_t id);
using KeyboardRegFn         = void (*)(VhKeyboardHandler handler);
using KeyboardUnregFn       = void (*)(VhKeyboardHandler handler);
using SpawnPedFn            = BOOL (*)(uint64_t modelKey, VhVec3 pos, float heading, VhEntity* out);
using ShowNotificationFn    = void (*)(const char* utf8);

struct ViceHookApi {
    HMODULE module = nullptr;
    ScriptRegisterFn   scriptRegister = nullptr;
    ScriptUnregisterFn scriptUnregister = nullptr;
    ScriptWaitFn       scriptWait = nullptr;
    NativeInitFn       nativeInit = nullptr;
    NativePush64Fn     nativePush64 = nullptr;
    NativeCallFn       nativeCall = nullptr;
    NativeExistsFn     nativeExists = nullptr;
    KeyboardRegFn      keyboardRegister = nullptr;
    KeyboardUnregFn    keyboardUnregister = nullptr;
    SpawnPedFn         spawnPed = nullptr;
    ShowNotificationFn showNotification = nullptr;
    bool               ready = false;
};

// Verified GTA VI 1.0.2.1 native IDs (natives.1.0.2.1.json / ViceHook SDK)
namespace nat {
constexpr uint64_t PLAYER_PED_ID                      = 0x6471F11FF69D8A77ull;
constexpr uint64_t DOES_ENTITY_EXIST                  = 0xD1F0E9882BD42914ull;
constexpr uint64_t IS_ENTITY_DEAD                     = 0x18AFB44582A4E077ull;
constexpr uint64_t GET_ENTITY_COORDS                  = 0x6C660BB25792A0F9ull;
constexpr uint64_t GET_ENTITY_HEADING                 = 0x91D0AAF83DCF226Aull;
constexpr uint64_t GET_ENTITY_MODEL                   = 0x6DEF2C9A2589560Cull;
constexpr uint64_t SET_ENTITY_VISIBLE                 = 0x37B27ED0E86B4B03ull;
constexpr uint64_t SET_ENTITY_NO_COLLISION_ENTITY     = 0x7DDC3C721FC840F9ull;
constexpr uint64_t SET_ENTITY_HEALTH                  = 0x742054EA53D89812ull;
constexpr uint64_t APPLY_FORCE_TO_ENTITY_CENTER       = 0xACCB24C8CE258313ull;
constexpr uint64_t GET_ENTITY_PLAYER_FREE_AIMING_AT   = 0xF47CF152597E83EEull;
constexpr uint64_t GET_PED_NEARBY_PEDS                = 0x8173B594DC070A03ull;
constexpr uint64_t IS_PED_HUMAN                       = 0x566D8862467FF9E2ull;
constexpr uint64_t SET_PED_CAN_RAGDOLL                = 0xA95AB1D54ED7C88Full;
constexpr uint64_t CLEAR_PED_TASKS_IMMEDIATELY        = 0x834CDF67555CB075ull;
constexpr uint64_t DELETE_PED                         = 0x066C9A3A33F10EBFull;
constexpr uint64_t REQUEST_OUTFIT_COLLECTION          = 0xF3C87E2F9F2FF6B1ull;
constexpr uint64_t COPY_APPEARANCE_TO_COLLECTION      = 0xC4A66B60B1AB2291ull;
constexpr uint64_t COPY_PED_OUTFIT_TO_COLLECTION      = 0xB50C7619AE6B8700ull;
constexpr uint64_t FORCE_APPLY_OUTFIT_FROM_COLLECTION = 0x445E49C55E96BD9Eull;
constexpr uint64_t RELEASE_OUTFIT_COLLECTION          = 0x8D7FC24751107432ull;
} // namespace nat

struct ActiveCarrierRecord {
    VhEntity entity{};
    uint64_t cped_ptr = 0;
    uint64_t spawned_ms = 0;
};

HMODULE      g_self_module = nullptr;
uintptr_t    g_game_base = 0;
PluginConfig g_cfg{};
ViceHookApi  g_vh{};
bool         g_registered = false;

volatile LONG g_stop_fiber = 0;
volatile LONG g_req_test_sever = 0;
volatile LONG g_req_cycle_zone = 0;
volatile LONG g_req_dump_anatomy = 0;

constexpr uint32_t kTestZones[] = {
    4,  // l_forearm
    7,  // r_forearm
    1,  // head_decap
    10, // l_calf
    13, // r_calf
    5,  // l_upperarm
    8,  // r_upperarm
    11, // l_thigh
    14, // r_thigh
    3,  // l_hand
    6,  // r_hand
    9,  // l_foot
    12  // r_foot
};
uint32_t g_test_zone_cursor = 0;

std::vector<ActiveCarrierRecord> g_carriers;
uint64_t g_last_hotkey_victim_ptr = 0;
VhEntity g_last_hotkey_victim_ent{};

bool BindViceHook() {
    HMODULE vh = GetModuleHandleA("ViceHook.dll");
    if (!vh) return false;

    g_vh.module             = vh;
    g_vh.scriptRegister     = reinterpret_cast<ScriptRegisterFn>(GetProcAddress(vh, "scriptRegister"));
    g_vh.scriptUnregister   = reinterpret_cast<ScriptUnregisterFn>(GetProcAddress(vh, "scriptUnregister"));
    g_vh.scriptWait         = reinterpret_cast<ScriptWaitFn>(GetProcAddress(vh, "scriptWait"));
    g_vh.nativeInit         = reinterpret_cast<NativeInitFn>(GetProcAddress(vh, "nativeInit"));
    g_vh.nativePush64       = reinterpret_cast<NativePush64Fn>(GetProcAddress(vh, "nativePush64"));
    g_vh.nativeCall         = reinterpret_cast<NativeCallFn>(GetProcAddress(vh, "nativeCall"));
    g_vh.nativeExists       = reinterpret_cast<NativeExistsFn>(GetProcAddress(vh, "nativeExists"));
    g_vh.keyboardRegister   = reinterpret_cast<KeyboardRegFn>(GetProcAddress(vh, "keyboardHandlerRegister"));
    g_vh.keyboardUnregister = reinterpret_cast<KeyboardUnregFn>(GetProcAddress(vh, "keyboardHandlerUnregister"));
    g_vh.spawnPed           = reinterpret_cast<SpawnPedFn>(GetProcAddress(vh, "spawnPed"));
    g_vh.showNotification   = reinterpret_cast<ShowNotificationFn>(GetProcAddress(vh, "showNotification"));

    g_vh.ready = g_vh.scriptRegister && g_vh.scriptUnregister && g_vh.scriptWait &&
                 g_vh.nativeInit && g_vh.nativePush64 && g_vh.nativeCall && g_vh.spawnPed;
    return g_vh.ready;
}

template <typename T>
inline void PushCell(const T& v) {
    static_assert(sizeof(T) <= 16, "Native arg cannot exceed 2 cells");
    if constexpr (sizeof(T) <= 8) {
        uint64_t c = 0;
        memcpy(&c, &v, sizeof(T));
        g_vh.nativePush64(c);
    } else {
        uint64_t c[2] = { 0, 0 };
        memcpy(c, &v, sizeof(T));
        g_vh.nativePush64(c[0]);
        g_vh.nativePush64(c[1]);
    }
}

template <typename R, typename... A>
inline R InvokeNative(uint64_t id, A... args) {
    g_vh.nativeInit(id);
    (PushCell(args), ...);
    uint64_t* ret = g_vh.nativeCall();
    if constexpr (!__is_same(R, void)) {
        R out{};
        if (ret) {
            memcpy(&out, ret, sizeof(R));
        }
        return out;
    }
}

void Notify(const char* text) {
    if (g_vh.showNotification && text && text[0]) {
        g_vh.showNotification(text);
    }
}

bool IsReadable(uintptr_t addr, size_t size) {
    if (!addr || size == 0) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi)) == 0) return false;
    if (mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
    uintptr_t region_end = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    return (addr + size) <= region_end;
}

bool IsActiveCarrierPtr(uint64_t cped_ptr) {
    if (!cped_ptr) return false;
    for (const auto& rec : g_carriers) {
        if (rec.cped_ptr == cped_ptr) return true;
    }
    return false;
}

bool IsActiveCarrierEntity(const VhEntity& ent) {
    for (const auto& rec : g_carriers) {
        if (rec.entity == ent) return true;
    }
    return false;
}

std::vector<VhEntity> QueryNearbyPeds(const VhEntity& player) {
    std::vector<VhEntity> out;
    alignas(16) uint64_t buf[8] = {};
    InvokeNative<void>(nat::GET_PED_NEARBY_PEDS, player, reinterpret_cast<uint64_t>(buf), -1);
    const uintptr_t arr = static_cast<uintptr_t>(buf[0]);
    if (!IsReadable(arr, 0x30)) return out;

    const uint64_t* q = reinterpret_cast<const uint64_t*>(arr);
    const uint64_t count = q[2];
    if (count == 0 || count > 256) return out;
    if (!IsReadable(arr + 0x28, static_cast<size_t>(count) * 16u)) return out;

    for (uint64_t i = 0; i < count; ++i) {
        VhEntity e{};
        e.a = q[5 + i * 2];
        e.b = q[6 + i * 2];
        if (e.valid() && e != player && !IsActiveCarrierEntity(e)) {
            out.push_back(e);
        }
    }
    return out;
}

VhEntity FindTargetNpc(const VhEntity& player, float max_dist_m) {
    // Prefer whichever living human NPC the player is free-aiming at
    alignas(16) VhEntity aimed{};
    if (InvokeNative<BOOL>(nat::GET_ENTITY_PLAYER_FREE_AIMING_AT, 0, reinterpret_cast<uint64_t>(&aimed)) &&
        aimed.valid() && aimed != player && !IsActiveCarrierEntity(aimed)) {
        if (InvokeNative<BOOL>(nat::DOES_ENTITY_EXIST, aimed) &&
            InvokeNative<BOOL>(nat::IS_PED_HUMAN, aimed)) {
            return aimed;
        }
    }

    // Fallback: closest human ped within max_dist_m
    const VhVec3 ppos = InvokeNative<VhVec3>(nat::GET_ENTITY_COORDS, player, FALSE);
    const auto peds = QueryNearbyPeds(player);

    VhEntity best{};
    float best_d2 = max_dist_m * max_dist_m;
    for (const auto& cand : peds) {
        if (!InvokeNative<BOOL>(nat::DOES_ENTITY_EXIST, cand)) continue;
        if (!InvokeNative<BOOL>(nat::IS_PED_HUMAN, cand)) continue;
        const VhVec3 cpos = InvokeNative<VhVec3>(nat::GET_ENTITY_COORDS, cand, FALSE);
        const float dx = cpos.x - ppos.x;
        const float dy = cpos.y - ppos.y;
        const float dz = cpos.z - ppos.z;
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < best_d2) {
            best_d2 = d2;
            best = cand;
        }
    }
    return best;
}

void BuildSiblingFilePath(const char* filename, char* out, size_t cap) {
    char path[MAX_PATH] = {};
    DWORD len = g_self_module ? GetModuleFileNameA(g_self_module, path, MAX_PATH) : 0;
    if (len > 0 && len < MAX_PATH) {
        char* slash = strrchr(path, '\\');
        if (!slash) slash = strrchr(path, '/');
        if (slash) {
            *(slash + 1) = '\0';
            snprintf(out, cap, "%s%s", path, filename);
            return;
        }
    }
    snprintf(out, cap, "%s", filename);
}

void CleanupExpiredCarriers(bool force_all) {
    const uint64_t now_ms = GetTickCount64();
    const uint64_t ttl_ms = static_cast<uint64_t>(g_cfg.limb_lifetime_sec) * 1000ULL;

    for (size_t i = 0; i < g_carriers.size();) {
        ActiveCarrierRecord& rec = g_carriers[i];
        const bool exists = !force_all && (InvokeNative<BOOL>(nat::DOES_ENTITY_EXIST, rec.entity) != FALSE);
        const bool expired = (g_cfg.limb_lifetime_sec > 0) && ((now_ms - rec.spawned_ms) > ttl_ms);
        const bool over_cap = (g_carriers.size() > g_cfg.max_active_limbs) && (i == 0);

        if (force_all || !exists || expired || over_cap) {
            UnregisterCarrier(rec.cped_ptr);
            if (exists) {
                InvokeNative<void>(nat::DELETE_PED, reinterpret_cast<uint64_t>(&rec.entity));
            }
            g_carriers.erase(g_carriers.begin() + static_cast<ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
}

void SpawnDetachedLimbFromEvent(const vd_dismember_event_t& ev) {
    if (!g_cfg.enabled || ev.victim_ped_ptr == 0) return;
    if (IsActiveCarrierPtr(ev.victim_ped_ptr)) return;

    void* victim_cped = reinterpret_cast<void*>(static_cast<uintptr_t>(ev.victim_ped_ptr));
    VhEntity victim{};
    if (!ConvertPedPtrToRef16(victim_cped, &victim.a)) {
        if (ev.victim_ped_ptr == g_last_hotkey_victim_ptr && g_last_hotkey_victim_ent.valid()) {
            victim = g_last_hotkey_victim_ent;
        } else {
            LogInfo("SpawnDetachedLimb: failed to convert victim ped=0x%llX to Entity handle.",
                static_cast<unsigned long long>(ev.victim_ped_ptr));
            return;
        }
    }

    if (!InvokeNative<BOOL>(nat::DOES_ENTITY_EXIST, victim)) return;

    const uint64_t model_key = InvokeNative<uint64_t>(nat::GET_ENTITY_MODEL, victim);
    if (model_key == 0) return;

    const float heading = InvokeNative<float>(nat::GET_ENTITY_HEADING, victim);

    // 1. Copy exact original victim NPC appearance (face, skin tone, makeup, tanlines) + outfit
    int coll_id = 0;
    if (g_cfg.preserve_original_appearance) {
        coll_id = InvokeNative<int>(nat::REQUEST_OUTFIT_COLLECTION);
        if (coll_id != 0) {
            InvokeNative<BOOL>(nat::COPY_APPEARANCE_TO_COLLECTION, victim, coll_id);
            InvokeNative<BOOL>(nat::COPY_PED_OUTFIT_TO_COLLECTION, victim, coll_id);
        }
    }

    // Enforce active limb budget before spawning
    while (g_carriers.size() >= g_cfg.max_active_limbs && !g_carriers.empty()) {
        ActiveCarrierRecord oldest = g_carriers.front();
        g_carriers.erase(g_carriers.begin());
        UnregisterCarrier(oldest.cped_ptr);
        if (InvokeNative<BOOL>(nat::DOES_ENTITY_EXIST, oldest.entity)) {
            InvokeNative<void>(nat::DELETE_PED, reinterpret_cast<uint64_t>(&oldest.entity));
        }
    }

    VhVec3 spawn_pos{ ev.world_pos.x, ev.world_pos.y, ev.world_pos.z + 0.05f, 0.0f };
    if (spawn_pos.x == 0.0f && spawn_pos.y == 0.0f && spawn_pos.z <= 0.1f) {
        spawn_pos = InvokeNative<VhVec3>(nat::GET_ENTITY_COORDS, victim, FALSE);
        spawn_pos.z += 0.9f;
    }

    // 2. Spawn carrier ped (waits internally via scriptWait)
    VhEntity carrier{};
    if (!g_vh.spawnPed(model_key, spawn_pos, heading, &carrier) || !carrier.valid()) {
        if (coll_id != 0) InvokeNative<void>(nat::RELEASE_OUTFIT_COLLECTION, coll_id);
        LogInfo("SpawnDetachedLimb: ViceHook::spawnPed failed for model=0x%016llX",
            static_cast<unsigned long long>(model_key));
        return;
    }

    // 3. Apply original NPC face/skin/makeup/clothing immediately on the carrier
    if (coll_id != 0) {
        InvokeNative<BOOL>(nat::FORCE_APPLY_OUTFIT_FROM_COLLECTION, coll_id, uint64_t(0), carrier, 1);
        InvokeNative<void>(nat::RELEASE_OUTFIT_COLLECTION, coll_id);
    }

    void* carrier_cped = ResolveHandleToPed(&carrier);
    if (!carrier_cped) {
        LogInfo("SpawnDetachedLimb: ResolveHandleToPed failed for spawned carrier.");
        InvokeNative<void>(nat::DELETE_PED, reinterpret_cast<uint64_t>(&carrier));
        return;
    }
    const uint64_t carrier_cped_u64 = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(carrier_cped));

    // 4. Lock inverse crSkeleton mask onto carrier so ONLY the severed subtree renders
    if (!RegisterLimbCarrierImpl(carrier_cped_u64, ev.part_bit, ev.root_bone_tag)) {
        LogInfo("SpawnDetachedLimb: RegisterLimbCarrierImpl failed (bit=%u tag=0x%08X)",
            ev.part_bit, ev.root_bone_tag);
    }

    g_carriers.push_back(ActiveCarrierRecord{ carrier, carrier_cped_u64, GetTickCount64() });

    // 5. Make visible, prevent clipping with victim, switch to floppy ragdoll corpse + impulse
    InvokeNative<void>(nat::SET_ENTITY_VISIBLE, carrier, TRUE);
    InvokeNative<void>(nat::SET_ENTITY_NO_COLLISION_ENTITY, carrier, victim, TRUE);
    InvokeNative<void>(nat::SET_PED_CAN_RAGDOLL, carrier, TRUE);
    InvokeNative<void>(nat::CLEAR_PED_TASKS_IMMEDIATELY, carrier, FALSE, FALSE);

    const VhEntity zero_ent{};
    InvokeNative<void>(nat::SET_ENTITY_HEALTH, carrier, 0, zero_ent, FALSE, FALSE);

    const vd_bone_zone_t* z = FindBoneZoneByBit(ev.part_bit);
    const float spd = (z ? z->ejection_speed : 3.2f) * g_cfg.impulse_scale;
    VhVec3 impulse{
        (ev.impact_dir.x != 0.0f ? ev.impact_dir.x : 0.45f) * spd,
        (ev.impact_dir.y != 0.0f ? ev.impact_dir.y : 0.25f) * spd,
        (ev.impact_dir.z != 0.0f ? ev.impact_dir.z : 0.85f) * spd,
        0.0f
    };
    InvokeNative<void>(nat::APPLY_FORCE_TO_ENTITY_CENTER, carrier, 1, impulse, FALSE, FALSE, TRUE, FALSE);

    LogInfo("Spawned detached original-NPC limb: victim=0x%llX carrier=0x%llX bit=%u (%s)",
        static_cast<unsigned long long>(ev.victim_ped_ptr),
        static_cast<unsigned long long>(carrier_cped_u64),
        ev.part_bit,
        z ? z->zone_id : "unknown");
}

void HandleHotkeyCycleZone() {
    constexpr uint32_t count = static_cast<uint32_t>(sizeof(kTestZones) / sizeof(kTestZones[0]));
    g_test_zone_cursor = (g_test_zone_cursor + 1u) % count;
    const uint32_t bit = kTestZones[g_test_zone_cursor];
    const vd_bone_zone_t* z = FindBoneZoneByBit(bit);
    char msg[128];
    snprintf(msg, sizeof(msg), "ViceDismemberment: zona de teste [%s] (bit %u)",
        z ? z->zone_id : "?", bit);
    Notify(msg);
    LogInfo("%s", msg);
}

void HandleHotkeyDumpAnatomy() {
    char out_path[MAX_PATH] = {};
    BuildSiblingFilePath("ViceDismemberment_anatomy_live.json", out_path, sizeof(out_path));
    if (DumpLiveAnatomyJson(g_game_base, out_path)) {
        Notify("ViceDismemberment: anatomia salva em plugins/ViceDismemberment_anatomy_live.json");
        LogInfo("Dumped live anatomy to %s", out_path);
    } else {
        Notify("ViceDismemberment: falha ao salvar dump de anatomia");
    }
}

void HandleHotkeyTestSever() {
    const VhEntity player = InvokeNative<VhEntity>(nat::PLAYER_PED_ID);
    if (!player.valid()) {
        Notify("ViceDismemberment: jogador invalido neste momento");
        return;
    }

    const VhEntity victim = FindTargetNpc(player, 12.0f);
    if (!victim.valid()) {
        Notify("ViceDismemberment: nenhum NPC proximo (aponte ou chegue a ate 12m)");
        LogInfo("TestSever hotkey pressed: no human NPC found within 12m.");
        return;
    }

    void* victim_cped = ResolveHandleToPed(&victim);
    if (!victim_cped) {
        Notify("ViceDismemberment: falha ao resolver ponteiro do NPC");
        return;
    }

    g_last_hotkey_victim_ptr = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(victim_cped));
    g_last_hotkey_victim_ent = victim;

    const uint32_t bit = kTestZones[g_test_zone_cursor];
    const vd_bone_zone_t* z = FindBoneZoneByBit(bit);
    const VhVec3 vpos = InvokeNative<VhVec3>(nat::GET_ENTITY_COORDS, victim, FALSE);
    const vd_vec3_t pos{ vpos.x, vpos.y, vpos.z + 0.9f };
    const vd_vec3_t dir{ 0.45f, 0.25f, 0.95f };

    const int ok = TriggerDismemberment(victim_cped, bit, &pos, &dir, 0x77710C3Eu, 1);
    char msg[160];
    if (ok) {
        snprintf(msg, sizeof(msg), "ViceDismemberment: membro [%s] decepado!", z ? z->zone_id : "?");
    } else {
        snprintf(msg, sizeof(msg), "ViceDismemberment: ped recusou desmembramento (%s)", z ? z->zone_id : "?");
    }
    Notify(msg);
}

void OnKeyEvent(
    DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDownBefore, BOOL isUpNow)
{
    if (!g_cfg.debug_hotkeys) return;
    if (wasDownBefore || isUpNow) return;

    if (key == g_cfg.test_sever_vk) {
        InterlockedExchange(&g_req_test_sever, 1);
    } else if (key == g_cfg.cycle_zone_vk) {
        InterlockedExchange(&g_req_cycle_zone, 1);
    } else if (key == g_cfg.dump_anatomy_vk) {
        InterlockedExchange(&g_req_dump_anatomy, 1);
    }
}

void LimbSpawnerFiber() {
    LogInfo("ViceHook script fiber started (test_vk=0x%02X, cycle_vk=0x%02X, dump_vk=0x%02X).",
        g_cfg.test_sever_vk, g_cfg.cycle_zone_vk, g_cfg.dump_anatomy_vk);
    Notify("ViceDismemberment ativo! Atire p/ decepar | INSERT=Testar | DELETE=Trocar membro");

    while (!InterlockedCompareExchange(&g_stop_fiber, 0, 0)) {
        if (InterlockedExchange(&g_req_cycle_zone, 0)) {
            HandleHotkeyCycleZone();
        }
        if (InterlockedExchange(&g_req_dump_anatomy, 0)) {
            HandleHotkeyDumpAnatomy();
        }
        if (InterlockedExchange(&g_req_test_sever, 0)) {
            HandleHotkeyTestSever();
        }

        vd_dismember_event_t ev{};
        while (PopEvent(&ev)) {
            SpawnDetachedLimbFromEvent(ev);
        }

        CleanupExpiredCarriers(false);
        g_vh.scriptWait(0);
    }

    CleanupExpiredCarriers(true);
}

} // namespace

bool InitLimbSpawner(HMODULE self_module, uintptr_t game_base, const PluginConfig& cfg) {
    g_self_module = self_module;
    g_game_base = game_base;
    g_cfg = cfg;
    InterlockedExchange(&g_stop_fiber, 0);

    // Wait briefly if ViceHook.dll is loaded slightly after us
    for (int i = 0; i < 40; ++i) {
        if (BindViceHook()) break;
        Sleep(100);
    }

    if (!g_vh.ready) {
        LogInfo("WARNING: ViceHook.dll exports unavailable; automatic limb spawning disabled.");
        return false;
    }

    g_vh.scriptRegister(self_module, &LimbSpawnerFiber);
    if (g_vh.keyboardRegister) {
        g_vh.keyboardRegister(&OnKeyEvent);
    }
    g_registered = true;
    LogInfo("ViceHook integration registered cleanly.");
    return true;
}

void ShutdownLimbSpawner() {
    InterlockedExchange(&g_stop_fiber, 1);
    if (g_registered && g_vh.ready) {
        if (g_vh.keyboardUnregister) {
            g_vh.keyboardUnregister(&OnKeyEvent);
        }
        if (g_vh.scriptUnregister && g_self_module) {
            g_vh.scriptUnregister(g_self_module);
        }
        g_registered = false;
    }
}

} // namespace vd
