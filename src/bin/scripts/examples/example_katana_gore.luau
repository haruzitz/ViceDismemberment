--!strict
-- Example modder script: Custom Katana / Blade Gore integration in ~35 lines

local VD = require("vice_dismember_sdk")

-- 1. Register a custom gore profile for Machete / Katana
VD.register_weapon_profile("WEAPON_MACHETE", {
    id = "custom_katana",
    sever_chance = 1.0,
    impulse_scale = 1.15,
    blood_burst_scale = 1.4,
    force_bypass_clothing_block = true,
    allowed_bits = { 1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14 },
})

-- 2. Subscribe to physical dismemberment events from any weapon or mod
local token = VD.on_limb_severed(function(ev)
    vise.log(string.format(
        "[KatanaExample] Limb '%s' (bit=%d) severed at (%.2f, %.2f, %.2f)",
        ev.zone_id, ev.bit, ev.pos.x, ev.pos.y, ev.pos.z
    ))
end)

-- 3. Clean up listener when script reloads/unloads
vise.on_unload(function(_reason)
    VD.off_limb_severed(token)
end)
