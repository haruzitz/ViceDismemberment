--!strict
-- ViceDismemberment SDK (VISE Luau)
-- Provides Original-NPC Appearance Cloning, Inverse Bone Scaling, Blood VFX/Pools,
-- Custom Weapon Gore Profiles, and Cross-Script Event Bus for Modders.

local Profiles = require("vice_dismember_profiles")

export type Vec3 = {
    x: number,
    y: number,
    z: number,
}

export type SeverEvent = {
    victim_ped: string,
    carrier_ped: string?,
    bit: number,
    zone_id: string,
    root_bone_tag: number,
    pos: Vec3,
    dir: Vec3,
    weapon_hash: number,
    timestamp_ms: number,
}

export type DetachedLimbRecord = {
    carrier_ped: string,
    victim_ped: string,
    bit: number,
    zone_id: string,
    spawned_ms: number,
    blood_pool_dropped: boolean,
}

local SDK = {}

local MAX_ACTIVE_LIMBS = 16
local LIMB_LIFETIME_MS = 90000

local active_limbs: { DetachedLimbRecord } = {}
local custom_profiles: { [number]: Profiles.WeaponGoreProfile } = {}
local local_listeners: { [number]: (ev: SeverEvent) -> () } = {}
local next_listener_id = 1

local function valid_handle(h: any): boolean
    return type(h) == "string" and #h == 16 and vise.native.handle_valid(h)
end

local function is_finite(n: any): boolean
    return type(n) == "number" and n == n and n > -math.huge and n < math.huge
end

local function resolve_zone(zone_or_bit: number | string): Profiles.BoneZoneDef?
    if type(zone_or_bit) == "number" then
        return Profiles.ZONES[math.floor(zone_or_bit)]
    end
    local bit = Profiles.ZONE_ALIAS_TO_BIT[string.lower(zone_or_bit)]
    if bit ~= nil then
        return Profiles.ZONES[bit]
    end
    return nil
end

local function normalize_weapon_hash(weapon: number | string): number
    if type(weapon) == "number" then
        return math.floor(weapon)
    end
    return vise.joaat(weapon)
end

function SDK.register_weapon_profile(weapon: number | string, profile: Profiles.WeaponGoreProfile)
    local h = normalize_weapon_hash(weapon)
    custom_profiles[h] = profile
end

function SDK.get_weapon_profile(weapon_hash: number): Profiles.WeaponGoreProfile?
    return custom_profiles[weapon_hash] or Profiles.WEAPONS[weapon_hash]
end

function SDK.on_limb_severed(cb: (ev: SeverEvent) -> ()): number
    local id = next_listener_id
    next_listener_id += 1
    local_listeners[id] = cb
    return id
end

function SDK.off_limb_severed(id: number)
    local_listeners[id] = nil
end

function SDK.spawn_ground_blood_pool(pos: Vec3)
    if not vise.native.available() then
        return
    end
    pcall(vise.native.call, "GRAPHICS::_ADD_BLOOD_POOL_AT_COORDS", "v3->", pos.x, pos.y, pos.z)
end

function SDK.attach_arterial_blood(entity: string, bone_idx: number)
    if not vise.native.available() or not valid_handle(entity) then
        return
    end
    pcall(vise.native.call, "PED::_SET_BLEEDING_WOUND_EFFECT_ON_PED", "h,i32,b->", entity, bone_idx, true)
    pcall(vise.native.call, "GRAPHICS::USE_PARTICLE_FX_ASSET", "str->", "core")
    pcall(
        vise.native.call,
        "GRAPHICS::_START_PTFX_LOOPED_ON_ENTITY_BONE",
        "i32,h,i32,v3,v3,f32,b,b,b,b,i32->i32",
        0,
        entity,
        bone_idx,
        0.0,
        0.0,
        0.0,
        0.0,
        0.0,
        0.0,
        0.9,
        false,
        false,
        false,
        false,
        0
    )
end

