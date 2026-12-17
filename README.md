# ViceDismemberment — Physical Dismemberment Mod & NPC Anatomy SDK for GTA VI (`1.0.2.1`)

**ViceDismemberment** é um projeto open-source de engenharia reversa, modificação nativa e SDK para **Grand Theft Auto VI (Xbox Series v1.0.2.1 via VISE / Six Apples / HaruLauncher)** que transforma o desmembramento padrão do jogo ("explodir e sumir") em **membros físicos decepados caindo no chão**, preservando **100% da aparência original do NPC vítima** (rosto, tom de pele, maquiagem, marcas de bronzeado/*tanlines*, cabelo, tatuagens e roupas).

> **Feito para criadores de mods de gore e armas:** inclui plugin nativo `ViceDismemberment.asi` (C-ABI pública), SDK em VISE Luau (`vice_dismember_sdk.luau`), banco completo de anatomia/ossos `1.0.2.1` (JSON), perfis de armas configuráveis e rig 3D + *stump caps* gerados no Blender 5.3.

---

## Como Funciona (Preservando 100% da Aparência Original do NPC)

Na análise direta de `game_scarlett_master.exe` (`1.0.2.1`, COFF `0x6AF783D4`) confirmamos que o jogo **não** possui props soltos pré-fabricados de braços, cabeças ou pernas; o `CDismembermentMgr` (`DismembermentExecute` @ `0x033A8E00`) apenas colapsa o hitbox do membro na vítima, dispara PTFX de sangue e aplica um coto.

Para que o membro no chão seja **idêntico ao NPC que acabou de perdê-lo** (sem substituir por bonecos genéricos), o **ViceDismemberment** combina duas técnicas nativas da RAGE 9:

```mermaid
flowchart LR
    Hit["DismembermentExecute (0x033A8E00)"] -->|"1. Captura bit, osso, pos, dir, arma"| Ring["Event Ring Buffer + C-ABI / Luau"]
    Ring -->|"2. Copia aparencia + roupa exata"| Clone["MISC::_COPY_APPEARANCE + _COPY_PED_OUTFIT + PED::_CREATE_PED_OUTFIT"]
    Clone -->|"3. Ativa ragdoll + impulso"| Rag["Ragdoll do NPC Original"]
    Rag -->|"4. Inverse crSkeleton Masking (0x04DA5740 / 0x04DA4DB0)"| Mask["Mantem apenas sub-arvore do membro; colapsa demais ossos para scale=(0,0,0)"]
    Mask --> Ground["Cabeca / Braco / Perna REAL cai no chao com sangue e fisica!"]
```

- **Por que o Inverse `crSkeleton` Masking funciona sem artefatos:** na RAGE 9 (`0x04DA4E20` / `0x04FB4F10`), cada slot de osso em `crSkeleton::m_Buffer` usa **TRS puro de 48 bytes** (`quat` `+0x00`, `pos` `+0x10`, `scale` `+0x20`). Zerando `scale` dos ossos fora da subárvore do membro decepado e preservando a subárvore filha via `parent_table`, apenas o membro escolhido é renderizado mantendo rosto, pele, maquiagem, bronzeado e manga da camisa originais.

---

## Previews 3D (Blender 5.3)

| Zonas Anatômicas & Planos de Corte (`vd_gtavi_skeleton_ref`) | Tampas Anatômicas de Seção Transversal (`vd_stump_cap_*`) |
| :---: | :---: |
| ![Skeleton Zones](docs/images/skeleton_dismemberment_zones.png) | ![Stump Caps](docs/images/stump_caps_preview.png) |

---

## Estrutura do Projeto

```text
ViceDismemberment/
├── include/vice_dismember_api.h           # Header C-ABI pública (v1.0.0) para plugins .asi (C/C++/Rust)
├── native/
│   ├── src/                               # Plugin nativo ViceDismemberment.asi (detours E9, crSkeleton mask, hooks)
│   └── tests/test_abi_and_mask.cpp        # Unit tests de layout CDismembermentRequest e Inverse Bone Masking
├── src/bin/
│   ├── plugins/
│   │   ├── ViceDismemberment.asi          # Binário x64 compilado (zero dependências externas)
│   │   └── ViceDismemberment.ini          # Configuração de modo, limite de membros, física e sangue
│   ├── scripts/
│   │   ├── vice_dismemberment.luau        # Script VISE (Script Thread: lifecycle e barramento de eventos)
│   │   ├── lib/vice_dismember_sdk.luau    # SDK Luau para criadores de mods de gore e armas
│   │   ├── lib/vice_dismember_profiles.luau
│   │   └── examples/example_katana_gore.luau
│   └── mods/stream/vice_dismemberment/    # Descritor .ztyp.xml e hashes mm3_64 para stump caps VFS
├── data/
│   ├── anatomy_gtavi_1021.json            # 24 bits de desmembramento, 64 ossos JOAAT-32 e RVAs 1.0.2.1 verificados
│   └── weapon_profiles.json               # Perfis customizáveis por arma (sem recompilar código)
├── blender/generate_anatomy_assets.py     # Pipeline headless Blender 5.3 -> .blend / .glb / .obj / PNG
├── assets/3d/{blend,glb,obj}/             # Rig de referência e stump caps anatômicos
├── docs/                                  # Estudo completo RE, anatomia, pipeline Blender e guia do SDK
├── tools/                                 # verify_rvas.py, validate.ps1, package.ps1
├── mod.json                               # Manifesto Six Apples / HaruLauncher
└── build.ps1                              # Pipeline completa de build, testes e empacotamento
```

---

## Instalação (Six Apples / HaruLauncher / VISE)

1. Baixe ou gere `dist/ViceDismemberment-v1.0.0-SixApples.zip` executando `.\build.ps1`.
2. No **HaruLauncher / Six Apples**, vá em **Meus mods** → importe o `.zip` (ou copie `src/bin/` para `bin/` da build com VISE).
3. Inicie o jogo normalmente. Em combate real (escopeta, sniper, explosões, etc.) os membros já decepam e caem automaticamente no chão. Atalhos opcionais de teste in-game (configuráveis em `ViceDismemberment.ini`):
   - `Insert`: decepa o membro selecionado no NPC humano em que você estiver mirando (ou no mais próximo em até 12 m).
   - `Delete`: alterna qual membro será testado no próximo `Insert` (`l_forearm`, `r_forearm`, `head_decap`, `l_calf`, `r_calf`, etc.).
   - `End`: gera `plugins/ViceDismemberment_anatomy_live.json` com o dump ao vivo da tabela de desmembramento.

---

## Guia Rápido para Criadores de Mods (Gore & Armas)

### Em VISE Luau (`scripts/meu_mod_arma.luau`)
```lua
--!strict
local VD = require("vice_dismember_sdk")

VD.register_weapon_profile("WEAPON_CUSTOM_KATANA", {
    id = "katana",
    sever_chance = 1.0,
    impulse_scale = 1.25,
    blood_burst_scale = 1.5,
    force_bypass_clothing_block = true,
})

VD.on_limb_severed(function(ev)
    vise.log(string.format("[MeuMod] NPC perdeu '%s' (bit %d)", ev.zone_id, ev.bit))
end)
```

### Em C / C++ Nativo (`.asi`)
```c
#include "vice_dismember_api.h"
// Resolva via GetModuleHandleA("ViceDismemberment.asi") + GetProcAddress:
// - vd_sever_ped_limb(ped_ptr, VD_BIT_HEAD_DECAP, &pos, &dir, weapon_hash, 1)
// - vd_register_callback(on_sever, user_data)
// - vd_dump_live_anatomy("plugins/ViceDismemberment/live_anatomy_dump.json")
```

Consulte a documentação técnica completa:
- [01 — Engenharia Reversa da RAGE 9 (`CDismembermentMgr` e `crSkeleton`)](docs/01-dismemberment-engine-re.md)
- [02 — Estudo da Anatomia dos NPCs, Ossos e 24 Bits](docs/02-npc-anatomy-bones-and-bits.md)
- [03 — Pipeline 3D no Blender (`vd_gtavi_skeleton_ref` & Stump Caps)](docs/03-blender-3d-limb-pipeline.md)
- [04 — SDK Completo para Modders (`C-ABI`, `Luau` e JSON)](docs/04-modder-sdk-and-weapon-integration.md)

---

## Build & Verificação Local

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Strict
# Opcional: regenerar modelos e renders no Blender 5.3+
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Strict -RunBlender
```

## Licença
MIT — veja [LICENSE](LICENSE). Nenhum arquivo protegido por copyright do jogo é redistribuído neste repositório.
