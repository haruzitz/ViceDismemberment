# 02 — Estudo da Anatomia dos NPCs, Ossos (`SKEL_*`) e Bits de Desmembramento

Este guia serve como referência definitiva para criadores de mods de gore, armas brancas, armas de fogo de alto calibre e ferramentas de física em **GTA VI (`1.0.2.1`)**.

---

## 1. Mudança Crítica na RAGE 9: Tags de Osso são JOAAT 32-bit

Diferente do GTA V (que usava enums numéricos fixos de 16 bits como `31086` para `SKEL_Head`), na **RAGE 9 (`GTA VI 1.0.2.1`)** todas as tags passadas a `GetBoneIdxFromTag` (`0x000746E0`) e `GetEntityBonePos` (`0x00AAA700`) são **hashes JOAAT 32-bit em minúsculas** dos nomes dos ossos:

| Osso (`SKEL_*`) | Hash JOAAT (`1.0.2.1`) | Pai Anatômico | Região |
| :--- | :--- | :--- | :--- |
| `SKEL_ROOT` | `0x16B43741` | `—` | Raiz |
| `SKEL_Pelvis` | `0x6E6C60F1` | `SKEL_ROOT` | Pelve |
| `SKEL_Spine_Root` | `0x9E0FB7AF` | `SKEL_Pelvis` | Coluna |
| `SKEL_Spine0`..`SKEL_Spine3` | `0x2B3FA955` (`Spine3`) | Cadeia `Spine0→3` | Tronco |
| `SKEL_Neck_1` / `SKEL_Neck_2` | `0x912C4DB2` / `0x9ABA60CE` | `SKEL_Spine3` | Pescoço |
| `SKEL_Head` | `0x34C53E77` | `SKEL_Neck_2` | Cabeça |
| `SKEL_L_Clavicle` / `SKEL_L_UpperArm` | `0x3363E579` (`UpperArm`) | `SKEL_Spine3` | Braço Esq. |
| `SKEL_L_Forearm` / `SKEL_L_Hand` | `0x052EA8FA` / `0xA49BBD43` | `SKEL_L_UpperArm` | Antebraço/Mão Esq. |
| `SKEL_R_Clavicle` / `SKEL_R_UpperArm` | `0x0295D8F8` (`UpperArm`) | `SKEL_Spine3` | Braço Dir. |
| `SKEL_R_Forearm` / `SKEL_R_Hand` | `0xB409B89D` / `0xB35ABA83` | `SKEL_R_UpperArm` | Antebraço/Mão Dir. |
| `SKEL_L_Thigh` / `SKEL_L_Calf` / `SKEL_L_Foot` | `0x3314F242` / `0xAF6F89C0` / `0x3EC3BB37` | `SKEL_Pelvis` | Perna Esq. |
| `SKEL_R_Thigh` / `SKEL_R_Calf` / `SKEL_R_Foot` | `0x364E7F26` / `0xD1BD2D01` / `0xAFCE3373` | `SKEL_Pelvis` | Perna Dir. |

A lista completa dos **64 ossos mapeados** (incluindo os 30 ossos dos dedos `SKEL_L/R_Finger00..42`, ossos de morfologia `BM_*` e anatomia masculina `MH_*`) está em [`data/anatomy_gtavi_1021.json`](../data/anatomy_gtavi_1021.json).

---

## 2. Hierarquia Anatômica e Planos de Corte

```mermaid
flowchart TD
    Root["SKEL_ROOT"] --> Pelvis["SKEL_Pelvis"]
    Pelvis --> SpineRoot["SKEL_Spine_Root -> Spine0..3"]
    SpineRoot --> Neck["SKEL_Neck_1 -> SKEL_Neck_2"]
    Neck -->|"Bit 0 / Bit 1"| Head["SKEL_Head"]

    SpineRoot --> LClav["SKEL_L_Clavicle"]
    LClav -->|"Bit 5"| LUA["SKEL_L_UpperArm"]
    LUA -->|"Bit 4"| LFA["SKEL_L_Forearm"]
    LFA -->|"Bit 3"| LHand["SKEL_L_Hand + Finger00..42"]

    SpineRoot --> RClav["SKEL_R_Clavicle"]
    RClav -->|"Bit 8"| RUA["SKEL_R_UpperArm"]
    RUA -->|"Bit 7"| RFA["SKEL_R_Forearm"]
    RFA -->|"Bit 6"| RHand["SKEL_R_Hand + Finger00..42"]

    Pelvis -->|"Bit 11"| LThigh["SKEL_L_Thigh"]
    LThigh -->|"Bit 10"| LCalf["SKEL_L_Calf"]
    LCalf -->|"Bit 9"| LFoot["SKEL_L_Foot + L_Toe0"]

    Pelvis -->|"Bit 14"| RThigh["SKEL_R_Thigh"]
    RThigh -->|"Bit 13"| RCalf["SKEL_R_Calf"]
    RCalf -->|"Bit 12"| RFoot["SKEL_R_Foot + R_Toe0"]
```

