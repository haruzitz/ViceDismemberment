#pragma once

#include "rva_1021.h"
#include "vice_dismember_api.h"
#include <stdint.h>

namespace vd {

constexpr uint32_t MAX_ACTIVE_CARRIERS = 64;

struct CarrierMaskEntry {
    uint64_t ped_ptr;
    void*    skeleton_ptr;
    uint32_t part_bit;
    uint32_t root_bone_tag;
    int32_t  cached_root_idx;
    uint64_t created_ms;
    bool     active;
};

// Pure algorithm (shared with unit tests):
// Given a crSkeletonHeader and a kept root logical bone index, marks all bones
// in the root's child subtree as kept and collapses all other bones in the
// m_Buffer object-space TRS transforms to scale = (0,0,0,1) at root_pos.
int ApplyInverseSkeletonMask(rva::CrSkeletonHeader* skel, int32_t kept_root_idx);

// Registry management (thread-safe)
void InitCarrierRegistry();
int  RegisterCarrier(uint64_t ped_ptr, void* skel_ptr, uint32_t part_bit, uint32_t root_bone_tag, int32_t root_idx, uint64_t now_ms);
int  UnregisterCarrier(uint64_t ped_ptr);
uint32_t GetActiveCarrierCount();

// Called from crSkeleton::Update and crSkeleton::PoseAndUpdateFused post-hooks
void ProcessSkeletonMaskIfCarrier(void* skel_ptr);

// Lookup static bone zone table (24 entries)
const vd_bone_zone_t* GetBoneZoneTable(uint32_t* out_count);
const vd_bone_zone_t* FindBoneZoneByBit(uint32_t bit);

// Dump live game anatomy & dismemberment table to JSON
int DumpLiveAnatomyJson(uintptr_t game_base, const char* out_path);

} // namespace vd
