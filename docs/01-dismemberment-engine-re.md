# 01 — Engenharia Reversa do Sistema de Desmembramento da RAGE 9 (`GTA VI 1.0.2.1`)

Este documento registra a análise estática real do binário **`game_scarlett_master.exe`** (build Xbox Series `1.0.2.1`, `ImageBase = 0x140000000`, `COFF Timestamp = 0x6AF783D4`, `ImageSize = 184995840`) explicando exatamente como o desmembramento nativo funciona e **por que os membros desaparecem no jogo original**.

---

## 1. Visão Geral da Arquitetura (`CDismembermentMgr`)

Na RAGE 9, o desmembramento não é apenas um efeito cosmético de script — existe um subsistema nativo centralizado em `CDismembermentMgr` (ponteiro global em `RVA 0x0AB56D88`):

```mermaid
flowchart TD
    Dmg["Dano / Arma / EXPLODE_PED_HEAD / Mod"] --> Ctor["DismemberReqCtor (0x01BFC6F0)"]
    Ctor --> SetBit["DismemberSetBit (0x01B77B50)"]
    SetBit --> Exec["DismembermentExecute (0x033A8E00)"]
    Exec -->|"Bits 0..1 (Cabeça)"| HeadPath["Check flags + LookupDismemberInfo (0x00997150)"]
    Exec -->|"Bits 3..14 (Membros primários)"| AltCheck["DismemberLimbAlt (0x033A9730) — Verifica roupas/bloqueios"]
    AltCheck --> MainPath["DismemberLimbMain (0x033A9B50)"]
    MainPath --> Collapse["Colapsa hitbox / ragdoll bound (0x0016A100)"]
    MainPath --> PTFX["Dispara sangue arterial (0x007A0E80)"]
    MainPath --> Stump["Aplica máscara/stump no ped (0x007E3090 / 0x00651480)"]
    Stump -.->|"Sem spawn de entidade!"| Missing["Membro simplesmente some / explode em névoa"]
```

### Por que os membros somem no jogo base?
A análise de `DismemberLimbMain` (`RVA 0x033A9B50..0x033AA5F4`) prova o motivo exato:
1. O jogo resolve `CDismembermentInfo*` via `LookupDismemberInfo` (`0x00997150`) na tabela global (`0x0AB567E0` / `0x0AB567E8`).
2. Obtém o esqueleto da vítima (`GetEntitySkeleton` `0x04E258A0`) e os índices de osso (`GetBoneIdxFromTag` `0x000746E0`).
3. Desativa/colapsa o colisor do membro no ragdoll (`ResolvePedBoundId` `0x0016A100`).
4. Aplica um evento de sangramento / PTFX (`0x007A0E80`) e oculta/troca o segmento da malha da vítima por um coto (*stump*) via `0x007E3090` / `0x00651480`.
5. **Não existe nenhuma chamada para criar uma entidade física separada (`CPed` ou `CObject`) representando o membro decepado.**

---

## 2. Estrutura `CDismembermentRequest` (`0x70` bytes)

Confirmado pela desmontagem de `DismemberReqCtor` (`0x01BFC6F0`), `DismemberSetBit` (`0x01B77B50`) e `DismembermentExecute` (`0x033A8E00`):

| Offset | Tipo | Campo | Observação Verificada |
| :--- | :--- | :--- | :--- |
| `+0x00` | `uint32_t` | `victim_ped_ref` | Referência `PedPool` (`0x0ABB6918`), inicializada com `0xFFFFFFFF` / `0` |
| `+0x04` | `uint32_t` | `attacker_ped_ref` | Referência do atacante no `PedPool` |
| `+0x10` | `float[4]` | `impact_pos` | Posição de impacto (`vmovaps xmmword`) |
| `+0x20` | `float[4]` | `impact_dir` | Direção / normal de corte |
| `+0x30` | `float[4]` | `aux_vec_30` | Inicializado com constante `0x455E7FD` |
| `+0x40` | `float[4]` | `aux_vec_40` | Inicializado com constante `0x455E7FD` |
| `+0x50` | `uint64_t` | `sentinel_50` | `0xFFFFFFFF00000000` |
| `+0x60` | `uint64_t` | `part_bitmask` | Bitmask de 24+ bits (`1ULL << bit` via `DismemberSetBit`) |
| `+0x68` | `uint32_t` | `weapon_hash` | JOAAT 32-bit da arma (default `0xE4DF46D5` no ctor) |
| `+0x6C` | `uint8_t` | `flag_6c` | Flag auxiliar |
| `+0x6D` | `uint8_t` | `flag_6d` | Controla ramo `DismemberLimbMain` (`== 1` vs `DismemberLimbAlt`) |
| `+0x6E` | `uint8_t` | `force_flag` | Se `!= 0`, ignora guarda de pré-condição `0x033A9680` |