---

## 3. Matriz Completa dos 24 Bits de Desmembramento (`0x063FA6C0`)

Extraída da tabela de 24 entradas em `RVA 0x063FA6C0` e `DismemberLimbAlt` (`0x033A9730`):

| Bit | Máscara Hex | Zona Anatômica | Osso Raiz da Parte | Hash de Bloqueio (Roupa/Armor) | Massa Ref. (kg) |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `0` | `0x00000001` | Cabeça (Explosão Craniana) | `SKEL_Head` | `—` | `4.8` |
| `1` | `0x00000002` | Cabeça (Decapitação) | `SKEL_Head` | `—` | `4.8` |
| `2` | `0x00000004` | Pescoço (Reservado) | `SKEL_Neck_1` | `—` | `5.0` |
| `3` | `0x00000008` | Mão Esquerda | `SKEL_L_Hand` | `0xA723F973` | `0.6` |
| `4` | `0x00000010` | Antebraço Esquerdo | `SKEL_L_Forearm` | `0xE44451CC` | `1.8` |
| `5` | `0x00000020` | Braço Esquerdo Completo | `SKEL_L_UpperArm` | `0xE44451CC` | `3.5` |
| `6` | `0x00000040` | Mão Direita | `SKEL_R_Hand` | `0x2C577F37` | `0.6` |
| `7` | `0x00000080` | Antebraço Direito | `SKEL_R_Forearm` | `0xEE21E2CB` | `1.8` |
| `8` | `0x00000100` | Braço Direito Completo | `SKEL_R_UpperArm` | `0xEE21E2CB` | `3.5` |
| `9` | `0x00000200` | Pé Esquerdo | `SKEL_L_Foot` | `0x32D893FF` | `1.1` |
| `10` | `0x00000400` | Canela / Perna Inf. Esquerda | `SKEL_L_Calf` | `0x4D88DE50` | `3.8` |
| `11` | `0x00000800` | Coxa / Perna Completa Esquerda | `SKEL_L_Thigh` | `0x4D88DE50` | `9.5` |
| `12` | `0x00001000` | Pé Direito | `SKEL_R_Foot` | `0x2398C46E` | `1.1` |
| `13` | `0x00002000` | Canela / Perna Inf. Direita | `SKEL_R_Calf` | `0x5B065133` | `3.8` |
| `14` | `0x00004000` | Coxa / Perna Completa Direita | `SKEL_R_Thigh` | `0x5B065133` | `9.5` |
| `15..16` | `0x00018000` | Sub-zonas distais Braço Esq. | `SKEL_L_Hand` | `0xE44451CC` | `0.4` |
| `17..18` | `0x00060000` | Sub-zonas distais Braço Dir. | `SKEL_R_Hand` | `0xEE21E2CB` | `0.4` |
| `19..20` | `0x00180000` | Sub-zonas distais Perna Esq. | `SKEL_L_Foot` | `0x4D88DE50` | `0.8` |
| `21..22` | `0x00600000` | Sub-zonas distais Perna Dir. | `SKEL_R_Foot` | `0x5B065133` | `0.8` |
| `23` | `0x00800000` | Tronco / Especial | `SKEL_Spine2` | `—` | `18.0` |

---

## 4. Dumper de Anatomia ao Vivo (In-Game)

Para inspecionar modelos novos, NPCs especiais ou esqueletos personalizados em tempo de execução:
- **Via C-ABI**: chame `vd_dump_live_anatomy("plugins/ViceDismemberment/live_anatomy_dump.json")`.
- **Via Luau**: o script `vice_dismemberment.luau` possui atalho opcional configurável (`Shift + F9`) ou função `ViceDismember.dump_ped_bones(ped)` que registra os índices reais de todos os 64 ossos no log `vise.log` usando `PED::GET_PED_BONE_INDEX` e `ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE`.
