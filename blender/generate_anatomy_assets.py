"""
ViceDismemberment — Blender 5.3+ Procedural Anatomy Rig & Stump Cap Generator
============================================================================
Generates:
  1. assets/3d/blend/vd_gtavi_skeleton_ref.blend (+ .glb):
     Articulated GTA VI 1.0.2.1 humanoid skeleton reference rig with
     color-coded dismemberment bit zones (0..14, 23) and cut-plane markers.
  2. assets/3d/{blend,glb,obj}/vd_stump_cap_{neck,arm,leg}.{blend,glb,obj}:
     Anatomical cross-section stump caps (muscle ring, wet blood, bone cortex,
     marrow + convex collision hull *_col) for optional Hybrid/PropLimb mode.
     Note: Severed limbs themselves use OriginalNpcClone + Inverse crSkeleton
     Masking so every victim NPC keeps 100% of their original face, skin tone,
     makeup, tanlines, hair, and clothing.
  3. docs/images/skeleton_dismemberment_zones.png & stump_caps_preview.png
  4. src/bin/mods/stream/vice_dismemberment/vd_limbs.ztyp.xml & vd_limb_hashes.json

Run headless:
  blender.exe --background --python blender/generate_anatomy_assets.py
"""

import json
import math
import pathlib
import struct
import bpy
import bmesh
from mathutils import Vector

ROOT = pathlib.Path(__file__).resolve().parent.parent
ASSETS_BLEND = ROOT / "assets" / "3d" / "blend"
ASSETS_GLB   = ROOT / "assets" / "3d" / "glb"
ASSETS_OBJ   = ROOT / "assets" / "3d" / "obj"
DOCS_IMAGES  = ROOT / "docs" / "images"
STREAM_DIR   = ROOT / "src" / "bin" / "mods" / "stream" / "vice_dismemberment"

for d in (ASSETS_BLEND, ASSETS_GLB, ASSETS_OBJ, DOCS_IMAGES, STREAM_DIR):
    d.mkdir(parents=True, exist_ok=True)


def mm3_64(s: str) -> str:
    data = s.lower().encode("ascii")
    length = len(data)
    h1 = 0
    h2 = 0
    c1 = 0x87C37B91114253D5
    c2 = 0x4CF5AD432745937F
    m64 = 0xFFFFFFFFFFFFFFFF

    def rotl64(x, r):
        return ((x << r) | (x >> (64 - r))) & m64

    def fmix64(k):
        k ^= k >> 33
        k = (k * 0xFF51AFD7ED558CCD) & m64
        k ^= k >> 33
        k = (k * 0xC4CEB9FE1A85EC53) & m64
        k ^= k >> 33
        return k

    nblocks = length // 16
    for i in range(nblocks):
        k1, k2 = struct.unpack_from("<QQ", data, i * 16)
        k1 = (k1 * c1) & m64
        k1 = rotl64(k1, 31)
        k1 = (k1 * c2) & m64
        h1 ^= k1
        h1 = rotl64(h1, 27)
        h1 = (h1 + h2) & m64
        h1 = (h1 * 5 + 0x52DCE729) & m64
        k2 = (k2 * c2) & m64
        k2 = rotl64(k2, 33)
        k2 = (k2 * c1) & m64
        h2 ^= k2
        h2 = rotl64(h2, 31)
        h2 = (h2 + h1) & m64
        h2 = (h2 * 5 + 0x38495AB5) & m64

    tail = data[nblocks * 16 :]
    k1 = 0
    k2 = 0
    for idx in range(len(tail) - 1, -1, -1):
        b = tail[idx]
        if idx >= 8:
            k2 ^= b << ((idx - 8) * 8)
        else:
            k1 ^= b << (idx * 8)
    if len(tail) > 8:
        k2 = (k2 * c2) & m64
        k2 = rotl64(k2, 33)
        k2 = (k2 * c1) & m64
        h2 ^= k2
    if len(tail) > 0:
        k1 = (k1 * c1) & m64
        k1 = rotl64(k1, 31)
        k1 = (k1 * c2) & m64
        h1 ^= k1

    h1 ^= length
    h2 ^= length
    h1 = (h1 + h2) & m64
    h2 = (h2 + h1) & m64
    h1 = fmix64(h1)
    h2 = fmix64(h2)
    h1 = (h1 + h2) & m64
    return f"0x{h1:016X}"


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_pbr_mat(name, base_color, roughness=0.45, metallic=0.0, coat=0.0, emission=None):
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (*base_color, 1.0)
        bsdf.inputs["Roughness"].default_value = roughness
        bsdf.inputs["Metallic"].default_value = metallic
        if "Coat Weight" in bsdf.inputs:
            bsdf.inputs["Coat Weight"].default_value = coat
        if emission and "Emission Color" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = (*emission, 1.0)
            bsdf.inputs["Emission Strength"].default_value = 0.65
    return mat