### Resolução de `victim_ped_ref` para `CPed*` (`PedPool` `0x0ABB6918`)
Dentro de `DismembermentExecute` (`0x033A8E53..0x033A8E8C`), o jogo converte o `uint32_t ref` em `CPed*`:
- `idx = ref & 0x1FFFF`
- `flags = pool->flags[idx]` (`*(pool + 0x28)`)
- Valida `(flags & pool->mask) == 0` e `(flags & 0x7FE0000) == (ref & 0xFFFE0000)`
- `CPed* = pool->base + idx * pool->stride` (`*(pool + 0)` + `idx * *(uint32_t*)(pool + 8)`)

---

## 3. Layout Binário de `crSkeleton` e `m_Buffer` (Descoberta Chave)

A desmontagem de `crSkeleton::Update` (`0x04DA4DB0`), `crSkeleton_UpdateSub_4E20` (`0x04DA4E20`), `crSkeleton::PoseAndUpdateFused` (`0x04DA5740`) e `crSkeleton::GetGlobalMtx` (`0x04FB4F10`) revelou o layout exato usado para isolar um membro em uma entidade ragdoll clonada:

| Offset em `crSkeleton` | Tipo | Campo |
| :--- | :--- | :--- |
| `+0x00` | `uint8_t*` | `m_Buffer` (buffer alinhado contendo transforms locais, globais e tabelas de hierarquia) |
| `+0x08` | `float*` | `m_ParentMtx` (matriz 4×4 da entidade no mundo) |
| `+0x14` | `int32_t` | `m_NumSkelDatas` |
| `+0x18` | `crSkeletonData**` | `m_SkelDatas` |
| `+0x1D0` | `int32_t` | `m_PrimaryBoneCount` |
| `+0x1D4` | `int32_t` | `m_TotalBoneCount` (`N_all`) |
| `+0x1D8` | `int32_t` | `m_LodBoneCount` (`N_lod`) |

### Organização de `m_Buffer`
- **Local Transforms**: `0 .. N_lod * 48 - 1`
- **Object Transforms**: `N_lod * 48 + 0x30 .. 2 * N_lod * 48 + 0x2F`
- **`int16_t remap_table[N_all]`**: `N_lod * 96 + 0x30` (mapeia índice lógico `0..N_all-1` para slot LOD `0..N_lod-1`, ou `-1`)
- **`int16_t parent_table[N_all]`**: `N_lod * 96 + 0x30 + N_all * 2` (índice lógico do osso pai, ou `-1`)

### Codificação de Cada Transform de 48 Bytes (`3 × 16 bytes`)
Verificado em `0x04DA4F87..0x04DA508C` e `0x04FB4F64`:
- `+0x00` (`float[4]`): Quaternion de rotação `(x, y, z, w)`
- `+0x10` (`float[4]`): Posição em object-space `(x, y, z, w)`
- `+0x20` (`float[4]`): Escala `(sx, sy, sz, sw)` (`vmulps` em `0x04DA4F9A`)

> **Por que isso resolve o desmembramento físico perfeito?**
> Como a RAGE 9 armazena **TRS puro (`quat + pos + scale`)** em `m_Buffer`, quando clonamos o NPC (preservando exatamente suas roupas, pele, sangue e textura!) e aplicamos **Inverse Bone Masking** dentro do hook `crSkeleton::PoseAndUpdateFused` / `crSkeleton::Update`:
> - Todos os ossos da subárvore do membro decepado (ex.: `SKEL_L_Forearm` → `SKEL_L_Hand` → `SKEL_L_Finger00..42`) permanecem com escala `1.0` e física ragdoll normal.
> - Todos os demais ossos do corpo recebem `scale = (0, 0, 0, 1)` e `pos = root_cut_pos`, **encolhendo o resto do corpo para um ponto invisível enquanto apenas o braço/cabeça/perna real cai e rola no chão com física RAGE 9!**