local function find_spawned_ped_near(x: number, y: number, z: number, exclude: { [string]: boolean }): string?
    local ok, ped = pcall(
        vise.native.call,
        "PED::GET_CLOSEST_PED",
        "v3,f32,b,b,b,b,i32->h",
        x,
        y,
        z,
        2.5,
        true,
        true,
        false,
        false,
        -1
    )
    if ok and valid_handle(ped) and not exclude[ped :: string] then
        return ped :: string
    end
    return nil
end

local function cleanup_oldest_if_full()
    while #active_limbs >= MAX_ACTIVE_LIMBS do
        local old = table.remove(active_limbs, 1)
        if old ~= nil and valid_handle(old.carrier_ped) then
            pcall(vise.native.call, "ENTITY::DELETE_ENTITY", "h->", old.carrier_ped)
        end
    end
end

-- Spawns a detached physical limb cloned directly from `victim_ped` so it preserves
-- exact face, skin tone, makeup, tanlines, hair, tattoos, and clothing.
function SDK.clone_original_npc_limb(
    victim_ped: string,
    zone_or_bit: number | string,
    world_pos: Vec3?,
    impulse_dir: Vec3?
): string?
    if not vise.native.available() or not valid_handle(victim_ped) then
        return nil
    end

    local zone = resolve_zone(zone_or_bit)
    if zone == nil then
        return nil
    end

    local pos = world_pos
    if pos == nil then
        local ok_bidx, bidx = pcall(vise.native.call, "PED::GET_PED_BONE_INDEX", "h,i32->i32", victim_ped, zone.root_bone_tag)
        if ok_bidx and type(bidx) == "number" and bidx >= 0 then
            local ok_bp, bx, by, bz = pcall(vise.native.call, "ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE", "h,i32->v3", victim_ped, bidx)
            if ok_bp and is_finite(bx) and is_finite(by) and is_finite(bz) then
                pos = { x = bx, y = by, z = bz }
            end
        end
        if pos == nil then
            local ok_ep, ex, ey, ez = pcall(vise.native.call, "ENTITY::GET_ENTITY_COORDS", "h,b->v3", victim_ped, false)
            if ok_ep and is_finite(ex) and is_finite(ey) and is_finite(ez) then
                pos = { x = ex, y = ey, z = ez + 0.8 }
            end
        end
    end
    if pos == nil then
        return nil
    end

    local ok_m, model_hash = pcall(vise.native.call, "ENTITY::GET_ENTITY_MODEL", "h->u64", victim_ped)
    if not ok_m or model_hash == nil then
        return nil
    end

    local ok_h, heading_rad = pcall(vise.native.call, "ENTITY::GET_ENTITY_HEADING", "h->f32", victim_ped)
    local h_rad = if ok_h and is_finite(heading_rad) then heading_rad :: number else 0.0

    -- Snapshot victim appearance (face, skin tone, makeup, tanlines) + outfit into temporary collection
    local coll_id = 0
    local ok_req, cid = pcall(vise.native.call, "MISC::_REQUEST_OUTFIT_COLLECTION", "->u32")
    if ok_req and type(cid) == "number" and cid ~= 0 then
        coll_id = cid
        pcall(vise.native.call, "MISC::_COPY_APPEARANCE_OF_PED_TO_OUTFIT_COLLECTION", "h,i32->b", victim_ped, coll_id)
        pcall(vise.native.call, "MISC::_COPY_PED_OUTFIT_TO_COLLECTION", "h,i32->b", victim_ped, coll_id)
    end

    cleanup_oldest_if_full()

    local exclude: { [string]: boolean } = { [victim_ped] = true }
    for _, rec in ipairs(active_limbs) do
        exclude[rec.carrier_ped] = true
    end

    local carrier: string? = nil
    local ok_cp, accepted = pcall(
        vise.native.call,
        "VISE::_CREATE_PED",
        "u64,v3,f32->i32",
        model_hash,
        pos.x,
        pos.y,
        pos.z,
        h_rad
    )
    if ok_cp and accepted == 1 and type(WAIT) == "function" then
        for _ = 1, 10 do
            pcall(WAIT, 16)
            carrier = find_spawned_ped_near(pos.x, pos.y, pos.z, exclude)
            if carrier ~= nil then
                break
            end
        end
    end

    if carrier ~= nil and valid_handle(carrier) then
        local cped = carrier :: string
        if coll_id ~= 0 then
            pcall(vise.native.call, "PED::_SET_PRESET_OUTFIT_FOR_PED", "h,i32->", cped, coll_id)
        end

        -- Enable physics ragdoll and shrink non-limb bones via native ragdoll bone scale
        pcall(vise.native.call, "PED::SET_PED_CAN_RAGDOLL", "h,b->", cped, true)
        pcall(vise.native.call, "PED::_REQUEST_RAGDOLL_FOR_PED", "h,u64->b", cped, 0)
        pcall(vise.native.call, "ENTITY::SET_ENTITY_COLLISION", "h,b,b->", cped, true, true)
        pcall(
            vise.native.call,
            "ENTITY::SET_ENTITY_HEALTH",
            "h,i32,u64,u64,b,b->",
            cped,
            0,
            "0x0000000000000000",
            "0x0000000000000000",
            false,
            false
        )

        -- Shrink root/pelvis scale in ragdoll physics while keeping severed subtree at 1.0
        for bname, btag in pairs(Profiles.BONE_TAGS) do
            if btag ~= zone.root_bone_tag then
                pcall(vise.native.call, "PED::_SET_PED_RAGDOLL_BONE_SCALE", "h,i32,v3->", cped, btag, 0.01, 0.01, 0.01)
            else
                pcall(vise.native.call, "PED::_SET_PED_RAGDOLL_BONE_SCALE", "h,i32,v3->", cped, btag, 1.0, 1.0, 1.0)
            end
        end

        local dir = impulse_dir or { x = 0.35, y = 0.25, z = 1.15 }
        local spd = zone.ejection_speed
        pcall(
            vise.native.call,
            "ENTITY::APPLY_FORCE_TO_ENTITY",
            "h,i32,v3,v3,i32,b,b,b,b,b->",
            cped,
            1,
            dir.x * spd,
            dir.y * spd,
            dir.z * spd,
            0.0,
            0.0,
            0.0,
            0,
            false,
            true,
            true,
            false,
            true
        )

        local ok_cbidx, cbidx = pcall(vise.native.call, "PED::GET_PED_BONE_INDEX", "h,i32->i32", cped, zone.root_bone_tag)
        if ok_cbidx and type(cbidx) == "number" and cbidx >= 0 then
            SDK.attach_arterial_blood(cped, cbidx)
        end

        table.insert(active_limbs, {
            carrier_ped = cped,
            victim_ped = victim_ped,
            bit = zone.bit,
            zone_id = zone.id,
            spawned_ms = vise.perf.now_ms(),
            blood_pool_dropped = false,
        })
    end

    if coll_id ~= 0 then
        pcall(vise.native.call, "MISC::_RELEASE_OUTFIT_COLLECTION", "i32->", coll_id)
    end

    return carrier
