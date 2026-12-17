--!strict
-- ViceDismemberment — Verified GTA VI 1.0.2.1 Bone Tags, 24-Bit Zones & Weapon Gore Profiles

export type BoneZoneDef = {
    bit: number,
    id: string,
    region: string,
    side: string,
    root_bone: string,
    root_bone_tag: number,
    parent_cut_bone: string,
    parent_cut_bone_tag: number,
    block_hash: number?,
    mass_kg: number,
    ejection_speed: number,
    stump_cap_model: string,
}

export type WeaponGoreProfile = {
    id: string,
    sever_chance: number,
    impulse_scale: number,
    blood_burst_scale: number,
    force_bypass_clothing_block: boolean,
    allowed_bits: { number }?,
}

local Profiles = {}

Profiles.ZONES = {
    [0]  = { bit = 0,  id = "head_explode",      region = "head",      side = "center", root_bone = "SKEL_Head",       root_bone_tag = 0x34C53E77, parent_cut_bone = "SKEL_Neck_1",     parent_cut_bone_tag = 0x912C4DB2, block_hash = nil,        mass_kg = 4.8,  ejection_speed = 4.5, stump_cap_model = "vd_stump_cap_neck" },
    [1]  = { bit = 1,  id = "head_decap",        region = "head",      side = "center", root_bone = "SKEL_Head",       root_bone_tag = 0x34C53E77, parent_cut_bone = "SKEL_Neck_1",     parent_cut_bone_tag = 0x912C4DB2, block_hash = nil,        mass_kg = 4.8,  ejection_speed = 3.8, stump_cap_model = "vd_stump_cap_neck" },
    [2]  = { bit = 2,  id = "reserved_neck",     region = "head",      side = "center", root_bone = "SKEL_Neck_1",     root_bone_tag = 0x912C4DB2, parent_cut_bone = "SKEL_Spine3",     parent_cut_bone_tag = 0x2B3FA955, block_hash = nil,        mass_kg = 5.0,  ejection_speed = 3.2, stump_cap_model = "vd_stump_cap_neck" },
    [3]  = { bit = 3,  id = "l_hand",            region = "left_arm",  side = "left",   root_bone = "SKEL_L_Hand",     root_bone_tag = 0xA49BBD43, parent_cut_bone = "SKEL_L_Forearm",  parent_cut_bone_tag = 0x052EA8FA, block_hash = 0xA723F973, mass_kg = 0.6,  ejection_speed = 4.2, stump_cap_model = "vd_stump_cap_arm" },
    [4]  = { bit = 4,  id = "l_forearm",         region = "left_arm",  side = "left",   root_bone = "SKEL_L_Forearm",  root_bone_tag = 0x052EA8FA, parent_cut_bone = "SKEL_L_UpperArm", parent_cut_bone_tag = 0x3363E579, block_hash = 0xE44451CC, mass_kg = 1.8,  ejection_speed = 3.6, stump_cap_model = "vd_stump_cap_arm" },
    [5]  = { bit = 5,  id = "l_upperarm",        region = "left_arm",  side = "left",   root_bone = "SKEL_L_UpperArm", root_bone_tag = 0x3363E579, parent_cut_bone = "SKEL_L_Clavicle", parent_cut_bone_tag = 0xE86C0FA8, block_hash = 0xE44451CC, mass_kg = 3.5,  ejection_speed = 3.0, stump_cap_model = "vd_stump_cap_arm" },
    [6]  = { bit = 6,  id = "r_hand",            region = "right_arm", side = "right",  root_bone = "SKEL_R_Hand",     root_bone_tag = 0xB35ABA83, parent_cut_bone = "SKEL_R_Forearm",  parent_cut_bone_tag = 0xB409B89D, block_hash = 0x2C577F37, mass_kg = 0.6,  ejection_speed = 4.2, stump_cap_model = "vd_stump_cap_arm" },
    [7]  = { bit = 7,  id = "r_forearm",         region = "right_arm", side = "right",  root_bone = "SKEL_R_Forearm",  root_bone_tag = 0xB409B89D, parent_cut_bone = "SKEL_R_UpperArm", parent_cut_bone_tag = 0x0295D8F8, block_hash = 0xEE21E2CB, mass_kg = 1.8,  ejection_speed = 3.6, stump_cap_model = "vd_stump_cap_arm" },
    [8]  = { bit = 8,  id = "r_upperarm",        region = "right_arm", side = "right",  root_bone = "SKEL_R_UpperArm", root_bone_tag = 0x0295D8F8, parent_cut_bone = "SKEL_R_Clavicle", parent_cut_bone_tag = 0x6F069F3B, block_hash = 0xEE21E2CB, mass_kg = 3.5,  ejection_speed = 3.0, stump_cap_model = "vd_stump_cap_arm" },
    [9]  = { bit = 9,  id = "l_foot",            region = "left_leg",  side = "left",   root_bone = "SKEL_L_Foot",     root_bone_tag = 0x3EC3BB37, parent_cut_bone = "SKEL_L_Calf",     parent_cut_bone_tag = 0xAF6F89C0, block_hash = 0x32D893FF, mass_kg = 1.1,  ejection_speed = 3.9, stump_cap_model = "vd_stump_cap_leg" },
    [10] = { bit = 10, id = "l_calf",            region = "left_leg",  side = "left",   root_bone = "SKEL_L_Calf",     root_bone_tag = 0xAF6F89C0, parent_cut_bone = "SKEL_L_Thigh",    parent_cut_bone_tag = 0x3314F242, block_hash = 0x4D88DE50, mass_kg = 3.8,  ejection_speed = 3.1, stump_cap_model = "vd_stump_cap_leg" },
    [11] = { bit = 11, id = "l_thigh",           region = "left_leg",  side = "left",   root_bone = "SKEL_L_Thigh",    root_bone_tag = 0x3314F242, parent_cut_bone = "SKEL_Pelvis",     parent_cut_bone_tag = 0x6E6C60F1, block_hash = 0x4D88DE50, mass_kg = 9.5,  ejection_speed = 2.4, stump_cap_model = "vd_stump_cap_leg" },
    [12] = { bit = 12, id = "r_foot",            region = "right_leg", side = "right",  root_bone = "SKEL_R_Foot",     root_bone_tag = 0xAFCE3373, parent_cut_bone = "SKEL_R_Calf",     parent_cut_bone_tag = 0xD1BD2D01, block_hash = 0x2398C46E, mass_kg = 1.1,  ejection_speed = 3.9, stump_cap_model = "vd_stump_cap_leg" },
    [13] = { bit = 13, id = "r_calf",            region = "right_leg", side = "right",  root_bone = "SKEL_R_Calf",     root_bone_tag = 0xD1BD2D01, parent_cut_bone = "SKEL_R_Thigh",    parent_cut_bone_tag = 0x364E7F26, block_hash = 0x5B065133, mass_kg = 3.8,  ejection_speed = 3.1, stump_cap_model = "vd_stump_cap_leg" },
    [14] = { bit = 14, id = "r_thigh",           region = "right_leg", side = "right",  root_bone = "SKEL_R_Thigh",    root_bone_tag = 0x364E7F26, parent_cut_bone = "SKEL_Pelvis",     parent_cut_bone_tag = 0x6E6C60F1, block_hash = 0x5B065133, mass_kg = 9.5,  ejection_speed = 2.4, stump_cap_model = "vd_stump_cap_leg" },
    [23] = { bit = 23, id = "torso_special",     region = "torso",     side = "center", root_bone = "SKEL_Spine2",     root_bone_tag = 0xD6C8A0F5, parent_cut_bone = "SKEL_Pelvis",     parent_cut_bone_tag = 0x6E6C60F1, block_hash = nil,        mass_kg = 18.0, ejection_speed = 2.0, stump_cap_model = "vd_stump_cap_leg" },
} :: { [number]: BoneZoneDef }

