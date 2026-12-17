# 04 — SDK para Criadores de Mods de Gore e Armas (`C-ABI` & `VISE Luau`)

O **ViceDismemberment** foi projetado como infraestrutura compartilhada para toda a comunidade de modding do GTA VI. Você não precisa reescrever hooks de `CDismembermentMgr` ou matemática de `crSkeleton`: basta plugar no nosso SDK.

---

## 1. Integração Rápida em VISE Luau (`5 minutos`)

Coloque seu script em `bin/scripts/` e importe `lib/vice_dismember_sdk`:

```lua
--!strict
local VD = require("vice_dismember_sdk")

-- 1. Registrar perfil customizado para a sua arma
VD.register_weapon_profile("WEAPON_CUSTOM_KATANA", {
    sever_chance = 1.0,
    impulse_scale = 1.3,
    blood_burst_scale = 1.5,
    force_bypass_clothing_block = true,
})

-- 2. Reagir sempre que qualquer NPC perder um membro no jogo
VD.on_limb_severed(function(ev)
    vise.log(string.format("[Katana] Bit %d (%s) decepado!", ev.bit, ev.zone_id))
end)

-- 3. Forçar desmembramento físico em um Ped atingido
-- Zonas: "head", "l_upperarm", "l_forearm", "l_hand", "r_upperarm", "r_forearm",
--        "r_hand", "l_thigh", "l_calf", "l_foot", "r_thigh", "r_calf", "r_foot"
-- VD.sever_limb(target_ped_handle, "l_forearm", { x = 1.2, y = -0.4, z = 0.6 }, vise.joaat("WEAPON_CUSTOM_KATANA"))
```

Veja o exemplo completo em [`src/bin/scripts/examples/example_katana_gore.luau`](../src/bin/scripts/examples/example_katana_gore.luau).

---

## 2. Integração Nativa C / C++ / Rust (`include/vice_dismember_api.h`)

Plugins `.asi` (como mods de motosserra, espadas, gore balístico ou explosivos) podem resolver os símbolos exportados por `ViceDismemberment.asi` em tempo de execução:

```c
#include "vice_dismember_api.h"
#include <windows.h>

typedef int (*vd_sever_fn)(void* ped_ptr, uint32_t part_bit,
    const vd_vec3_t* impact_pos, const vd_vec3_t* impact_dir,
    uint32_t weapon_hash, int force);

void MyWeaponHitPed(void* victim_ped, vd_vec3_t pos, vd_vec3_t dir) {
    HMODULE vd = GetModuleHandleA("ViceDismemberment.asi");
    if (!vd) return;
    auto sever = (vd_sever_fn)GetProcAddress(vd, "vd_sever_ped_limb");
    if (sever) {
        sever(victim_ped, VD_BIT_L_FOREARM, &pos, &dir, 0x77710C3E, 1);
    }
}
```

### Principais Funções Exportadas pela C-ABI (`v1.0.0`)
- `vd_get_api_version()` → retorna `0x00010000`
- `vd_get_runtime_status(&hooks_ok, &active_limbs)`
- `vd_sever_ped_limb(ped_ptr, part_bit, &impact_pos, &impact_dir, weapon_hash, force)`
- `vd_register_callback(fn, user_data)` / `vd_unregister_callback(fn)`
- `vd_register_limb_carrier(carrier_ped_ptr, part_bit, root_bone_tag)`
- `vd_unregister_limb_carrier(carrier_ped_ptr)`
- `vd_pop_dismember_event(&out_event)`
- `vd_get_bone_zones(&out_zones, &out_count)`
- `vd_dump_live_anatomy(output_json_path)`

---

## 3. Perfis via JSON (`data/weapon_profiles.json`) — Sem Compilar Código

Se você cria mods de configuração ou armas sem código nativo, basta adicionar um bloco em `plugins/ViceDismemberment/weapon_profiles.json`:

```json
{
  "id": "my_shotgun_mod",
  "weapon_name": "WEAPON_MY_SHOTGUN",
  "sever_chance": 0.95,
  "impulse_scale": 2.0,
  "blood_burst_scale": 1.75,
  "force_bypass_clothing_block": true,
  "allowed_bits": [0, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14]
}
```

---

## 4. Compatibilidade Garantida
- **Detours em Cadeia (`E9`)**: `ViceDismemberment.asi` verifica e encadeia saltos `E9` já existentes em `crSkeleton::Update`, `crSkeleton::PoseAndUpdateFused` e `script_tick`, coexistindo sem conflitos com `vi_body.dll` (VI Body Studio), `chainsaw.dll` e `vise_core.dll`.
- **Thread Safety**: Eventos capturados na thread de física/dano (`DismembermentExecute`) são enfileirados em ring buffer thread-safe e materializados apenas na **Script Thread** (`script_tick`), evitando crashes de alocação de entidades.