def setup_studio_render(cam_loc, target_loc, out_path, res_x=1440, res_y=900):
    scene = bpy.context.scene
    # Prefer Cycles or Workbench/EEVEE safely across headless builds
    available = {e.identifier for e in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items}
    if "BLENDER_EEVEE_NEXT" in available:
        scene.render.engine = "BLENDER_EEVEE_NEXT"
    elif "BLENDER_EEVEE" in available:
        scene.render.engine = "BLENDER_EEVEE"
    else:
        scene.render.engine = "BLENDER_WORKBENCH"

    scene.render.resolution_x = res_x
    scene.render.resolution_y = res_y
    scene.render.image_settings.file_format = "PNG"
    scene.render.filepath = str(out_path)

    if scene.world is None:
        scene.world = bpy.data.worlds.new("VD_StudioWorld")
    scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.045, 0.05, 0.065, 1.0)
        bg.inputs["Strength"].default_value = 1.1

    # Key + Rim + Fill lights
    for lname, lloc, energy, color in [
        ("KeyLight", (2.8, -2.5, 3.2), 260.0, (1.0, 0.96, 0.92)),
        ("RimLight", (-2.6, 2.2, 2.6), 190.0, (0.75, 0.85, 1.0)),
        ("FillLight", (-2.0, -2.2, 1.4), 95.0, (0.9, 0.92, 0.98)),
    ]:
        ldata = bpy.data.lights.new(lname, type="AREA")
        ldata.energy = energy
        ldata.color = color
        ldata.size = 2.0
        lobj = bpy.data.objects.new(lname, ldata)
        lobj.location = lloc
        direction = Vector(target_loc) - Vector(lloc)
        lobj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(lobj)

    cam_data = bpy.data.cameras.new("StudioCam")
    cam_data.lens = 45.0
    cam_obj = bpy.data.objects.new("StudioCam", cam_data)
    cam_obj.location = cam_loc
    direction = Vector(target_loc) - Vector(cam_loc)
    cam_obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(cam_obj)
    scene.camera = cam_obj

    bpy.ops.render.render(write_still=True)


def export_objects(objs, stem):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]

    blend_path = ASSETS_BLEND / f"{stem}.blend"
    glb_path   = ASSETS_GLB / f"{stem}.glb"
    obj_path   = ASSETS_OBJ / f"{stem}.obj"

    bpy.ops.wm.save_as_mainfile(filepath=str(blend_path))
    bpy.ops.export_scene.gltf(filepath=str(glb_path), use_selection=True, export_format="GLB")
    if hasattr(bpy.ops.wm, "obj_export"):
        bpy.ops.wm.obj_export(
            filepath=str(obj_path),
            export_selected_objects=True,
            forward_axis="Y",
            up_axis="Z",
        )


