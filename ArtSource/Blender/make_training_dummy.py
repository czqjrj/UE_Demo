"""
在 Blender 中程序化生成训练木桩 SM_TrainingDummy，并导出 FBX 供 UE 4.27 导入。

用法（Blender 5.2 无界面运行）：
    blender.exe --background --factory-startup --python make_training_dummy.py

输出（脚本所在目录的上一级，即 ArtSource/Blender/）：
    - SM_TrainingDummy.fbx  给 UE 导入的模型（单位：米，导出后 UE 中为厘米）
    - TrainingDummy.blend   可继续手工编辑的 Blender 源文件
    - preview.png           预览渲染图（仅用于检查外观，失败不影响导出）

坐标约定：建模时 Z 向上、+Y 为木桩正面；导出前绕 Z 轴转 -90° 让正面朝 +X，
这样 FBX 导入 UE 后正面正好对齐 Actor 的 +X（即 UE 里的“前”），原点在脚底 (0,0,0)。
"""

import math
import os

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
FBX_PATH = os.path.join(HERE, "SM_TrainingDummy.fbx")
BLEND_PATH = os.path.join(HERE, "TrainingDummy.blend")
PREVIEW_PATH = os.path.join(HERE, "preview.png")

PARTS = []


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_material(name, color, roughness=0.7, metallic=0.0):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Base Color"].default_value = (*color, 1.0)
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = metallic
    mat.diffuse_color = (*color, 1.0)  # 实体视图下的颜色
    return mat


def apply_bevel(obj, width, segments=2, angle_deg=35.0):
    if width <= 0.0:
        return
    mod = obj.modifiers.new("Bevel", "BEVEL")
    mod.width = width
    mod.segments = segments
    mod.limit_method = "ANGLE"
    mod.angle_limit = math.radians(angle_deg)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.modifier_apply(modifier=mod.name)


def register(obj, name, mat, bevel=0.0, bevel_segments=2):
    obj.name = name
    obj.data.name = name
    obj.data.materials.append(mat)
    if bevel > 0.0:
        apply_bevel(obj, bevel, bevel_segments)
    PARTS.append(obj)
    return obj


def add_cylinder_xz(name, radius, depth, z_center, mat, vertices=16, bevel=0.0, location=None):
    loc = location if location is not None else (0.0, 0.0, z_center)
    bpy.ops.mesh.primitive_cylinder_add(vertices=vertices, radius=radius, depth=depth, location=loc)
    return register(bpy.context.active_object, name, mat, bevel)


def add_tapered_trunk(name, r_bottom, r_top, depth, z_center, mat, vertices=16, bevel=0.0):
    bpy.ops.mesh.primitive_cone_add(
        vertices=vertices,
        radius1=r_bottom,
        radius2=r_top,
        depth=depth,
        location=(0.0, 0.0, z_center),
    )
    return register(bpy.context.active_object, name, mat, bevel)


def add_peg(name, attach, direction, protrude, radius, mat, embed=0.10, vertices=12, bevel=0.012):
    """从 attach 点沿 direction 伸出的圆木棍（protrude 为露出长度，embed 为埋入长度）。"""
    d = Vector(direction).normalized()
    total = protrude + embed
    center = Vector(attach) + d * (embed + protrude * 0.5)
    rot = d.to_track_quat("Z", "Y").to_euler()
    bpy.ops.mesh.primitive_cylinder_add(
        vertices=vertices,
        radius=radius,
        depth=total,
        location=center,
        rotation=rot,
    )
    return register(bpy.context.active_object, name, mat, bevel)


def add_torus(name, major_radius, minor_radius, z_center, mat, major_segments=24, minor_segments=8):
    bpy.ops.mesh.primitive_torus_add(
        major_radius=major_radius,
        minor_radius=minor_radius,
        major_segments=major_segments,
        minor_segments=minor_segments,
        location=(0.0, 0.0, z_center),
    )
    return register(bpy.context.active_object, name, mat)


def add_uv_sphere(name, radius, z_center, mat, segments=16, rings=10, scale=(1.0, 1.0, 1.0)):
    bpy.ops.mesh.primitive_uv_sphere_add(
        segments=segments,
        ring_count=rings,
        radius=radius,
        location=(0.0, 0.0, z_center),
    )
    obj = bpy.context.active_object
    obj.scale = scale
    return register(obj, name, mat, bevel=0.0)


