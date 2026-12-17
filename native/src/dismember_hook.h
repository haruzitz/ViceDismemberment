#pragma once

#include "config.h"
#include "vice_dismember_api.h"
#include <stdint.h>

namespace vd {

bool InstallAllHooks(uintptr_t game_base, const PluginConfig& cfg);
void UninstallAllHooks();

uintptr_t GetGameBase();
bool AreHooksReady();

void PushEvent(const vd_dismember_event_t& ev);
int  PopEvent(vd_dismember_event_t* out_ev);

int  AddCallback(vd_on_dismember_fn fn, void* user_data);
int  RemoveCallback(vd_on_dismember_fn fn);

int  TriggerDismemberment(
    void* ped_ptr,
    uint32_t part_bit,
    const vd_vec3_t* impact_pos,
    const vd_vec3_t* impact_dir,
    uint32_t weapon_hash,
    int force);

int  RegisterLimbCarrierImpl(uint64_t ped_ptr, uint32_t part_bit, uint32_t root_bone_tag);

void* ResolveHandleToPed(const void* ref16);
bool  ConvertPedPtrToRef16(void* ped_ptr, uint64_t out_ref[2]);

} // namespace vd
