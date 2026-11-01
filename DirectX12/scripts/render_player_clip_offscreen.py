"""Render Player MSKN poses in Blender without opening the game window."""

import argparse
import math
import struct
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import adjust_player_sword_grip
import analyze_dual_sword_retarget
import import_mixamo
import make_player_run_hybrid


TIMES = (0.10, 0.50, 1.00, 1.50)


def material(name, color):
    result = bpy.data.materials.new(name)
    result.diffuse_color = (*color, 1.0)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--skeleton", type=Path, required=True)
    parser.add_argument("--old", type=Path, required=True)
    parser.add_argument("--new", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--times", nargs=4, type=float, default=TIMES)
    parser.add_argument("--sequence", action="store_true")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    data, vertex_offset, index_offset, _, slot_bones, submeshes = adjust_player_sword_grip.load(args.skeleton)
    bones = import_mixamo.read_skeleton(args.skeleton)
    old_tracks, old_duration = make_player_run_hybrid.read_clip(args.old)
    new_tracks, new_duration = make_player_run_hybrid.read_clip(args.new)
    if not args.sequence and any(time < 0 or time > min(old_duration, new_duration) for time in args.times):
        raise ValueError("Comparison time is outside one of the clips")
    vertex_count = adjust_player_sword_grip.HEADER.unpack_from(data)[2]
    index_count = adjust_player_sword_grip.HEADER.unpack_from(data)[3]
    slot_offset = index_offset + index_count * 4 + len(bones) * adjust_player_sword_grip.BONE.size
    offsets = []
    for index, bone_index in enumerate(slot_bones):
        values = adjust_player_sword_grip.SLOT.unpack_from(
            data, slot_offset + index * adjust_player_sword_grip.SLOT.size)[1:]
        offsets.append(Matrix(tuple(values[row * 4:(row + 1) * 4] for row in range(4))).transposed())
        if bone_index < 0 or bone_index >= len(bones):
            raise ValueError("Invalid skin slot bone")

    vertices = []
    for index in range(vertex_count):
        base = vertex_offset + index * adjust_player_sword_grip.VERTEX_SIZE
        position = Vector(struct.unpack_from("<3f", data, base))
        slot_indices = struct.unpack_from("<4H", data, base + 32)
        weights = struct.unpack_from("<4f", data, base + 40)
        if abs(sum(weights) - 1.0) > 0.001:
            raise ValueError(f"Vertex {index} weights do not sum to one")
        vertices.append((position, tuple((slot, weight) for slot, weight in zip(slot_indices, weights)
                                         if weight > 1e-6)))

    indices = struct.unpack_from(f"<{index_count}I", data, index_offset)
    faces = [tuple(indices[index:index + 3]) for index in range(0, index_count, 3)]
    materials = (material("body", (0.68, 0.70, 0.75)),
                 material("sword_left", (0.92, 0.25, 0.15)),
                 material("sword_right", (0.87, 0.90, 1.00)))
    polygon_materials = []
    for submesh_index, (_, count, _) in enumerate(submeshes):
        polygon_materials.extend([0 if submesh_index < len(submeshes) - 2 else submesh_index - len(submeshes) + 3]
                                 * (count // 3))
    if len(polygon_materials) != len(faces):
        raise ValueError("Submesh triangles do not cover the index buffer")

    def skin_points(tracks, time):
        worlds = analyze_dual_sword_retarget.target_worlds(bones, tracks, time)
        skin = [worlds[bone_index] @ offset for bone_index, offset in zip(slot_bones, offsets)]
        skinned = []
        for position, influences in vertices:
            result = Vector((0.0, 0.0, 0.0))
            for slot_index, weight in influences:
                result += (skin[slot_index] @ position) * weight
            skinned.append(result)
        return skinned

    actors = []
    for row, (label, tracks) in enumerate((("old", old_tracks), ("fullbody", new_tracks))):
        for column, time in enumerate((0.0,) if args.sequence else args.times):
            skinned = skin_points(tracks, time)
            print("POSE_BOUNDS", label, time,
                  "x", min(point.x for point in skinned), max(point.x for point in skinned),
                  "y", min(point.y for point in skinned), max(point.y for point in skinned))
            mesh = bpy.data.meshes.new(f"{label}_{time:.2f}")
            mesh.from_pydata(skinned, [], faces)
            mesh.update()
            for item in materials:
                mesh.materials.append(item)
            for polygon, material_index in zip(mesh.polygons, polygon_materials):
                polygon.material_index = material_index
            actor = bpy.data.objects.new(mesh.name, mesh)
            bpy.context.collection.objects.link(actor)
            actor.location = ((1.5 - column) * 3.2, (0.5 - row) * 3.2, 0.0)
            if args.sequence:
                actor.location = ((0.5 - row) * 2.6, 0.0, 0.0)
            text_data = bpy.data.curves.new(f"label_{row}_{column}", "FONT")
            text_data.body = f"{label}  {time:.2f}s"
            text_data.size = 0.18
            text_data.materials.append(material(f"label_color_{row}_{column}", (0.9, 0.9, 0.9)))
            text_object = bpy.data.objects.new(text_data.name, text_data)
            bpy.context.collection.objects.link(text_object)
            text_object.rotation_euler = (0.0, math.pi, 0.0)
            text_object.location = (actor.location.x + 0.8, actor.location.y - 0.35, -2.0)
            actors.append((mesh, tracks, text_data, label))

    camera_data = bpy.data.cameras.new("comparison_camera")
    camera = bpy.data.objects.new("comparison_camera", camera_data)
    bpy.context.collection.objects.link(camera)
    camera.location = (0.0, 0.8, -20.0)
    camera.rotation_euler = (0.0, math.pi, 0.0)
    camera_data.type = "ORTHO"
    camera_data.ortho_scale = 14.0
    if args.sequence:
        camera_data.ortho_scale = 5.2
    bpy.context.scene.camera = camera
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.render.resolution_x = 2000
    scene.render.resolution_y = 1100
    scene.render.resolution_percentage = 100
    if args.sequence:
        scene.render.resolution_x = 960
        scene.render.resolution_y = 540
    scene.display.shading.color_type = "MATERIAL"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.show_shadows = False
    scene.world.color = (0.04, 0.05, 0.07)
    scene.render.image_settings.file_format = "PNG"
    if args.sequence:
        args.output.mkdir(parents=True, exist_ok=True)
        frame_count = round(new_duration * 30)
        for frame in range(frame_count):
            time = frame / 30.0
            for mesh, tracks, text_data, label in actors:
                for vertex, position in zip(mesh.vertices, skin_points(tracks, time)):
                    vertex.co = position
                mesh.update()
                text_data.body = f"{label}  {time:.2f}s"
            scene.render.filepath = str((args.output / f"{frame:04d}.png").resolve())
            bpy.ops.render.render(write_still=True)
        print("PLAYER_SEQUENCE_WROTE", args.output, "frames", frame_count, "fps", 30)
    else:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        scene.render.filepath = str(args.output.resolve())
        bpy.ops.render.render(write_still=True)
        print("PLAYER_RENDER_WROTE", args.output, "top=old bottom=fullbody", "times", args.times)


if __name__ == "__main__":
    main()