def build_dummy():
    # 材质：暖棕主体木、深色底座、浅色头/手臂、麻绳、红漆靶心、深色圆钉
    wood_body = make_material("Dummy_WoodBody", (0.36, 0.21, 0.11), roughness=0.72)
    wood_dark = make_material("Dummy_WoodDark", (0.16, 0.085, 0.045), roughness=0.8)
    wood_light = make_material("Dummy_WoodLight", (0.62, 0.43, 0.24), roughness=0.68)
    rope = make_material("Dummy_Rope", (0.72, 0.60, 0.38), roughness=0.95)
    red = make_material("Dummy_TargetRed", (0.55, 0.07, 0.055), roughness=0.7)
    iron = make_material("Dummy_Iron", (0.10, 0.10, 0.11), roughness=0.45, metallic=0.85)

    # 1) 底座：两层圆木盘（深色底盘 + 主体色上座）
    add_cylinder_xz("Base_Bottom", 0.34, 0.06, 0.03, wood_dark, vertices=20, bevel=0.012)
    add_cylinder_xz("Base_Top", 0.23, 0.07, 0.085, wood_body, vertices=20, bevel=0.012)

    # 2) 主体圆木：下粗上细的锥形圆柱，从 z=0.12 到 z=1.48（高 1.36m）
    add_tapered_trunk("Trunk", 0.15, 0.12, 1.36, 0.80, wood_body, vertices=16, bevel=0.018)

    # 底座上的 4 颗铁钉（装饰）
    for i, (angle_deg, dist) in enumerate(((45, 0.27), (135, 0.27), (225, 0.27), (315, 0.27))):
        a = math.radians(angle_deg)
        bpy.ops.mesh.primitive_cylinder_add(
            vertices=8,
            radius=0.022,
            depth=0.022,
            location=(math.cos(a) * dist, math.sin(a) * dist, 0.066),
        )
        register(bpy.context.active_object, f"BaseBolt_{i}", iron, bevel=0.004)

    # 3) 手臂：左右两根斜向前方的圆木桩，attach 在躯干轴线上（z=1.18）
    add_peg("Arm_L", (0.0, 0.0, 1.18), (-0.78, 0.62, 0.0), 0.48, 0.055, wood_light, embed=0.10)
    add_peg("Arm_R", (0.0, 0.0, 1.18), (0.78, 0.62, 0.0), 0.48, 0.055, wood_light, embed=0.10)

    # 4) 下方前伸的“腿桩”：略向前下方伸出（z=0.56）
    add_peg("LegPeg", (0.0, 0.0, 0.56), (0.0, 0.97, -0.24), 0.50, 0.060, wood_light, embed=0.10)

    # 5) 头部：较浅的圆木 + 顶部圆钉帽 + 深色小木球顶饰
    bpy.ops.mesh.primitive_cylinder_add(vertices=16, radius=0.135, depth=0.22, location=(0.0, 0.0, 1.59))
    register(bpy.context.active_object, "Head", wood_light, bevel=0.028, bevel_segments=3)
    add_uv_sphere("HeadCap", 0.052, 1.715, wood_dark, segments=14, rings=8, scale=(1.0, 1.0, 0.75))

    # 6) 麻绳缠绕：腰部和颈部各一圈（torus 紧贴躯干外圆）
    add_torus("Rope_Waist", 0.147, 0.017, 0.70, rope)
    add_torus("Rope_NeckLow", 0.130, 0.017, 1.445, rope)
    add_torus("Rope_NeckHigh", 0.133, 0.016, 1.478, rope)

    # 7) 头部红色布带（一圈 torus，像绑带）
    add_torus("HeadBand", 0.138, 0.014, 1.650, red, major_segments=24, minor_segments=8)

    # 8) 胸口靶心：红-米白-红 三层圆片，贴在躯干正面 (+Y)
    def add_target_disc(name, radius, depth, y_center, mat):
        bpy.ops.mesh.primitive_cylinder_add(
            vertices=20,
            radius=radius,
            depth=depth,
            location=(0.0, y_center, 1.04),
            rotation=(math.radians(-90.0), 0.0, 0.0),  # 圆柱轴向从 +Z 转到 +Y
        )
        return register(bpy.context.active_object, name, mat, bevel=0.004)

    add_target_disc("Target_Outer", 0.088, 0.020, 0.132, red)
    add_target_disc("Target_Mid", 0.056, 0.014, 0.139, rope)
    add_target_disc("Target_Bull", 0.026, 0.016, 0.144, red)

    # 9) 肩膀/躯干上的两颗装饰铁钉
    for i, (x, y, z) in enumerate(((0.0, 0.128, 1.32), (0.0, 0.132, 0.86))):
        bpy.ops.mesh.primitive_uv_sphere_add(segments=10, ring_count=6, radius=0.018, location=(x, y, z))
        register(bpy.context.active_object, f"Stud_{i}", iron)


def join_and_finalize():
    bpy.ops.object.select_all(action="DESELECT")
    for obj in PARTS:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = PARTS[0]
    bpy.ops.object.join()
    dummy = bpy.context.active_object
    dummy.name = "SM_TrainingDummy"
    dummy.data.name = "SM_TrainingDummy"

    # 原点挪到世界原点（脚底）
    bpy.context.scene.cursor.location = (0.0, 0.0, 0.0)
    bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    # 本脚本建模时木桩正面朝 Blender +Y；FBX 导入 UE 后 Blender +Y 会变成 UE -Y，
    # 而 AMyDummyTarget 用 Actor 的 +X 作为“正面”（SpawnRotation 让 +X 指向玩家）。
    # 所以导出前绕 Z 轴转 -90°，把正面转到 Blender +X：Blender +X → UE +X。
    dummy.rotation_euler = (0.0, 0.0, math.radians(-90.0))
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=False)

    # 法线统一朝外
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")

    # 平滑着色：所有圆柱都带倒角，平滑后侧面圆润、端面不会发花
    bpy.ops.object.shade_smooth()
    return dummy


