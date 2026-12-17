#pragma once

#include <stdint.h>
#include <stddef.h>

namespace vd::rva {

// Verified GTA VI Xbox Series 1.0.2.1 (game_scarlett_master.exe) identity
constexpr uint32_t TARGET_COFF_TIMESTAMP = 0x6AF783D4u;
constexpr uint32_t TARGET_IMAGE_SIZE     = 184995840u;

// Global managers & pools
constexpr uint32_t G_DISMEMBERMENT_MGR         = 0x0AB56D88u;
constexpr uint32_t G_DISMEMBERMENT_TABLE_PTR   = 0x0AB567E0u;
constexpr uint32_t G_DISMEMBERMENT_TABLE_COUNT = 0x0AB567E8u;
constexpr uint32_t G_PED_POOL                  = 0x0ABB6918u;

// Dismemberment subsystem
constexpr uint32_t DISMEMBER_REQ_CTOR     = 0x01BFC6F0u;
constexpr uint32_t DISMEMBER_SET_BIT      = 0x01B77B50u;
constexpr uint32_t DISMEMBERMENT_EXECUTE  = 0x033A8E00u;
constexpr uint32_t EXPLODE_PED_HEAD       = 0x04BE85F0u;

// Skeleton & bone math
constexpr uint32_t GET_ENTITY_SKELETON         = 0x04E258A0u;
constexpr uint32_t GET_BONE_IDX_FROM_TAG       = 0x000746E0u;
constexpr uint32_t GET_ENTITY_BONE_POS         = 0x00AAA700u;
constexpr uint32_t CRSKELETON_UPDATE           = 0x04DA4DB0u;
constexpr uint32_t CRSKELETON_POSE_FUSED       = 0x04DA5740u;
constexpr uint32_t CRSKELETON_GET_GLOBAL_MTX   = 0x04FB4F10u;

// Entity / pool / script loop
constexpr uint32_t ENTITY_TO_REF16             = 0x002A6520u;
constexpr uint32_t HANDLE_TO_ENTITY            = 0x05310CD0u;
constexpr uint32_t HANDLE_TO_PED               = 0x0526E340u;
constexpr uint32_t SCRIPT_TICK                 = 0x03DE2550u; // Reference only (hooked by VISE)

// Appearance & outfit cloning internals
constexpr uint32_t COPY_APPEARANCE_TO_OUTFIT   = 0x03EB83C0u;
constexpr uint32_t COPY_PED_OUTFIT_TO_COLL     = 0x03EB82B0u;
constexpr uint32_t CREATE_PED_OUTFIT           = 0x02145CF0u;
constexpr uint32_t CLONE_PED_ASYNC             = 0x04BEDDE0u;

// Exact 6-byte prologue expectations (pre-E9 detour)
constexpr uint8_t PROLOGUE_DISMEMBER_EXEC[6] = { 0x41, 0x57, 0x41, 0x56, 0x41, 0x55 };
constexpr uint8_t PROLOGUE_POSE_FUSED[6]     = { 0x41, 0x57, 0x41, 0x56, 0x41, 0x55 };
constexpr uint8_t PROLOGUE_SKEL_UPDATE[6]    = { 0x56, 0x57, 0x48, 0x83, 0xEC, 0x28 };
constexpr uint8_t PROLOGUE_SCRIPT_TICK[6]    = { 0x41, 0x57, 0x41, 0x56, 0x41, 0x55 };

// Engine struct layouts verified from disassembly
struct alignas(16) CDismembermentRequest {
    uint32_t victim_ped_ref;   // +0x00
    uint32_t attacker_ped_ref; // +0x04
    uint32_t pad_08[2];        // +0x08
    float    impact_pos[4];    // +0x10
    float    impact_dir[4];    // +0x20
    float    aux_30[4];        // +0x30
    float    aux_40[4];        // +0x40
    uint64_t sentinel_50;      // +0x50
    uint32_t pad_58[2];        // +0x58
    uint64_t part_bitmask;     // +0x60
    uint32_t weapon_hash;      // +0x68
    uint8_t  flag_6c;          // +0x6C
    uint8_t  flag_6d;          // +0x6D
    uint8_t  force_flag;       // +0x6E
    uint8_t  pad_6f;           // +0x6F
};

static_assert(sizeof(CDismembermentRequest) == 0x70, "CDismembermentRequest must be 0x70 bytes");
static_assert(offsetof(CDismembermentRequest, impact_pos) == 0x10, "impact_pos offset");
static_assert(offsetof(CDismembermentRequest, impact_dir) == 0x20, "impact_dir offset");
static_assert(offsetof(CDismembermentRequest, part_bitmask) == 0x60, "part_bitmask offset");
static_assert(offsetof(CDismembermentRequest, weapon_hash) == 0x68, "weapon_hash offset");
static_assert(offsetof(CDismembermentRequest, force_flag) == 0x6E, "force_flag offset");

struct alignas(16) CrBoneTransform {
    float quat[4];  // +0x00
    float pos[4];   // +0x10
    float scale[4]; // +0x20
};
static_assert(sizeof(CrBoneTransform) == 48, "CrBoneTransform must be 48 bytes");

struct CrSkeletonHeader {
    uint8_t* m_Buffer;           // +0x00
    float*   m_ParentMtx;        // +0x08
    uint32_t pad_10;             // +0x10
    int32_t  m_NumSkelDatas;     // +0x14
    void**   m_SkelDatas;        // +0x18
    uint8_t  pad_20[0x1B0];      // +0x20..0x1CF
    int32_t  m_PrimaryBoneCount; // +0x1D0
    int32_t  m_TotalBoneCount;   // +0x1D4 (N_all)
    int32_t  m_LodBoneCount;     // +0x1D8 (N_lod)
};
static_assert(offsetof(CrSkeletonHeader, m_TotalBoneCount) == 0x1D4, "m_TotalBoneCount offset");
static_assert(offsetof(CrSkeletonHeader, m_LodBoneCount) == 0x1D8, "m_LodBoneCount offset");

} // namespace vd::rva
