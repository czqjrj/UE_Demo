"""
在 Blender 中程序化生成敌人子弹 SM_EnemyProjectile，并导出 FBX 供 UE 4.27 导入。

用法（Blender 5.2 无界面运行）：
    blender.exe --background --factory-startup --python make_enemy_projectile.py

输出（脚本所在目录）：
    - SM_EnemyProjectile.fbx  给 UE 导入的模型（单位：米，导出后 UE 中为厘米）
    - EnemyProjectile.blend   可继续手工编辑的 Blender 源文件
    - projectile_preview.png  预览渲染图（失败不影响导出）

坐标约定：飞行方向（弹头）朝 Blender +X；原点在弹体中心 (0,0,0)。
FBX 用 axis_forward="-Y", axis_up="Z" 导出后 Blender +X → UE +X，
而 AMyEnemyProjectile 生成时 Actor 朝向就是飞行方向（Actor +X 指向飞行方向）。
"""

import math
import os

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
FBX_PATH = os.path.join(HERE, "SM_EnemyProjectile.fbx")
BLEND_PATH = os.path.join(HERE, "EnemyProjectile.blend")
PREVIEW_PATH = os.path.join(HERE, "projectile_preview.png")

PARTS = []


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_material(name, color, roughness=0.5, metallic=0.0, emission=None, emission_strength=0.0):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Base Color"].default_value = (*color, 1.0)
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = metallic
    if emission is not None:
        if "Emission Color" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = (*emission, 1.0)
        if "Emission Strength" in bsdf.inputs:
            bsdf.inputs["Emission Strength"].default_value = emission_strength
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


def add_cylinder_x(name, radius, x0, x1, mat, vertices=20, bevel=0.004):
    """沿 X 轴的圆柱，从 x0 到 x1。"""
    depth = abs(x1 - x0)
    center = (x0 + x1) * 0.5
    bpy.ops.mesh.primitive_cylinder_add(
        vertices=vertices,
        radius=radius,
        depth=depth,
        location=(center, 0.0, 0.0),
        rotation=(0.0, math.radians(90.0), 0.0),
    )
    return register(bpy.context.active_object, name, mat, bevel)


def add_cone_x(name, r_back, r_front, x_back, x_front, mat, vertices=20, bevel=0.0):
    """沿 X 轴的圆锥/圆台：x_back 处半径 r_back，x_front 处半径 r_front。"""
    length = abs(x_front - x_back)
    center = (x_back + x_front) * 0.5
    bpy.ops.mesh.primitive_cone_add(
        vertices=vertices,
        radius1=r_back,
        radius2=r_front,
        depth=length,
        location=(center, 0.0, 0.0),
        rotation=(0.0, math.radians(90.0), 0.0),
    )
    return register(bpy.context.active_object, name, mat, bevel)


def add_ring_x(name, major_radius, minor_radius, x_center, mat, major_segments=24, minor_segments=8):
    bpy.ops.mesh.primitive_torus_add(
        major_radius=major_radius,
        minor_radius=minor_radius,
        major_segments=major_segments,
        minor_segments=minor_segments,
        location=(x_center, 0.0, 0.0),
        rotation=(0.0, math.radians(90.0), 0.0),
    )
    return register(bpy.context.active_object, name, mat)


def add_uv_sphere(name, radius, location, mat, segments=18, rings=12, scale=(1.0, 1.0, 1.0)):
    bpy.ops.mesh.primitive_uv_sphere_add(
        segments=segments,
        ring_count=rings,
        radius=radius,
        location=location,
    )
    obj = bpy.context.active_object
    obj.scale = scale
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return register(obj, name, mat)


def make_fin(name, angle_deg, mat, thickness=0.010, profile=None):
    """
    一片后掠尾翼：截面为 XZ 平面内的梯形，绕 X 轴旋转 angle_deg 放置。
    profile 为 [(x, z), ...] 逆时针顺序的 4 个点（米）。
    """
    if profile is None:
        profile = [(-0.138, 0.038), (-0.030, 0.038), (-0.050, 0.092), (-0.108, 0.092)]
    a = math.radians(angle_deg)
    ca, sa = math.cos(a), math.sin(a)
    half_t = thickness * 0.5

    def rot_x(x, y, z):
        # 绕 X 轴旋转：y' = y cos a - z sin a, z' = y sin a + z cos a
        return (x, y * ca - z * sa, y * sa + z * ca)

    verts = []
    for y in (-half_t, half_t):
        for (x, z) in profile:
            verts.append(rot_x(x, y, z))
    # 顶点索引：[0..3] y=-t 侧，[4..7] y=+t 侧
    faces = [
        (0, 1, 2, 3),  # -t 侧面
        (4, 7, 6, 5),  # +t 侧面
        (0, 4, 5, 1),  # 底边
        (1, 5, 6, 2),  # 前边
        (2, 6, 7, 3),  # 顶边
        (3, 7, 4, 0),  # 后边
    ]
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    return register(obj, name, mat, bevel=0.0022, bevel_segments=2)


