--!strict
-- ViceDismemberment Companion Script (VISE Script Thread)
-- Handles active limb lifetime/blood-pool tracking and cross-script events.
-- Hotkeys (Insert / Delete / End) and automatic limb detachment run in ViceDismemberment.asi.

local VD = require("vice_dismember_sdk")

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
end)

vise.on_unload(function(_reason)
    vise.events.off(req_token)
end)

vise.log("[ViceDismemberment] Luau SDK & companion loaded (hotkeys in ASI: INSERT=sever, DELETE=cycle zone, END=anatomy dump).")