end

function SDK.sever_limb(
    victim_ped: string,
    zone_or_bit: number | string,
    impulse_dir: Vec3?,
    weapon_hash: number?
): boolean
    if not vise.native.available() or not valid_handle(victim_ped) then
        return false
    end
    local zone = resolve_zone(zone_or_bit)
    if zone == nil then
        return false
    end

    local w_hash = weapon_hash or 0x77710C3E
    local profile = SDK.get_weapon_profile(w_hash)
    if profile ~= nil and profile.sever_chance < 1.0 then
        if math.random() > profile.sever_chance then
            return false
        end
    end

    local ok_bidx, bidx = pcall(vise.native.call, "PED::GET_PED_BONE_INDEX", "h,i32->i32", victim_ped, zone.root_bone_tag)
    local bone_pos: Vec3 = { x = 0.0, y = 0.0, z = 0.0 }
    if ok_bidx and type(bidx) == "number" and bidx >= 0 then
        local ok_bp, bx, by, bz = pcall(vise.native.call, "ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE", "h,i32->v3", victim_ped, bidx)
        if ok_bp and is_finite(bx) and is_finite(by) and is_finite(bz) then
            bone_pos = { x = bx, y = by, z = bz }
        end
    end

    if zone.bit == 0 or zone.bit == 1 then
        pcall(vise.native.call, "PED::EXPLODE_PED_HEAD", "h,u32->", victim_ped, w_hash)
    else
        pcall(vise.native.call, "PED::APPLY_DAMAGE_TO_PED", "h,i32,b,i32->", victim_ped, 250, true, 0)
        if ok_bidx and type(bidx) == "number" and bidx >= 0 then
            SDK.attach_arterial_blood(victim_ped, bidx)
        end
    end

    local dir = impulse_dir or { x = 0.3, y = 0.2, z = 1.2 }
    if profile ~= nil then
        dir = {
            x = dir.x * profile.impulse_scale,
            y = dir.y * profile.impulse_scale,
            z = dir.z * profile.impulse_scale,
        }
    end

    local carrier = SDK.clone_original_npc_limb(victim_ped, zone.bit, bone_pos, dir)
    SDK.spawn_ground_blood_pool(bone_pos)

    local ev: SeverEvent = {
        victim_ped = victim_ped,
        carrier_ped = carrier,
        bit = zone.bit,
        zone_id = zone.id,
        root_bone_tag = zone.root_bone_tag,
        pos = bone_pos,
        dir = dir,
        weapon_hash = w_hash,
        timestamp_ms = vise.perf.now_ms(),
    }

    for _, cb in pairs(local_listeners) do
        pcall(cb, ev)
    end
    pcall(vise.events.emit, "vice_dismemberment:severed", {
        bit = ev.bit,
        zone_id = ev.zone_id,
        root_bone_tag = ev.root_bone_tag,
        x = ev.pos.x,
        y = ev.pos.y,
        z = ev.pos.z,
        weapon_hash = ev.weapon_hash,
    })

    return true
