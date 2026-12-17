# 03 — Pipeline 3D no Blender: Rig de Referência & Tampas Anatômicas (`Stump Caps`)

## Por que NÃO substituímos os membros por modelos genéricos?

Na investigação direta de `game_scarlett_master.exe` (`1.0.2.1`) confirmamos que o GTA VI **não** possui props soltos pré-fabricados de braços, cabeças ou pernas. Porém, usar modelos genéricos destruiria a fidelidade visual porque cada NPC tem **rosto único, tom de pele, maquiagem, bronzeado (*tanlines*), tatuagens, pelos e roupas diferentes**.

Por isso, o **ViceDismemberment** preserva 100% da aparência original do NPC vítima:
1. **`OriginalNpcClone` (Modo Principal)**:
   - Copia a aparência completa (`MISC::_COPY_APPEARANCE_OF_PED_TO_OUTFIT_COLLECTION`) e as roupas (`MISC::_COPY_PED_OUTFIT_TO_COLLECTION`) do NPC vítima para um `OutfitCollection` temporário.
   - Cria o portador ragdoll com `PED::_CREATE_PED_OUTFIT` exatamente na posição/rotação mundial da articulação cortada.
   - Aplica **Inverse `crSkeleton` Bone Masking** dentro de `ViceDismemberment.asi` (`crSkeleton::PoseAndUpdateFused` / `crSkeleton::Update`), mantendo apenas a subárvore do membro decepado e encolhendo o restante do esqueleto para zero.
   - Resultado: **o braço/cabeça/perna no chão tem exatamente a pele, bronzeado, maquiagem, rosto e manga de camisa do NPC que acabou de perdê-lo!**

---

## 1. Papel do Blender (`5.3.1+`) neste Projeto

O script `blender/generate_anatomy_assets.py` gera exclusivamente o que realmente ajuda criadores de mods e o fechamento visual do plano de corte:

1. **`assets/3d/blend/vd_gtavi_skeleton_ref.blend` (+ `.glb`)**:
   - Rig de referência completo com os 64 ossos do GTA VI (`Z-up`, `1 unidade = 1 metro`), planos de corte coloridos e anotados pelos **bits `0..14` e `23`**, pronto para criadores de armas brancas, animações e execuções calibrarem seus pontos de impacto.
2. **3 Tampas Anatômicas de Corte (*Stump Caps*)** em `.blend`, `.glb` e `.obj`:
   - `vd_stump_cap_neck` (seção transversal de pescoço: traqueia, vértebra cervical, músculo estriado e sangue)
   - `vd_stump_cap_arm` (seção transversal de braço/antebraço: úmero/rádio central, músculo e sangue)
   - `vd_stump_cap_leg` (seção transversal de coxa/canela: fêmur/tíbia central, músculo e sangue)
   - Projetadas para acoplar na face cortada do membro clonado do NPC original (opcional via `AttachStumpCap`), sem cobrir a pele, bronzeado, maquiagem ou roupa ao redor.

---

## 2. Streaming RAGE 9 (`vise-vfs.asi`)

Os descritores em `src/bin/mods/stream/vice_dismemberment/vd_limbs.ztyp.xml` e `vd_limb_hashes.json` trazem os hashes **`mm3_64`** pré-calculados para os *stump caps* caso você queira compilá-los em `.zdr`/`.ztd`/`.ztyp` via `rage9-re` / `ttpf-viewer`.