def build_projectile():
    # 材质：深铁弹体、黄铜箍环、赤红尾翼、橙红发光弹头/尾焰
    body = make_material("Bullet_Body", (0.065, 0.075, 0.095), roughness=0.38, metallic=0.85)
    trim = make_material("Bullet_Trim", (0.62, 0.40, 0.10), roughness=0.32, metallic=0.92)
    fin = make_material("Bullet_Fin", (0.42, 0.03, 0.03), roughness=0.50, metallic=0.25)
    glow = make_material(
        "Bullet_Glow", (0.95, 0.25, 0.05), roughness=0.4, metallic=0.0,
        emission=(1.0, 0.22, 0.04), emission_strength=6.0,
    )

    # 1) 弹体圆柱：半径 5cm，从 x=-9cm 到 +3cm
    add_cylinder_x("Body", 0.050, -0.09, 0.03, body, vertices=20, bevel=0.004)

    # 2) 弹头：发光圆锥，底半径 5cm（x=+3cm）收到尖端（x=+15cm）
    add_cone_x("Nose", 0.050, 0.0, 0.03, 0.15, glow, vertices=20, bevel=0.003)

    # 3) 尾部喷口：从 x=-9cm 处半径 5cm 收到 x=-15cm 处半径 2.6cm
    add_cone_x("Tail", 0.050, 0.026, -0.09, -0.15, body, vertices=20, bevel=0.003)

    # 4) 黄铜箍环：弹头根部和弹体尾部各一圈
    add_ring_x("Band_Front", 0.0535, 0.0085, 0.018, trim)
    add_ring_x("Band_Back", 0.0535, 0.0085, -0.078, trim)

    # 5) 尾焰光球：从喷口后方露出一截
    add_uv_sphere("Exhaust", 0.024, (-0.162, 0.0, 0.0), glow, scale=(1.2, 1.0, 1.0))

    # 6) 4 片后掠尾翼：绕 X 轴 0/90/180/270° 均布
    for i, ang in enumerate((0.0, 90.0, 180.0, 270.0)):
        make_fin(f"Fin_{i}", ang, fin)


def join_and_finalize():
    bpy.ops.object.select_all(action="DESELECT")
    for obj in PARTS:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = PARTS[0]
    bpy.ops.object.join()
    proj = bpy.context.active_object
    proj.name = "SM_EnemyProjectile"
    proj.data.name = "SM_EnemyProjectile"

    # 原点放回世界原点（弹体中心）
    bpy.context.scene.cursor.location = (0.0, 0.0, 0.0)
    bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    # 法线统一朝外
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")

    # 按角度平滑：圆柱侧面圆润，端面/尾翼棱边保持锐利
    try:
        bpy.ops.object.shade_smooth_by_angle(angle=math.radians(35.0))
    except Exception as exc:
        print("SHADE_BY_ANGLE_FAILED", repr(exc))
        bpy.ops.object.shade_smooth()
    return proj


def export(proj):
    bpy.ops.object.select_all(action="DESELECT")
    proj.select_set(True)
    bpy.context.view_layer.objects.active = proj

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


def render_preview(proj):
    """临时搭相机/灯光渲染预览图（在导出和保存 .blend 之后执行，不写回源文件）。"""
    try:
        scene = bpy.context.scene
        scene.render.engine = "BLENDER_EEVEE"
        scene.render.resolution_x = 900
        scene.render.resolution_y = 600
        scene.render.film_transparent = False
        scene.render.image_settings.file_format = "PNG"

        world = bpy.data.worlds.new("PreviewWorld")
        world.use_nodes = True
        bg = world.node_tree.nodes.get("Background")
        if bg:
            bg.inputs[0].default_value = (0.035, 0.04, 0.055, 1.0)
            bg.inputs[1].default_value = 1.0
        scene.world = world

        # 地面：深灰平面，接住阴影
        bpy.ops.mesh.primitive_plane_add(size=4.0, location=(0.0, 0.0, -0.20))
        ground = bpy.context.active_object
        ground.name = "PreviewGround"
        ground_mat = bpy.data.materials.new("PreviewGroundMat")
        ground_mat.use_nodes = True
        gb = next(n for n in ground_mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
        gb.inputs["Base Color"].default_value = (0.10, 0.11, 0.13, 1.0)
        gb.inputs["Roughness"].default_value = 0.9
        ground.data.materials.append(ground_mat)

        cam_data = bpy.data.cameras.new("PreviewCam")
        cam = bpy.data.objects.new("PreviewCam", cam_data)
        scene.collection.objects.link(cam)
        cam.location = (0.62, -0.78, 0.38)
        target = Vector((0.0, 0.0, -0.01))
        cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
        cam_data.lens = 60.0
        scene.camera = cam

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

        add_area("Key", (0.8, -0.6, 0.9), 110.0, 0.9, (1.0, 0.95, 0.88))
        add_area("Fill", (-0.9, -0.5, 0.4), 45.0, 1.0, (0.78, 0.86, 1.0))
        add_area("Rim", (-0.5, 0.9, 0.7), 90.0, 0.8, (1.0, 0.86, 0.74))

        scene.render.filepath = PREVIEW_PATH
        bpy.ops.render.render(write_still=True)
        print("PREVIEW_OK", PREVIEW_PATH)
    except Exception as exc:
        print("PREVIEW_FAILED", repr(exc))


def main():
    reset_scene()
    build_projectile()
    proj = join_and_finalize()

    xs = [v.co.x for v in proj.data.vertices]
    ys = [v.co.y for v in proj.data.vertices]
    zs = [v.co.z for v in proj.data.vertices]
    print("PROJ_BOUNDS_MIN", round(min(xs), 3), round(min(ys), 3), round(min(zs), 3))
    print("PROJ_BOUNDS_MAX", round(max(xs), 3), round(max(ys), 3), round(max(zs), 3))
    print("PROJ_VERTS", len(proj.data.vertices), "POLYS", len(proj.data.polygons),
          "MATS", [m.name for m in proj.data.materials])

    export(proj)
    bpy.ops.wm.save_as_mainfile(filepath=BLEND_PATH)
    render_preview(proj)
    print("FBX_OK", FBX_PATH, os.path.getsize(FBX_PATH))
    print("BLEND_OK", BLEND_PATH, os.path.getsize(BLEND_PATH))


if __name__ == "__main__":
    main()
