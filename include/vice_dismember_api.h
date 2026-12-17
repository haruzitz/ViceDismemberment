#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VD_API_VERSION 0x00010000u

typedef struct vd_vec3_t {
    float x;
    float y;
    float z;
} vd_vec3_t;

typedef enum vd_part_bit_t {
    VD_BIT_HEAD_EXPLODE    = 0,
    VD_BIT_HEAD_DECAP      = 1,
    VD_BIT_NECK_RESERVED   = 2,
    VD_BIT_L_HAND          = 3,
    VD_BIT_L_FOREARM       = 4,
    VD_BIT_L_UPPERARM      = 5,
    VD_BIT_R_HAND          = 6,
    VD_BIT_R_FOREARM       = 7,
    VD_BIT_R_UPPERARM      = 8,
    VD_BIT_L_FOOT          = 9,
    VD_BIT_L_CALF          = 10,
    VD_BIT_L_THIGH         = 11,
    VD_BIT_R_FOOT          = 12,
    VD_BIT_R_CALF          = 13,
    VD_BIT_R_THIGH         = 14,
    VD_BIT_L_ARM_SUB0      = 15,
    VD_BIT_L_ARM_SUB1      = 16,
    VD_BIT_R_ARM_SUB0      = 17,
    VD_BIT_R_ARM_SUB1      = 18,
    VD_BIT_L_LEG_SUB0      = 19,
    VD_BIT_L_LEG_SUB1      = 20,
    VD_BIT_R_LEG_SUB0      = 21,
    VD_BIT_R_LEG_SUB1      = 22,
    VD_BIT_TORSO_SPECIAL   = 23
} vd_part_bit_t;

typedef struct vd_bone_zone_t {
    uint32_t bit;
    uint32_t root_bone_tag;
    uint32_t parent_cut_bone_tag;
    uint32_t block_hash;
    float    mass_kg;
    float    ejection_speed;
    const char* zone_id;
    const char* root_bone_name;
} vd_bone_zone_t;

typedef struct vd_dismember_event_t {
    uint64_t timestamp_ms;
    uint64_t victim_ped_ptr;
    uint64_t attacker_ped_ptr;
    uint32_t victim_ped_ref;
    uint32_t part_bit;
    uint32_t root_bone_tag;
    uint32_t weapon_hash;
    vd_vec3_t world_pos;
    vd_vec3_t impact_dir;
    uint32_t force_flag;
    uint32_t reserved;
} vd_dismember_event_t;

typedef void (*vd_on_dismember_fn)(const vd_dismember_event_t* ev, void* user_data);

#ifdef VD_EXPORTS
#define VD_API __declspec(dllexport)
#else
#define VD_API __declspec(dllimport)
#endif

VD_API uint32_t __cdecl vd_get_api_version(void);
VD_API int      __cdecl vd_get_runtime_status(uint32_t* out_hooks_ok, uint32_t* out_active_limbs);
VD_API int      __cdecl vd_sever_ped_limb(
    void* ped_ptr,
    uint32_t part_bit,
    const vd_vec3_t* impact_pos,
    const vd_vec3_t* impact_dir,
    uint32_t weapon_hash,
    int force);

VD_API int      __cdecl vd_register_callback(vd_on_dismember_fn fn, void* user_data);
VD_API int      __cdecl vd_unregister_callback(vd_on_dismember_fn fn);

VD_API int      __cdecl vd_register_limb_carrier(
    uint64_t carrier_ped_ptr,
    uint32_t part_bit,
    uint32_t root_bone_tag);

VD_API int      __cdecl vd_register_limb_carrier_by_handle(
    const void* handle_16_bytes,
    uint32_t part_bit,
    uint32_t root_bone_tag);

VD_API int      __cdecl vd_unregister_limb_carrier(uint64_t carrier_ped_ptr);
VD_API int      __cdecl vd_pop_dismember_event(vd_dismember_event_t* out_event);
VD_API int      __cdecl vd_get_bone_zones(const vd_bone_zone_t** out_zones, uint32_t* out_count);
VD_API int      __cdecl vd_dump_live_anatomy(const char* output_json_path);

#ifdef __cplusplus
}
#endif
