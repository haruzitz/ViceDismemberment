#include "rva_1021.h"
#include "skeleton_mask.h"
#include "dismember_hook.h"
#include "vice_dismember_api.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

namespace {

// Build a synthetic crSkeleton + m_Buffer matching exact 1.0.2.1 offsets
struct SyntheticSkeleton {
    vd::rva::CrSkeletonHeader hdr{};
    std::vector<uint8_t> buffer;

    void init(int32_t n_all, int32_t n_lod, const int16_t* parents) {
        memset(&hdr, 0, sizeof(hdr));
        hdr.m_TotalBoneCount = n_all;
        hdr.m_LodBoneCount   = n_lod;

        size_t obj_off    = static_cast<size_t>(n_lod) * 48u + 0x30u;
        size_t remap_off  = static_cast<size_t>(n_lod) * 96u + 0x30u;
        size_t parent_off = remap_off + static_cast<size_t>(n_all) * 2u;
        size_t total_sz   = parent_off + static_cast<size_t>(n_all) * 2u + 64u;
        buffer.assign(total_sz, 0);
        hdr.m_Buffer = buffer.data();

        auto* obj_xf  = reinterpret_cast<vd::rva::CrBoneTransform*>(buffer.data() + obj_off);
        auto* remap   = reinterpret_cast<int16_t*>(buffer.data() + remap_off);
        auto* par_tbl = reinterpret_cast<int16_t*>(buffer.data() + parent_off);

        for (int32_t i = 0; i < n_all; ++i) {
            par_tbl[i] = parents[i];
            remap[i] = (i < n_lod) ? static_cast<int16_t>(i) : -1;
        }
        for (int32_t s = 0; s < n_lod; ++s) {
            obj_xf[s].quat[3]  = 1.0f;
            obj_xf[s].pos[0]   = static_cast<float>(s) * 0.1f;
            obj_xf[s].pos[1]   = 0.0f;
            obj_xf[s].pos[2]   = 1.0f + static_cast<float>(s) * 0.05f;
            obj_xf[s].pos[3]   = 1.0f;
            obj_xf[s].scale[0] = 1.0f;
            obj_xf[s].scale[1] = 1.0f;
            obj_xf[s].scale[2] = 1.0f;
            obj_xf[s].scale[3] = 1.0f;
        }
    }

    const vd::rva::CrBoneTransform& obj(int32_t slot) const {
        size_t obj_off = static_cast<size_t>(hdr.m_LodBoneCount) * 48u + 0x30u;
        return reinterpret_cast<const vd::rva::CrBoneTransform*>(buffer.data() + obj_off)[slot];
    }
};

void test_inverse_mask_subtrees() {
    // 10-bone humanoid hierarchy:
    // 0:ROOT, 1:Pelvis(0), 2:Spine(1), 3:Neck(2), 4:Head(3),
    // 5:L_UpperArm(2), 6:L_Forearm(5), 7:L_Hand(6), 8:L_Finger(7), 9:L_Thigh(1)
    const int16_t parents[10] = { -1, 0, 1, 2, 3, 2, 5, 6, 7, 1 };
    SyntheticSkeleton sk;

    // Case A: Sever Left Forearm (bone 6) -> keeps 6,7,8; collapses 0,1,2,3,4,5,9
    sk.init(10, 10, parents);
    int collapsed = vd::ApplyInverseSkeletonMask(&sk.hdr, 6);
    assert(collapsed == 7);
    for (int i = 0; i < 10; ++i) {
        const auto& t = sk.obj(i);
        bool expect_kept = (i == 6 || i == 7 || i == 8);
        if (expect_kept) {
            assert(fabsf(t.scale[0] - 1.0f) < 1e-5f);
            assert(fabsf(t.scale[1] - 1.0f) < 1e-5f);
            assert(fabsf(t.scale[2] - 1.0f) < 1e-5f);
        } else {
            assert(fabsf(t.scale[0]) < 1e-5f);
            assert(fabsf(t.scale[1]) < 1e-5f);
            assert(fabsf(t.scale[2]) < 1e-5f);
            // Must snap collapsed bone position to cut root (bone 6 pos = 0.6, 0.0, 1.3)
            assert(fabsf(t.pos[0] - 0.6f) < 1e-5f);
            assert(fabsf(t.pos[2] - 1.3f) < 1e-5f);
        }
    }

    // Case B: Sever Head (bone 4) -> keeps only 4; collapses 9 bones
    sk.init(10, 10, parents);
    collapsed = vd::ApplyInverseSkeletonMask(&sk.hdr, 4);
    assert(collapsed == 9);
    assert(fabsf(sk.obj(4).scale[0] - 1.0f) < 1e-5f);
    assert(fabsf(sk.obj(3).scale[0]) < 1e-5f);
    printf("[PASS] test_inverse_mask_subtrees\n");
}

void test_zones_and_ring_buffer() {
    uint32_t count = 0;
    const vd_bone_zone_t* zones = vd::GetBoneZoneTable(&count);
    assert(count == 24 && zones != nullptr);
    assert(zones[0].root_bone_tag == 0x34C53E77u); // SKEL_Head
    assert(zones[4].root_bone_tag == 0x052EA8FAu); // SKEL_L_Forearm
    assert(zones[13].root_bone_tag == 0xD1BD2D01u); // SKEL_R_Calf

    // Push 140 events into 128-cap ring buffer -> oldest wrap cleanly, latest survive
    for (uint32_t i = 0; i < 140; ++i) {
        vd_dismember_event_t ev{};
        ev.part_bit = i % 24;
        ev.weapon_hash = 0x1000u + i;
        vd::PushEvent(ev);
    }
    int popped = 0;
    uint32_t last_hash = 0;
    vd_dismember_event_t out{};
    while (vd::PopEvent(&out)) {
        ++popped;
        last_hash = out.weapon_hash;
    }
    assert(popped == 127);
    assert(last_hash == 0x1000u + 139);
    printf("[PASS] test_zones_and_ring_buffer\n");
}

} // namespace

int main() {
    test_inverse_mask_subtrees();
    test_zones_and_ring_buffer();
    printf("ALL NATIVE UNIT TESTS PASSED\n");
    return 0;
}
