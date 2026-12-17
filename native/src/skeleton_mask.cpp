#include "skeleton_mask.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdio.h>
#include <string.h>

namespace vd {

namespace {

SRWLOCK g_carrier_lock = SRWLOCK_INIT;
CarrierMaskEntry g_carriers[MAX_ACTIVE_CARRIERS] = {};

// Complete 24-bit dismemberment zone table grounded in GTA VI 1.0.2.1 (0x063FA6C0 & DismemberLimbAlt)
const vd_bone_zone_t kBoneZones[24] = {
    {  0, 0x34C53E77u, 0x912C4DB2u, 0x00000000u,  4.8f, 4.5f, "head_explode",      "SKEL_Head" },
    {  1, 0x34C53E77u, 0x912C4DB2u, 0x00000000u,  4.8f, 3.8f, "head_decap",        "SKEL_Head" },
    {  2, 0x912C4DB2u, 0x2B3FA955u, 0x00000000u,  5.0f, 3.2f, "reserved_neck",     "SKEL_Neck_1" },
    {  3, 0xA49BBD43u, 0x052EA8FAu, 0xA723F973u,  0.6f, 4.2f, "l_hand",            "SKEL_L_Hand" },
    {  4, 0x052EA8FAu, 0x3363E579u, 0xE44451CCu,  1.8f, 3.6f, "l_forearm",         "SKEL_L_Forearm" },
    {  5, 0x3363E579u, 0xE86C0FA8u, 0xE44451CCu,  3.5f, 3.0f, "l_upperarm",        "SKEL_L_UpperArm" },
    {  6, 0xB35ABA83u, 0xB409B89Du, 0x2C577F37u,  0.6f, 4.2f, "r_hand",            "SKEL_R_Hand" },
    {  7, 0xB409B89Du, 0x0295D8F8u, 0xEE21E2CBu,  1.8f, 3.6f, "r_forearm",         "SKEL_R_Forearm" },
    {  8, 0x0295D8F8u, 0x6F069F3Bu, 0xEE21E2CBu,  3.5f, 3.0f, "r_upperarm",        "SKEL_R_UpperArm" },
    {  9, 0x3EC3BB37u, 0xAF6F89C0u, 0x32D893FFu,  1.1f, 3.9f, "l_foot",            "SKEL_L_Foot" },
    { 10, 0xAF6F89C0u, 0x3314F242u, 0x4D88DE50u,  3.8f, 3.1f, "l_calf",            "SKEL_L_Calf" },
    { 11, 0x3314F242u, 0x6E6C60F1u, 0x4D88DE50u,  9.5f, 2.4f, "l_thigh",           "SKEL_L_Thigh" },
    { 12, 0xAFCE3373u, 0xD1BD2D01u, 0x2398C46Eu,  1.1f, 3.9f, "r_foot",            "SKEL_R_Foot" },
    { 13, 0xD1BD2D01u, 0x364E7F26u, 0x5B065133u,  3.8f, 3.1f, "r_calf",            "SKEL_R_Calf" },
    { 14, 0x364E7F26u, 0x6E6C60F1u, 0x5B065133u,  9.5f, 2.4f, "r_thigh",           "SKEL_R_Thigh" },
    { 15, 0xA49BBD43u, 0x052EA8FAu, 0xE44451CCu,  0.4f, 4.2f, "l_arm_distal_sub0", "SKEL_L_Hand" },
    { 16, 0xA49BBD43u, 0x052EA8FAu, 0xE44451CCu,  0.4f, 4.2f, "l_arm_distal_sub1", "SKEL_L_Hand" },
    { 17, 0xB35ABA83u, 0xB409B89Du, 0xEE21E2CBu,  0.4f, 4.2f, "r_arm_distal_sub0", "SKEL_R_Hand" },
    { 18, 0xB35ABA83u, 0xB409B89Du, 0xEE21E2CBu,  0.4f, 4.2f, "r_arm_distal_sub1", "SKEL_R_Hand" },
    { 19, 0x3EC3BB37u, 0xAF6F89C0u, 0x4D88DE50u,  0.8f, 3.8f, "l_leg_distal_sub0", "SKEL_L_Foot" },
    { 20, 0x3EC3BB37u, 0xAF6F89C0u, 0x4D88DE50u,  0.8f, 3.8f, "l_leg_distal_sub1", "SKEL_L_Foot" },
    { 21, 0xAFCE3373u, 0xD1BD2D01u, 0x5B065133u,  0.8f, 3.8f, "r_leg_distal_sub0", "SKEL_R_Foot" },
    { 22, 0xAFCE3373u, 0xD1BD2D01u, 0x5B065133u,  0.8f, 3.8f, "r_leg_distal_sub1", "SKEL_R_Foot" },
    { 23, 0xD6C8A0F5u, 0x6E6C60F1u, 0x00000000u, 18.0f, 2.0f, "torso_special",     "SKEL_Spine2" }
};

} // namespace

int ApplyInverseSkeletonMask(rva::CrSkeletonHeader* skel, int32_t kept_root_idx) {
    if (!skel || !skel->m_Buffer) return 0;
    const int32_t n_all = skel->m_TotalBoneCount;
    const int32_t n_lod = skel->m_LodBoneCount;
    if (n_all <= 0 || n_all > 1024 || n_lod <= 0 || n_lod > 1024) return 0;
    if (kept_root_idx < 0 || kept_root_idx >= n_all) return 0;

    uint8_t* buf = skel->m_Buffer;
    const size_t obj_offset    = static_cast<size_t>(n_lod) * 48u + 0x30u;
    const size_t remap_offset  = static_cast<size_t>(n_lod) * 96u + 0x30u;
    const size_t parent_offset = remap_offset + static_cast<size_t>(n_all) * 2u;

    auto* obj_xforms   = reinterpret_cast<rva::CrBoneTransform*>(buf + obj_offset);
    const auto* remap  = reinterpret_cast<const int16_t*>(buf + remap_offset);
    const auto* parent = reinterpret_cast<const int16_t*>(buf + parent_offset);

    // 1. Compute kept-subtree bitmask via upward ancestor check (handles arbitrary bone ordering)
    uint8_t keep[1024];
    memset(keep, 0, static_cast<size_t>(n_all));
    keep[kept_root_idx] = 1;

    for (int32_t i = 0; i < n_all; ++i) {
        int32_t cur = i;
        int32_t guard = 0;
        while (cur >= 0 && cur < n_all && guard++ < 64) {
            if (keep[cur]) {
                keep[i] = 1;
                break;
            }
            cur = parent[cur];
        }
    }

    // 2. Determine cut-root object-space position so collapsed bones sit inside the cut plane
    float cut_pos[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    int16_t root_slot = remap[kept_root_idx];
    if (root_slot >= 0 && root_slot < n_lod) {
        memcpy(cut_pos, obj_xforms[root_slot].pos, sizeof(cut_pos));
    }

    // 3. Collapse every non-subtree LOD bone slot to scale=(0,0,0,1) at cut_pos
    uint8_t slot_keep[1024];
    memset(slot_keep, 0, static_cast<size_t>(n_lod));
    for (int32_t i = 0; i < n_all; ++i) {
        if (keep[i]) {
            int16_t slot = remap[i];
            if (slot >= 0 && slot < n_lod) {
                slot_keep[slot] = 1;
            }
        }
    }

    int collapsed_count = 0;
    for (int32_t slot = 0; slot < n_lod; ++slot) {
        if (!slot_keep[slot]) {
            obj_xforms[slot].pos[0] = cut_pos[0];
            obj_xforms[slot].pos[1] = cut_pos[1];
            obj_xforms[slot].pos[2] = cut_pos[2];
            obj_xforms[slot].pos[3] = 1.0f;
            obj_xforms[slot].scale[0] = 0.0f;
            obj_xforms[slot].scale[1] = 0.0f;
            obj_xforms[slot].scale[2] = 0.0f;
            obj_xforms[slot].scale[3] = 1.0f;
            ++collapsed_count;
        }
    }
    return collapsed_count;
}

void InitCarrierRegistry() {
    AcquireSRWLockExclusive(&g_carrier_lock);
    memset(g_carriers, 0, sizeof(g_carriers));
    ReleaseSRWLockExclusive(&g_carrier_lock);
}

int RegisterCarrier(uint64_t ped_ptr, void* skel_ptr, uint32_t part_bit, uint32_t root_bone_tag, int32_t root_idx, uint64_t now_ms) {
    if (!ped_ptr && !skel_ptr) return 0;
    AcquireSRWLockExclusive(&g_carrier_lock);

    int slot = -1;
    uint64_t oldest_ms = UINT64_MAX;
    int oldest_slot = 0;
    for (uint32_t i = 0; i < MAX_ACTIVE_CARRIERS; ++i) {
        if (g_carriers[i].active && ((ped_ptr && g_carriers[i].ped_ptr == ped_ptr) || (skel_ptr && g_carriers[i].skeleton_ptr == skel_ptr))) {
            slot = static_cast<int>(i);
            break;
        }
        if (!g_carriers[i].active && slot < 0) {
            slot = static_cast<int>(i);
        }
        if (g_carriers[i].active && g_carriers[i].created_ms < oldest_ms) {
            oldest_ms = g_carriers[i].created_ms;
            oldest_slot = static_cast<int>(i);
        }
    }
    if (slot < 0) slot = oldest_slot;

    g_carriers[slot].ped_ptr        = ped_ptr;
    g_carriers[slot].skeleton_ptr   = skel_ptr;
    g_carriers[slot].part_bit       = part_bit;
    g_carriers[slot].root_bone_tag  = root_bone_tag;
    g_carriers[slot].cached_root_idx = root_idx;
    g_carriers[slot].created_ms     = now_ms;
    g_carriers[slot].active         = true;

    ReleaseSRWLockExclusive(&g_carrier_lock);
    return 1;
}

int UnregisterCarrier(uint64_t ped_ptr) {
    if (!ped_ptr) return 0;
    int removed = 0;
    AcquireSRWLockExclusive(&g_carrier_lock);
    for (uint32_t i = 0; i < MAX_ACTIVE_CARRIERS; ++i) {
        if (g_carriers[i].active && g_carriers[i].ped_ptr == ped_ptr) {
            g_carriers[i].active = false;
            removed = 1;
        }
    }
    ReleaseSRWLockExclusive(&g_carrier_lock);
    return removed;
}

uint32_t GetActiveCarrierCount() {
    uint32_t count = 0;
    AcquireSRWLockShared(&g_carrier_lock);
    for (uint32_t i = 0; i < MAX_ACTIVE_CARRIERS; ++i) {
        if (g_carriers[i].active) ++count;
    }
    ReleaseSRWLockShared(&g_carrier_lock);
    return count;
}

void ProcessSkeletonMaskIfCarrier(void* skel_ptr) {
    if (!skel_ptr) return;
    int32_t root_idx = -1;
    uint32_t root_tag = 0;

    AcquireSRWLockShared(&g_carrier_lock);
    for (uint32_t i = 0; i < MAX_ACTIVE_CARRIERS; ++i) {
        if (g_carriers[i].active && g_carriers[i].skeleton_ptr == skel_ptr) {
            root_idx = g_carriers[i].cached_root_idx;
            root_tag = g_carriers[i].root_bone_tag;
            break;
        }
    }
    ReleaseSRWLockShared(&g_carrier_lock);

    if (root_idx >= 0) {
        ApplyInverseSkeletonMask(reinterpret_cast<rva::CrSkeletonHeader*>(skel_ptr), root_idx);
    } else if (root_tag != 0) {
        // Fallback: if root_idx wasn't cached yet, it will be resolved by dismember_hook
    }
}

const vd_bone_zone_t* GetBoneZoneTable(uint32_t* out_count) {
    if (out_count) *out_count = 24;
    return kBoneZones;
}

const vd_bone_zone_t* FindBoneZoneByBit(uint32_t bit) {
    if (bit >= 24) return nullptr;
    return &kBoneZones[bit];
}

int DumpLiveAnatomyJson(uintptr_t game_base, const char* out_path) {
    if (!game_base || !out_path || !out_path[0]) return 0;

    FILE* fp = fopen(out_path, "wb");
    if (!fp) return 0;

    uint16_t tbl_count = *reinterpret_cast<const uint16_t*>(game_base + rva::G_DISMEMBERMENT_TABLE_COUNT);
    const uint8_t* tbl_ptr = *reinterpret_cast<const uint8_t* const*>(game_base + rva::G_DISMEMBERMENT_TABLE_PTR);

    fprintf(fp, "{\n  \"schema\": \"vice_dismemberment.live_dump.v1\",\n");
    fprintf(fp, "  \"dismemberment_table_count\": %u,\n", static_cast<unsigned>(tbl_count));
    fprintf(fp, "  \"dismemberment_table_entries\": [\n");
    if (tbl_ptr && tbl_count > 0 && tbl_count < 4096) {
        // Each RB-tree / sorted map node observed in LookupDismemberInfo (0x009971E1: shl r9, 5 -> 32-byte stride)
        for (uint16_t i = 0; i < tbl_count; ++i) {
            const uint8_t* entry = tbl_ptr + static_cast<size_t>(i) * 32u;
            uint32_t key_hash = *reinterpret_cast<const uint32_t*>(entry + 0);
            uint64_t val_ptr  = *reinterpret_cast<const uint64_t*>(entry + 8);
            fprintf(fp, "    {\"index\": %u, \"key_hash\": \"0x%08X\", \"info_ptr\": \"0x%016llX\"}%s\n",
                static_cast<unsigned>(i),
                key_hash,
                static_cast<unsigned long long>(val_ptr),
                (i + 1 < tbl_count) ? "," : "");
        }
    }
    fprintf(fp, "  ],\n  \"zones\": [\n");
    for (uint32_t i = 0; i < 24; ++i) {
        const auto& z = kBoneZones[i];
        fprintf(fp, "    {\"bit\": %u, \"id\": \"%s\", \"bone\": \"%s\", \"tag\": \"0x%08X\", \"block_hash\": \"0x%08X\"}%s\n",
            z.bit, z.zone_id, z.root_bone_name, z.root_bone_tag, z.block_hash,
            (i + 1 < 24) ? "," : "");
    }
    fprintf(fp, "  ]\n}\n");
    fclose(fp);
    return 1;
}

} // namespace vd