end

function SDK.dump_ped_bones(ped: string)
    if not vise.native.available() or not valid_handle(ped) then
        return
    end
    vise.log("=== ViceDismemberment Live Ped Bone Dump ===")
    for bname, btag in pairs(Profiles.BONE_TAGS) do
        local ok_idx, bidx = pcall(vise.native.call, "PED::GET_PED_BONE_INDEX", "h,i32->i32", ped, btag)
        if ok_idx and type(bidx) == "number" and bidx >= 0 then
            local ok_p, bx, by, bz = pcall(vise.native.call, "ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE", "h,i32->v3", ped, bidx)
            if ok_p and is_finite(bx) and is_finite(by) and is_finite(bz) then
                vise.log(string.format("  %-16s tag=0x%08X idx=%3d pos=(%.3f, %.3f, %.3f)", bname, btag, bidx, bx, by, bz))
            end
        end
    end
end

function SDK.tick_cleanup()
    local now = vise.perf.now_ms()
    for i = #active_limbs, 1, -1 do
        local rec = active_limbs[i]
        local alive = valid_handle(rec.carrier_ped)
        local expired = (now - rec.spawned_ms) > LIMB_LIFETIME_MS
        if not alive or expired then
            if alive then
                pcall(vise.native.call, "ENTITY::DELETE_ENTITY", "h->", rec.carrier_ped)
            end
            table.remove(active_limbs, i)
        elseif not rec.blood_pool_dropped and (now - rec.spawned_ms) > 450 then
            local ok_p, lx, ly, lz = pcall(vise.native.call, "ENTITY::GET_ENTITY_COORDS", "h,b->v3", rec.carrier_ped, false)
            if ok_p and is_finite(lx) and is_finite(ly) and is_finite(lz) then
                SDK.spawn_ground_blood_pool({ x = lx, y = ly, z = lz })
                rec.blood_pool_dropped = true
            end
        end
    end
end

return SDK
