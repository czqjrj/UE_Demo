# -*- coding: utf-8 -*-
"""
在 UE 4.27 编辑器命令行中导入 Blender 导出的 SM_EnemyProjectile.fbx，并创建/绑定子弹材质。

运行方式（通过批处理，避免命令行引号转义问题）：
  UE4Editor-Cmd.exe E:/UE_PROJECTS/UE_Demo/demo.uproject -run=pythonscript
      -script="exec(open('E:/UE_PROJECTS/UE_Demo/ArtSource/Blender/import_projectile_to_ue.py', encoding='utf-8').read())"
      -unattended -nosplash -nullrhi -nopause -stdout -FullStdOutLogOutput -abslog=...

说明：需要 demo.uproject 启用 PythonScriptPlugin / EditorScriptingUtilities 插件。
脚本可重复执行（覆盖导入模型；已存在的材质会重建节点并保存）。
"""

import os

import unreal

FBX_PATH = r"E:/UE_PROJECTS/UE_Demo/ArtSource/Blender/SM_EnemyProjectile.fbx"
DEST_PATH = "/Game/Meshes/EnemyProjectile"
DEST_NAME = "SM_EnemyProjectile"
MATERIAL_DIR = DEST_PATH + "/Materials"

# 按 FBX 材质槽名（Bullet_Body / Bullet_Fin / Bullet_Glow / Bullet_Trim）配置。
# color / roughness / metallic 为线性空间数值；emissive 非空时连接自发光颜色。
MATERIAL_SPECS = {
    "Bullet_Body": {
        "color": (0.07, 0.08, 0.10), "roughness": 0.38, "metallic": 0.85,
    },
    "Bullet_Trim": {
        "color": (0.62, 0.40, 0.10), "roughness": 0.32, "metallic": 0.92,
    },
    "Bullet_Fin": {
        "color": (0.40, 0.03, 0.03), "roughness": 0.50, "metallic": 0.25,
    },
    "Bullet_Glow": {
        "color": (0.95, 0.25, 0.05), "roughness": 0.40, "metallic": 0.0,
        "emissive": (14.0, 2.2, 0.35),
    },
}


def log(msg):
    unreal.log("[ImportProjectile] " + str(msg))


def import_mesh():
    if not os.path.isfile(FBX_PATH):
        raise RuntimeError("FBX not found: " + FBX_PATH)

    task = unreal.AssetImportTask()
    task.filename = FBX_PATH
    task.destination_path = DEST_PATH
    task.destination_name = DEST_NAME
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = True

    options = unreal.FbxImportUI()
    options.import_mesh = True
    options.import_as_skeletal = False
    options.import_animations = False
    options.import_materials = False
    options.import_textures = False
    options.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH

    sm = options.static_mesh_import_data
    sm.combine_meshes = True
    sm.auto_generate_collision = False  # 子弹视觉网格不参与碰撞，碰撞由 CollisionSphere 负责
    sm.generate_lightmap_u_vs = True
    sm.remove_degenerates = True
    sm.transform_vertex_to_absolute = True
    sm.import_uniform_scale = 1.0
    sm.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS

    task.options = options
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    mesh = unreal.load_asset(DEST_PATH + "/" + DEST_NAME)
    log("loaded mesh = %s" % mesh)
    if not mesh:
        raise RuntimeError("StaticMesh import failed: %s/%s" % (DEST_PATH, DEST_NAME))

    bounds = mesh.get_bounds()
    log("bounds origin=%s extent=%s" % (bounds.origin, bounds.box_extent))
    return mesh


def ensure_material(name, spec):
    asset_path = MATERIAL_DIR + "/" + name
    mat = unreal.load_asset(asset_path)
    mel = unreal.MaterialEditingLibrary
    eal = unreal.EditorAssetLibrary

    if mat is None:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, MATERIAL_DIR, unreal.Material, unreal.MaterialFactoryNew())
        if not mat:
            raise RuntimeError("Failed to create material: " + asset_path)
        log("created material %s" % asset_path)

    mel.delete_all_material_expressions(mat)

    r, g, b = spec["color"]
    color_expr = mel.create_material_expression(
        mat, unreal.MaterialExpressionConstant3Vector, -350, -60)
    color_expr.set_editor_property("constant", unreal.LinearColor(r, g, b, 1.0))
    mel.connect_material_property(color_expr, "", unreal.MaterialProperty.MP_BASE_COLOR)

    rough_expr = mel.create_material_expression(
        mat, unreal.MaterialExpressionConstant, -350, 120)
    rough_expr.set_editor_property("r", spec["roughness"])
    mel.connect_material_property(rough_expr, "", unreal.MaterialProperty.MP_ROUGHNESS)

    if spec.get("metallic", 0.0) > 0.0:
        metal_expr = mel.create_material_expression(
            mat, unreal.MaterialExpressionConstant, -350, 200)
        metal_expr.set_editor_property("r", spec["metallic"])
        mel.connect_material_property(metal_expr, "", unreal.MaterialProperty.MP_METALLIC)

    emissive = spec.get("emissive")
    if emissive:
        er, eg, eb = emissive
        em_expr = mel.create_material_expression(
            mat, unreal.MaterialExpressionConstant3Vector, -350, 300)
        em_expr.set_editor_property("constant", unreal.LinearColor(er, eg, eb, 1.0))
        mel.connect_material_property(em_expr, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.recompile_material(mat)
    eal.save_loaded_asset(mat, False)
    return mat


def assign_materials(mesh):
    mats = mesh.get_editor_property("static_materials")
    log("static_materials count=%d" % len(mats))
    for i, slot in enumerate(mats):
        slot_name = str(slot.get_editor_property("material_slot_name"))
        spec = MATERIAL_SPECS.get(slot_name)
        if spec is None:
            log("slot[%d] %s has no spec, skipped" % (i, slot_name))
            continue
        mat = ensure_material(slot_name, spec)
        mesh.set_material(i, mat)
        log("slot[%d] %s -> %s" % (i, slot_name, mat.get_path_name()))

    unreal.EditorAssetLibrary.save_loaded_asset(mesh, False)


def report(mesh):
    mats = mesh.get_editor_property("static_materials")
    for i, slot in enumerate(mats):
        mi = slot.get_editor_property("material_interface")
        log("final slot[%d] %s -> %s" % (
            i, slot.get_editor_property("material_slot_name"), mi.get_path_name() if mi else None))
    try:
        bs = mesh.get_editor_property("body_setup")
        log("collision_trace_flag=%s" % bs.get_editor_property("collision_trace_flag"))
    except Exception as exc:
        log("report collision failed: %r" % exc)


def main():
    mesh = import_mesh()
    assign_materials(mesh)
    report(mesh)
    for a in unreal.EditorAssetLibrary.list_assets(DEST_PATH, recursive=True):
        log("asset: %s" % a)
    log("DONE")


main()
