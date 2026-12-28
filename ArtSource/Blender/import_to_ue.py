# -*- coding: utf-8 -*-
"""
在 UE 4.27 编辑器命令行中导入 Blender 导出的 SM_TrainingDummy.fbx，并创建/绑定木色系材质。

运行方式（示例，通过批处理避免命令行引号转义问题）：
  UE4Editor-Cmd.exe E:/UE_PROJECTS/UE_Demo/demo.uproject -run=pythonscript
      -script="exec(open('E:/UE_PROJECTS/UE_Demo/ArtSource/Blender/import_to_ue.py', encoding='utf-8').read())"
      -unattended -nosplash -nullrhi -nopause -stdout -FullStdOutLogOutput -abslog=...

说明：需要先在 demo.uproject 里启用 PythonScriptPlugin / EditorScriptingUtilities 插件。
脚本可重复执行（覆盖导入模型，已存在的材质保留并重新绑定）。
"""

import os

import unreal

FBX_PATH = r"E:/UE_PROJECTS/UE_Demo/ArtSource/Blender/SM_TrainingDummy.fbx"
DEST_PATH = "/Game/Meshes/TrainingDummy"
DEST_NAME = "SM_TrainingDummy"
MATERIAL_DIR = DEST_PATH + "/Materials"

# 与 Blender 材质槽同名（FBX 槽位顺序：WoodDark, WoodBody, Iron, WoodLight, Rope, TargetRed）
# 颜色为线性 RGB 基础色；roughness 0~1；metallic 仅金属件非零。
MATERIAL_SPECS = {
    "Dummy_WoodBody": {"color": (0.33, 0.18, 0.09), "roughness": 0.72, "metallic": 0.0},
    "Dummy_WoodDark": {"color": (0.13, 0.065, 0.035), "roughness": 0.80, "metallic": 0.0},
    "Dummy_WoodLight": {"color": (0.58, 0.38, 0.20), "roughness": 0.68, "metallic": 0.0},
    "Dummy_Rope": {"color": (0.64, 0.50, 0.30), "roughness": 0.95, "metallic": 0.0},
    "Dummy_TargetRed": {"color": (0.52, 0.055, 0.045), "roughness": 0.70, "metallic": 0.0},
    "Dummy_Iron": {"color": (0.09, 0.09, 0.10), "roughness": 0.45, "metallic": 0.85},
}


def log(msg):
    unreal.log("[ImportDummy] " + str(msg))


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
    sm.auto_generate_collision = True
    sm.generate_lightmap_u_vs = True
    sm.remove_degenerates = True
    sm.transform_vertex_to_absolute = True
    sm.import_uniform_scale = 1.0
    sm.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS

    task.options = options

    tools = unreal.AssetToolsHelpers.get_asset_tools()
    tools.import_asset_tasks([task])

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
        factory = unreal.MaterialFactoryNew()
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        mat = tools.create_asset(name, MATERIAL_DIR, unreal.Material, factory)
        if not mat:
            raise RuntimeError("Failed to create material: " + asset_path)
        log("created material %s" % asset_path)

    # 清掉旧节点后重建，保证重复运行时颜色/粗糙度/金属度是最新的
    mel.delete_all_material_expressions(mat)

    color_expr = mel.create_material_expression(
        mat, unreal.MaterialExpressionConstant3Vector, -350, -60)
    r, g, b = spec["color"]
    color_expr.set_editor_property("constant", unreal.LinearColor(r, g, b, 1.0))
    mel.connect_material_property(color_expr, "", unreal.MaterialProperty.MP_BASE_COLOR)

    rough_expr = mel.create_material_expression(
        mat, unreal.MaterialExpressionConstant, -350, 120)
    rough_expr.set_editor_property("r", spec["roughness"])
    mel.connect_material_property(rough_expr, "", unreal.MaterialProperty.MP_ROUGHNESS)

    if spec["metallic"] > 0.0:
        metal_expr = mel.create_material_expression(
            mat, unreal.MaterialExpressionConstant, -350, 200)
        metal_expr.set_editor_property("r", spec["metallic"])
        mel.connect_material_property(metal_expr, "", unreal.MaterialProperty.MP_METALLIC)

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
        log("collision_trace_flag=%s simple_collision_count=%s" % (
            bs.get_editor_property("collision_trace_flag"),
            unreal.EditorStaticMeshLibrary.get_simple_collision_count(mesh)))
    except Exception as exc:
        log("report collision failed: %r" % exc)


def main():
    mesh = import_mesh()
    assign_materials(mesh)
    report(mesh)
    try:
        for a in unreal.EditorAssetLibrary.list_assets(DEST_PATH, recursive=True):
            log("asset: %s" % a)
    except Exception as exc:
        log("list_assets failed: %r" % exc)
    log("DONE")


main()