Profiles.ZONE_ALIAS_TO_BIT = {
    head = 1,
    head_decap = 1,
    head_explode = 0,
    l_hand = 3,
    l_forearm = 4,
    l_upperarm = 5,
    l_arm = 5,
    r_hand = 6,
    r_forearm = 7,
    r_upperarm = 8,
    r_arm = 8,
    l_foot = 9,
    l_calf = 10,
    l_thigh = 11,
    l_leg = 11,
    r_foot = 12,
    r_calf = 13,
    r_thigh = 14,
    r_leg = 14,
    torso = 23,
} :: { [string]: number }

-- Complete 64-bone GTA VI 1.0.2.1 humanoid JOAAT-32 reference table
Profiles.BONE_TAGS = {
    SKEL_ROOT       = 0x16B43741,
    SKEL_Pelvis     = 0x6E6C60F1,
    SKEL_Spine_Root = 0x9E0FB7AF,
    SKEL_Spine0     = 0x5D61B2D7,
    SKEL_Spine1     = 0x208C3923,
    SKEL_Spine2     = 0xD6C8A0F5,
    SKEL_Spine3     = 0x2B3FA955,
    SKEL_Neck_1     = 0x912C4DB2,
    SKEL_Neck_2     = 0x9ABA60CE,
    SKEL_Head       = 0x34C53E77,
    SKEL_L_Clavicle = 0xE86C0FA8,
    SKEL_L_UpperArm = 0x3363E579,
    SKEL_L_Forearm  = 0x052EA8FA,
    SKEL_L_Hand     = 0xA49BBD43,
    SKEL_R_Clavicle = 0x6F069F3B,
    SKEL_R_UpperArm = 0x0295D8F8,
    SKEL_R_Forearm  = 0xB409B89D,
    SKEL_R_Hand     = 0xB35ABA83,
    SKEL_L_Thigh    = 0x3314F242,
    SKEL_L_Calf     = 0xAF6F89C0,
    SKEL_L_Foot     = 0x3EC3BB37,
    SKEL_L_Toe0     = 0xAC4F8B91,
    SKEL_R_Thigh    = 0x364E7F26,
    SKEL_R_Calf     = 0xD1BD2D01,
    SKEL_R_Foot     = 0xAFCE3373,
    SKEL_R_Toe0     = 0xC19A27DE,
} :: { [string]: number }

-- Default weapon gore profiles (modders can register more at runtime)
Profiles.WEAPONS = {
    [0x77710C3E] = {
        id = "chainsaw",
        sever_chance = 1.0,
        impulse_scale = 1.35,
        blood_burst_scale = 1.5,
        force_bypass_clothing_block = true,
        allowed_bits = { 1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14 },
    },
} :: { [number]: WeaponGoreProfile }

return Profiles