def export(dummy):
    bpy.ops.object.select_all(action="DESELECT")
    dummy.select_set(True)
    bpy.context.view_layer.objects.active = dummy

    bpy.ops.export_scene.fbx(
        filepath=FBX_PATH,
        use_selection=True,
        object_types={"MESH"},
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        use_space_transform=True,
        bake_space_transform=True,
        axis_forward="-Y",
        axis_up="Z",
        mesh_smooth_type="FACE",
        use_tspace=True,
        use_mesh_modifiers=True,
        add_leaf_bones=False,
        bake_anim=False,
        path_mode="AUTO",
        embed_textures=False,
    )


def save_blend(dummy):
    bpy.ops.wm.save_as_mainfile(filepath=BLEND_PATH)


def render_preview(dummy):
    """在导出并保存之后，临时搭相机/灯光渲染一张预览图（不会写回 .blend / .fbx）。"""
    try:
        scene = bpy.context.scene
        scene.render.engine = "BLENDER_EEVEE"
        scene.render.resolution_x = 800
        scene.render.resolution_y = 800
        scene.render.film_transparent = False
        scene.render.image_settings.file_format = "PNG"

        # 世界背景：浅灰
        world = bpy.data.worlds.new("PreviewWorld")
        world.use_nodes = True
        bg = world.node_tree.nodes.get("Background")
        if bg:
            bg.inputs[0].default_value = (0.72, 0.74, 0.78, 1.0)
            bg.inputs[1].default_value = 1.0
        scene.world = world

        # 地面
        bpy.ops.mesh.primitive_plane_add(size=8.0, location=(0.0, 0.0, -0.001))
        ground = bpy.context.active_object
        ground.name = "PreviewGround"
        ground_mat = make_material("PreviewGroundMat", (0.42, 0.43, 0.45), roughness=0.95)
        ground.data.materials.append(ground_mat)

        # 相机：木桩正面已转到 +X，从前右上方看过去
        cam_data = bpy.data.cameras.new("PreviewCam")
        cam = bpy.data.objects.new("PreviewCam", cam_data)
        scene.collection.objects.link(cam)
        cam.location = (3.25, -2.35, 1.75)
        target = Vector((0.0, 0.05, 0.92))
        cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
        cam_data.lens = 60.0
        scene.camera = cam

        # 三点光
        def add_area(name, loc, energy, size, color=(1.0, 1.0, 1.0)):
            data = bpy.data.lights.new(name, "AREA")
            data.energy = energy
            data.size = size
            data.color = color
            obj = bpy.data.objects.new(name, data)
            scene.collection.objects.link(obj)
            obj.location = loc
            obj.rotation_euler = (target - obj.location).to_track_quat("-Z", "Y").to_euler()
            return obj

        add_area("Key", (2.6, 3.2, 3.2), 420.0, 2.6, (1.0, 0.95, 0.88))
        add_area("Fill", (-3.2, 1.8, 1.8), 160.0, 3.0, (0.82, 0.9, 1.0))
        add_area("Rim", (-0.8, -2.8, 2.6), 260.0, 2.2, (1.0, 0.88, 0.78))

        scene.render.filepath = PREVIEW_PATH
        bpy.ops.render.render(write_still=True)
        print("PREVIEW_OK", PREVIEW_PATH)
    except Exception as exc:  # 预览失败不影响 FBX / blend
        print("PREVIEW_FAILED", repr(exc))


def main():
    reset_scene()
    build_dummy()
    dummy = join_and_finalize()

    # 输出尺寸自检
    xs = [v.co.x for v in dummy.data.vertices]
    ys = [v.co.y for v in dummy.data.vertices]
    zs = [v.co.z for v in dummy.data.vertices]
    print("DUMMY_BOUNDS_MIN", round(min(xs), 3), round(min(ys), 3), round(min(zs), 3))
    print("DUMMY_BOUNDS_MAX", round(max(xs), 3), round(max(ys), 3), round(max(zs), 3))
    print("DUMMY_VERTS", len(dummy.data.vertices), "POLYS", len(dummy.data.polygons),
          "MATS", [m.name for m in dummy.data.materials])

    export(dummy)
    save_blend(dummy)
    render_preview(dummy)
    print("FBX_OK", FBX_PATH, os.path.getsize(FBX_PATH))
    print("BLEND_OK", BLEND_PATH, os.path.getsize(BLEND_PATH))


if __name__ == "__main__":
    main()