def build_skeleton_reference():
    clear_scene()
    arm_data = bpy.data.armatures.new("VD_GTAVI_Skeleton_Data")
    arm_data.display_type = "OCTAHEDRAL"
    arm_obj = bpy.data.objects.new("VD_GTAVI_Skeleton_Ref", arm_data)
    bpy.context.scene.collection.objects.link(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")

    # Proportions in meters (Z-up, 1.75m adult humanoid)
    bones_def = [
        ("SKEL_ROOT",       None,              (0.00, 0.00, 0.00), (0.00, 0.00, 0.92)),
        ("SKEL_Pelvis",     "SKEL_ROOT",       (0.00, 0.00, 0.92), (0.00, 0.00, 1.02)),
        ("SKEL_Spine_Root", "SKEL_Pelvis",     (0.00, 0.00, 1.02), (0.00, 0.00, 1.12)),
        ("SKEL_Spine0",     "SKEL_Spine_Root", (0.00, 0.00, 1.12), (0.00, 0.00, 1.22)),
        ("SKEL_Spine1",     "SKEL_Spine0",     (0.00, 0.00, 1.22), (0.00, 0.00, 1.32)),
        ("SKEL_Spine2",     "SKEL_Spine1",     (0.00, 0.00, 1.32), (0.00, 0.00, 1.42)),
        ("SKEL_Spine3",     "SKEL_Spine2",     (0.00, 0.00, 1.42), (0.00, 0.00, 1.49)),
        ("SKEL_Neck_1",     "SKEL_Spine3",     (0.00, 0.00, 1.49), (0.00, 0.00, 1.56)),
        ("SKEL_Neck_2",     "SKEL_Neck_1",     (0.00, 0.00, 1.56), (0.00, 0.00, 1.61)),
        ("SKEL_Head",       "SKEL_Neck_2",     (0.00, 0.00, 1.61), (0.00, 0.00, 1.76)),
        # Left Arm (+X in GTA/Blender character-facing -Y)
        ("SKEL_L_Clavicle", "SKEL_Spine3",     (0.03, 0.00, 1.46), (0.16, 0.00, 1.46)),
        ("SKEL_L_UpperArm", "SKEL_L_Clavicle", (0.16, 0.00, 1.46), (0.43, 0.00, 1.43)),
        ("SKEL_L_Forearm",  "SKEL_L_UpperArm", (0.43, 0.00, 1.43), (0.68, 0.00, 1.40)),
        ("SKEL_L_Hand",     "SKEL_L_Forearm",  (0.68, 0.00, 1.40), (0.78, 0.00, 1.39)),
        # Right Arm
        ("SKEL_R_Clavicle", "SKEL_Spine3",     (-0.03, 0.00, 1.46), (-0.16, 0.00, 1.46)),
        ("SKEL_R_UpperArm", "SKEL_R_Clavicle", (-0.16, 0.00, 1.46), (-0.43, 0.00, 1.43)),
        ("SKEL_R_Forearm",  "SKEL_R_UpperArm", (-0.43, 0.00, 1.43), (-0.68, 0.00, 1.40)),
        ("SKEL_R_Hand",     "SKEL_R_Forearm",  (-0.68, 0.00, 1.40), (-0.78, 0.00, 1.39)),
        # Left Leg
        ("SKEL_L_Thigh",    "SKEL_Pelvis",     (0.10, 0.00, 0.92), (0.10, 0.00, 0.50)),
        ("SKEL_L_Calf",     "SKEL_L_Thigh",    (0.10, 0.00, 0.50), (0.10, 0.00, 0.09)),
        ("SKEL_L_Foot",     "SKEL_L_Calf",     (0.10, 0.00, 0.09), (0.10, -0.13, 0.02)),
        ("SKEL_L_Toe0",     "SKEL_L_Foot",     (0.10, -0.13, 0.02), (0.10, -0.20, 0.01)),
        # Right Leg
        ("SKEL_R_Thigh",    "SKEL_Pelvis",     (-0.10, 0.00, 0.92), (-0.10, 0.00, 0.50)),
        ("SKEL_R_Calf",     "SKEL_R_Thigh",    (-0.10, 0.00, 0.50), (-0.10, 0.00, 0.09)),
        ("SKEL_R_Foot",     "SKEL_R_Calf",     (-0.10, 0.00, 0.09), (-0.10, -0.13, 0.02)),
        ("SKEL_R_Toe0",     "SKEL_R_Foot",     (-0.10, -0.13, 0.02), (-0.10, -0.20, 0.01)),
    ]

    ebones = {}
    for bname, parent, head, tail in bones_def:
        eb = arm_data.edit_bones.new(bname)
        eb.head = head
        eb.tail = tail
        if parent and parent in ebones:
            eb.parent = ebones[parent]
            if Vector(ebones[parent].tail) == Vector(head):
                eb.use_connect = True
        ebones[bname] = eb

    bpy.ops.object.mode_set(mode="OBJECT")

    # Zone visual capsules + cut-plane rings
    mat_head  = make_pbr_mat("VD_Zone_Head",  (0.95, 0.22, 0.22), roughness=0.35, emission=(0.7, 0.1, 0.1))
    mat_arm_l = make_pbr_mat("VD_Zone_LArm",  (0.20, 0.72, 0.95), roughness=0.35, emission=(0.05, 0.35, 0.6))
    mat_arm_r = make_pbr_mat("VD_Zone_RArm",  (0.25, 0.88, 0.52), roughness=0.35, emission=(0.05, 0.45, 0.25))
    mat_leg_l = make_pbr_mat("VD_Zone_LLeg",  (0.95, 0.68, 0.15), roughness=0.35, emission=(0.55, 0.35, 0.02))
    mat_leg_r = make_pbr_mat("VD_Zone_RLeg",  (0.82, 0.35, 0.95), roughness=0.35, emission=(0.42, 0.12, 0.55))
    mat_torso = make_pbr_mat("VD_Zone_Torso", (0.55, 0.58, 0.64), roughness=0.65)
    mat_cut   = make_pbr_mat("VD_Cut_Plane",  (1.00, 0.92, 0.25), roughness=0.25, emission=(0.9, 0.75, 0.1))

    created = [arm_obj]

    def add_limb_capsule(name, p0, p1, radius, mat):
        v0, v1 = Vector(p0), Vector(p1)
        mid = (v0 + v1) * 0.5
        length = (v1 - v0).length
        bpy.ops.mesh.primitive_cylinder_add(vertices=18, radius=radius, depth=max(length, 0.02), location=mid)
        obj = bpy.context.active_object
        obj.name = name
        obj.rotation_euler = (v1 - v0).normalized().to_track_quat("Z", "Y").to_euler()
        obj.data.materials.append(mat)
        created.append(obj)

    def add_cut_ring(name, pos, axis_dir, radius):
        bpy.ops.mesh.primitive_torus_add(
            major_segments=28, minor_segments=10,
            major_radius=radius, minor_radius=0.007,
            location=pos
        )
        ring = bpy.context.active_object
        ring.name = name
        ring.rotation_euler = Vector(axis_dir).normalized().to_track_quat("Z", "Y").to_euler()
        ring.data.materials.append(mat_cut)
        created.append(ring)

    # Torso silhouette
    add_limb_capsule("Zone_Pelvis_Torso", (0, 0, 0.92), (0, 0, 1.49), 0.125, mat_torso)
    # Head (Bit 0/1)
    add_limb_capsule("Zone_Bit01_Head", (0, 0, 1.56), (0, 0, 1.76), 0.095, mat_head)
    add_cut_ring("CutPlane_Bit1_Neck", (0, 0, 1.56), (0, 0, 1), 0.072)

    # Left Arm (Bits 5, 4, 3)
    add_limb_capsule("Zone_Bit05_L_UpperArm", (0.16, 0, 1.46), (0.43, 0, 1.43), 0.052, mat_arm_l)
    add_limb_capsule("Zone_Bit04_L_Forearm",  (0.43, 0, 1.43), (0.68, 0, 1.40), 0.042, mat_arm_l)
    add_limb_capsule("Zone_Bit03_L_Hand",     (0.68, 0, 1.40), (0.80, 0, 1.39), 0.036, mat_arm_l)
    add_cut_ring("CutPlane_Bit5_LShoulder", (0.16, 0, 1.46), (1, 0, 0), 0.062)
    add_cut_ring("CutPlane_Bit4_LElbow",    (0.43, 0, 1.43), (1, 0, 0), 0.050)
    add_cut_ring("CutPlane_Bit3_LWrist",    (0.68, 0, 1.40), (1, 0, 0), 0.042)

    # Right Arm (Bits 8, 7, 6)
    add_limb_capsule("Zone_Bit08_R_UpperArm", (-0.16, 0, 1.46), (-0.43, 0, 1.43), 0.052, mat_arm_r)
    add_limb_capsule("Zone_Bit07_R_Forearm",  (-0.43, 0, 1.43), (-0.68, 0, 1.40), 0.042, mat_arm_r)
    add_limb_capsule("Zone_Bit06_R_Hand",     (-0.68, 0, 1.40), (-0.80, 0, 1.39), 0.036, mat_arm_r)
    add_cut_ring("CutPlane_Bit8_RShoulder", (-0.16, 0, 1.46), (1, 0, 0), 0.062)
    add_cut_ring("CutPlane_Bit7_RElbow",    (-0.43, 0, 1.43), (1, 0, 0), 0.050)
    add_cut_ring("CutPlane_Bit6_RWrist",    (-0.68, 0, 1.40), (1, 0, 0), 0.042)

    # Left Leg (Bits 11, 10, 9)
    add_limb_capsule("Zone_Bit11_L_Thigh", (0.10, 0, 0.92), (0.10, 0, 0.50), 0.080, mat_leg_l)
    add_limb_capsule("Zone_Bit10_L_Calf",  (0.10, 0, 0.50), (0.10, 0, 0.09), 0.058, mat_leg_l)
    add_limb_capsule("Zone_Bit09_L_Foot",  (0.10, 0, 0.09), (0.10, -0.18, 0.02), 0.045, mat_leg_l)
    add_cut_ring("CutPlane_Bit11_LHip",   (0.10, 0, 0.92), (0, 0, 1), 0.088)
    add_cut_ring("CutPlane_Bit10_LKnee",  (0.10, 0, 0.50), (0, 0, 1), 0.066)
    add_cut_ring("CutPlane_Bit9_LAnkle",  (0.10, 0, 0.09), (0, 0, 1), 0.052)

    # Right Leg (Bits 14, 13, 12)
    add_limb_capsule("Zone_Bit14_R_Thigh", (-0.10, 0, 0.92), (-0.10, 0, 0.50), 0.080, mat_leg_r)
    add_limb_capsule("Zone_Bit13_R_Calf",  (-0.10, 0, 0.50), (-0.10, 0, 0.09), 0.058, mat_leg_r)
    add_limb_capsule("Zone_Bit12_R_Foot",  (-0.10, 0, 0.09), (-0.10, -0.18, 0.02), 0.045, mat_leg_r)
    add_cut_ring("CutPlane_Bit14_RHip",   (-0.10, 0, 0.92), (0, 0, 1), 0.088)
    add_cut_ring("CutPlane_Bit13_RKnee",  (-0.10, 0, 0.50), (0, 0, 1), 0.066)
    add_cut_ring("CutPlane_Bit12_RAnkle", (-0.10, 0, 0.09), (0, 0, 1), 0.052)

    export_objects(created, "vd_gtavi_skeleton_ref")
    setup_studio_render((2.35, -3.55, 1.10), (0.0, 0.0, 0.90), DOCS_IMAGES / "skeleton_dismemberment_zones.png")


def build_stump_cap_mesh(name, outer_r, bone_r, depth, loc_offset=(0.0, 0.0, 0.0)):
    mat_muscle = make_pbr_mat(f"{name}_muscle", (0.38, 0.04, 0.04), roughness=0.28, coat=0.75)
    mat_blood  = make_pbr_mat(f"{name}_blood",  (0.22, 0.01, 0.015), roughness=0.08, coat=1.0)
    mat_bone   = make_pbr_mat(f"{name}_bone",   (0.84, 0.80, 0.70), roughness=0.45)

    # Outer striated muscle disc/bevel (origin 0,0,0 at cut face)
    bm = bmesh.new()
    bmesh.ops.create_cone(
        bm, cap_ends=True, cap_tris=False, segments=24,
        radius1=outer_r, radius2=outer_r * 0.84, depth=depth
    )
    # Organic slight ragged cut edge variation
    for v in bm.verts:
        ang = math.atan2(v.co.y, v.co.x)
        v.co.x *= 1.0 + 0.06 * math.sin(ang * 5.0)
        v.co.y *= 1.0 + 0.05 * math.cos(ang * 3.0)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()

    cap_obj = bpy.data.objects.new(name, mesh)
    cap_obj.location = loc_offset
    cap_obj.data.materials.append(mat_muscle)
    bpy.context.scene.collection.objects.link(cap_obj)

    # Central protruding bone cortex + marrow stud
    bm_b = bmesh.new()
    bmesh.ops.create_cone(
        bm_b, cap_ends=True, cap_tris=False, segments=16,
        radius1=bone_r, radius2=bone_r * 0.88, depth=depth * 1.45
    )
    bmesh.ops.translate(bm_b, verts=bm_b.verts, vec=(0.0, 0.0, depth * 0.35))
    mesh_b = bpy.data.meshes.new(f"{name}_bone")
    bm_b.to_mesh(mesh_b)
    bm_b.free()
    bone_obj = bpy.data.objects.new(f"{name}_bone", mesh_b)
    bone_obj.location = loc_offset
    bone_obj.data.materials.append(mat_bone)
    bpy.context.scene.collection.objects.link(bone_obj)

    # Inner arterial blood pool cap
    bm_bl = bmesh.new()
    bmesh.ops.create_cone(
        bm_bl, cap_ends=True, cap_tris=False, segments=20,
        radius1=outer_r * 0.72, radius2=outer_r * 0.68, depth=depth * 0.25
    )
    bmesh.ops.translate(bm_bl, verts=bm_bl.verts, vec=(0.0, 0.0, depth * 0.42))
    mesh_bl = bpy.data.meshes.new(f"{name}_blood")
    bm_bl.to_mesh(mesh_bl)
    bm_bl.free()
    blood_obj = bpy.data.objects.new(f"{name}_blood", mesh_bl)
    blood_obj.location = loc_offset
    blood_obj.data.materials.append(mat_blood)
    bpy.context.scene.collection.objects.link(blood_obj)

    # Simplified convex collision hull
    bm_c = bmesh.new()
    bmesh.ops.create_cone(
        bm_c, cap_ends=True, cap_tris=True, segments=10,
        radius1=outer_r, radius2=outer_r * 0.85, depth=depth
    )
    mesh_c = bpy.data.meshes.new(f"{name}_col")
    bm_c.to_mesh(mesh_c)
    bm_c.free()
    col_obj = bpy.data.objects.new(f"{name}_col", mesh_c)
    col_obj.location = loc_offset
    col_obj.display_type = "WIRE"
    bpy.context.scene.collection.objects.link(col_obj)

    return [cap_obj, bone_obj, blood_obj, col_obj]


def build_all_stump_caps():
    specs = [
        ("vd_stump_cap_neck", 0.058, 0.020, 0.028),
        ("vd_stump_cap_arm",  0.048, 0.015, 0.024),
        ("vd_stump_cap_leg",  0.072, 0.022, 0.032),
    ]
    hashes = {}
    for stem, r_out, r_bone, d in specs:
        clear_scene()
        objs = build_stump_cap_mesh(stem, r_out, r_bone, d)
        export_objects(objs, stem)
        hashes[stem] = mm3_64(stem)

    # Render combined preview sheet
    clear_scene()
    all_preview = []
    offsets = [(-0.18, 0.0, 0.0), (0.0, 0.0, 0.0), (0.19, 0.0, 0.0)]
    for (stem, r_out, r_bone, d), off in zip(specs, offsets):
        objs = build_stump_cap_mesh(stem, r_out, r_bone, d, loc_offset=off)
        # Hide wire collision in render
        objs[-1].hide_render = True
        all_preview.extend(objs)

    setup_studio_render((0.0, -0.55, 0.28), (0.0, 0.0, 0.01), DOCS_IMAGES / "stump_caps_preview.png")

    # Emit RAGE 9 streaming descriptors (.ztyp.xml + hash manifest)
    (STREAM_DIR / "vd_limb_hashes.json").write_text(
        json.dumps(
            {
                "schema": "vice_dismemberment.vfs_hashes.v1",
                "note": "MurmurHash3-x64-128 low 64-bit archetype hashes for optional RAGE 9 VFS stump caps.",
                "archetypes": hashes,
            },
            indent=2,
        )
        + "\n",
        encoding="utf-8",
    )

    xml_lines = [
        '<?xml version="1.0" encoding="UTF-8"?>',
        "<CMapTypes>",
        "  <extensions />",
        "  <archetypes>",
    ]
    for stem, h64 in hashes.items():
        xml_lines.extend([
            '    <Item type="CBaseArchetypeDef">',
            f"      <name>{stem}</name>",
            f"      <hash64>{h64}</hash64>",
            "      <lodDist value=\"45.0\" />",
            "      <flags value=\"32\" />",
            f"      <physicsDictionary>{stem}</physicsDictionary>",
            f"      <drawableDictionary>{stem}</drawableDictionary>",
            "      <textureDictionary>vd_stump_caps</textureDictionary>",
            "    </Item>",
        ])
    xml_lines.extend(["  </archetypes>", "</CMapTypes>"])
    (STREAM_DIR / "vd_limbs.ztyp.xml").write_text("\n".join(xml_lines) + "\n", encoding="utf-8")


if __name__ == "__main__":
    build_skeleton_reference()
    build_all_stump_caps()
    print("ViceDismemberment Blender assets generated successfully.")