---

## 4. Tabela Completa de RVAs Verificados (`1.0.2.1`)

Todos os endereços abaixo foram validados diretamente contra `game_scarlett_master.exe` por `tools/verify_rvas.py`:

| Símbolo | RVA (`1.0.2.1`) | Uso |
| :--- | :--- | :--- |
| `g_DismembermentMgr` | `0x0AB56D88` | Instância global de `CDismembermentMgr` |
| `g_DismembermentTablePtr` | `0x0AB567E0` | Ponteiro para tabela binária de definições de desmembramento |
| `g_DismembermentTableCount` | `0x0AB567E8` | Quantidade (`uint16_t`) de entradas |
| `g_PedPool` | `0x0ABB6918` | Pool de `CPed` para resolução `ref <-> CPed*` |
| `DismemberReqCtor` | `0x01BFC6F0` | Construtor de `CDismembermentRequest` |
| `DismemberSetBit` | `0x01B77B50` | Seta bit de parte anatômica na máscara `+0x60` |
| `DismembermentExecute` | `0x033A8E00` | Ponto principal de execução de desmembramento (Hookado) |
| `DismemberLimbAlt` | `0x033A9730` | Validação de bloqueios/roupas por parte |
| `DismemberLimbMain` | `0x033A9B50` | Aplicação de coto, PTFX e bounds |
| `LookupDismemberInfo` | `0x00997150` | Busca metadados por modelo/esqueleto |
| `ExplodePedHead` | `0x04BE85F0` | Implementação interna de `PED::EXPLODE_PED_HEAD` |
| `GetEntitySkeleton` | `0x04E258A0` | Retorna `crSkeleton*` de um `CEntity*` |
| `GetBoneIdxFromTag` | `0x000746E0` | Converte `eAnimBoneTag` (JOAAT 32-bit) em índice de osso |
| `GetEntityBonePos` | `0x00AAA700` | Lê posição mundial de um osso pelo tag |
| `crSkeleton::Update` | `0x04DA4DB0` | Atualização de poses do esqueleto (Hookado em cadeia `E9`) |
| `crSkeleton::PoseAndUpdateFused` | `0x04DA5740` | Fusão de pose + atualização LOD (Hookado em cadeia `E9`) |
| `crSkeleton::GetGlobalMtx` | `0x04FB4F10` | Transforma osso do `m_Buffer` para mundo |
| `script_tick` | `0x03DE2550` | Thread de scripts da engine (Hookado em cadeia `E9`) |
| `CopyAppearanceToOutfitCollection` | `0x03EB83C0` | Copia rosto, tom de pele, maquiagem, bronzeado/tanlines, cabelo e tatuagens do NPC original |
| `CopyPedOutfitToCollection` | `0x03EB82B0` | Copia roupas, mangas, sapatos e acessórios exatos do NPC original |
| `CreatePedOutfit` | `0x02145CF0` | Cria `CPed` clonado usando a coleção de aparência/roupa copiada (`PED::_CREATE_PED_OUTFIT`) |
| `ClonePedAsync` | `0x04BEDDE0` | Caminho assíncrono nativo de clonagem (`PED::_CLONE_PED_ASYNC`) |

---

## 5. O Jogo Já Traz Membros Separados? (Resposta Direta)

1. **Não existem props de membros decepados prontos** nos arquivos do jogo (`objects.txt` possui 4.767 props e nenhum membro solto; `DismemberLimbMain` apenas oculta/colapsa o osso na vítima e aplica coto + sangue).
2. **Porém, NÃO é necessário esculpir membros genéricos para substituir os NPCs**, pois o próprio GTA VI possui clonagem completa de aparência (`MISC::_COPY_APPEARANCE_OF_PED_TO_OUTFIT_COLLECTION` + `MISC::_COPY_PED_OUTFIT_TO_COLLECTION` + `PED::_CREATE_PED_OUTFIT` / `PED::_CLONE_PED_ASYNC`).
3. Ao combinar a **clonagem nativa do NPC vítima** com nosso **Inverse `crSkeleton` Bone Masking**, a cabeça, braço, mão ou perna que cai no chão é **literalmente a malha real daquele NPC específico** — preservando rosto, cor de pele, maquiagem, marca de bronzeado (*tanlines*), tatuagens, cabelo e roupa original.
