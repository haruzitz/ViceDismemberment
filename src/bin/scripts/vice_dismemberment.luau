--!strict
-- ViceDismemberment Companion Script (VISE Script Thread)
-- Handles active limb lifetime/blood-pool tracking, cross-script events, and modder test hotkeys.

local VD = require("vice_dismember_sdk")

local last_f9 = false

local function get_player_ped(): string?
    local ok, ped = pcall(vise.native.call, "PLAYER::PLAYER_PED_ID", "->h")
    if ok and type(ped) == "string" and #ped == 16 and vise.native.handle_valid(ped) then
        return ped
    end
    return nil
end

local function find_nearest_npc(player_ped: string): string?
    local ok_p, px, py, pz = pcall(vise.native.call, "ENTITY::GET_ENTITY_COORDS", "h,b->v3", player_ped, false)
    if not ok_p or type(px) ~= "number" or type(py) ~= "number" or type(pz) ~= "number" then
        return nil
    end
    local ok_npc, npc = pcall(
        vise.native.call,
        "PED::GET_CLOSEST_PED",
        "v3,f32,b,b,b,b,i32->h",
        px,
        py,
        pz,
        8.0,
        true,
        true,
        false,
        false,
        -1
    )
    if ok_npc and type(npc) == "string" and #npc == 16 and vise.native.handle_valid(npc) and npc ~= player_ped then
        return npc
    end
    return nil
end

-- Cross-script request bus so other Luau mods can emit "vice_dismemberment:request_sever"
local req_token = vise.events.on("vice_dismemberment:request_sever", function(payload: any)
    if type(payload) ~= "table" or type(payload.ped) ~= "string" then
        return
    end
    local zone = payload.zone or payload.bit or "l_forearm"
    local dir = payload.dir
    local wpn = payload.weapon_hash
    VD.sever_limb(payload.ped, zone, dir, wpn)
end)

vise.on_tick(function(_dt: number)
    if not vise.native.available() then
        return
    end

    VD.tick_cleanup()

    -- Optional modder hotkey: F9 = sever left forearm on nearest NPC; Shift+F9 = dump live bone coordinates
    local f9_down = vise.input.is_key_down("F9")
    if f9_down and not last_f9 then
        local player = get_player_ped()
        if player ~= nil then
            local npc = find_nearest_npc(player)
            if npc ~= nil then
                local shift = vise.input.is_key_down("SHIFT")
                if shift then
                    VD.dump_ped_bones(npc)
                else
                    VD.sever_limb(npc, "l_forearm", { x = 0.4, y = 0.2, z = 1.25 }, 0x77710C3E)
                end
            else
                vise.log("[ViceDismemberment] No nearby NPC found within 8m for test hotkey.")
            end
        end
    end
    last_f9 = f9_down
end)

vise.on_unload(function(_reason)
    vise.events.off(req_token)
end)

vise.log("[ViceDismemberment] Luau SDK & companion loaded (F9=test sever, Shift+F9=bone dump).")
