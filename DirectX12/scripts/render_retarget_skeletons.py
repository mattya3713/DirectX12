"""Render source, old Player and retargeted Player joint paths without a GUI."""

import argparse
import sys
from pathlib import Path

import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import analyze_dual_sword_retarget
import import_mixamo
import make_player_run_hybrid


WIDTH = 1600
HEIGHT = 900
TIMES = (0.10, 0.50, 1.00, 1.50)
EDGES = (
    ("hip", "spine"), ("spine", "spine1"), ("spine1", "chest"),
    ("chest", "neck"), ("neck", "head"),
    ("chest", "shoulder_l"), ("shoulder_l", "upper_l"),
    ("upper_l", "elbow_l"), ("elbow_l", "wrist_l"),
    ("chest", "shoulder_r"), ("shoulder_r", "upper_r"),
    ("upper_r", "elbow_r"), ("elbow_r", "wrist_r"),
    ("hip", "upperleg_l"), ("upperleg_l", "knee_l"),
    ("knee_l", "ankle_l"), ("ankle_l", "toe_l"),
    ("hip", "upperleg_r"), ("upperleg_r", "knee_r"),
    ("knee_r", "ankle_r"), ("ankle_r", "toe_r"),
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--skeleton", type=Path, required=True)
    parser.add_argument("--old", type=Path, required=True)
    parser.add_argument("--new", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    armature, prefix, action = import_mixamo.load_source_rig(args.fbx)
    bones = import_mixamo.read_skeleton(args.skeleton)
    names = {bone["name"]: index for index, bone in enumerate(bones)}
    old_tracks, old_duration = make_player_run_hybrid.read_clip(args.old)
    new_tracks, new_duration = make_player_run_hybrid.read_clip(args.new)
    if abs(old_duration - new_duration) > 0.001:
        raise ValueError("Clip durations differ")
    source_rest = armature.data.bones
    vertical = (source_rest[prefix + "Head"].matrix_local.translation
                - source_rest[prefix + "Hips"].matrix_local.translation)
    source_axis = import_mixamo.AXIS_Y_UP if vertical.y > abs(vertical.z) else import_mixamo.AXIS_Z_UP
    target_rest = analyze_dual_sword_retarget.target_worlds(bones, {}, 0.0)
    hip_index = names["player_Wast"]
    scale = (target_rest[hip_index].translation.y /
             (source_axis @ source_rest[prefix + "Hips"].matrix_local.translation).y)
    first = round(action.frame_range[0])
    fps = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base

    background = (0.055, 0.065, 0.085, 1.0)
    pixels = list(background) * (WIDTH * HEIGHT)

    def dot(x, y, color, radius=2):
        for dy in range(-radius, radius + 1):
            for dx in range(-radius, radius + 1):
                if dx * dx + dy * dy > radius * radius:
                    continue
                xx, yy = x + dx, y + dy
                if 0 <= xx < WIDTH and 0 <= yy < HEIGHT:
                    index = (yy * WIDTH + xx) * 4
                    pixels[index:index + 4] = (*color, 1.0)

    def line(a, b, color, radius=1):
        steps = max(abs(b[0] - a[0]), abs(b[1] - a[1]), 1)
        for step in range(steps + 1):
            amount = step / steps
            dot(round(a[0] + (b[0] - a[0]) * amount),
                round(a[1] + (b[1] - a[1]) * amount), color, radius)

    for column, time in enumerate(TIMES):
        whole, fraction = divmod(first + time * fps, 1.0)
        bpy.context.scene.frame_set(int(whole), subframe=fraction)
        pose = armature.pose.bones
        source_hip = pose[prefix + "Hips"].matrix.translation
        source = {}
        for key, (_, source_name) in analyze_dual_sword_retarget.JOINTS.items():
            offset = source_axis @ (pose[prefix + source_name].matrix.translation - source_hip)
            source[key] = offset * scale

        def player_positions(tracks):
            worlds = analyze_dual_sword_retarget.target_worlds(bones, tracks, time)
            hip = worlds[hip_index].translation
            return {key: worlds[names[target_name]].translation - hip
                    for key, (target_name, _) in analyze_dual_sword_retarget.JOINTS.items()}

        old = player_positions(old_tracks)
        new = player_positions(new_tracks)
        for row in range(2):
            center_x = column * 400 + 200
            center_y = 675 if row == 0 else 225
            line((center_x - 185, center_y - 170), (center_x + 185, center_y - 170),
                 (0.18, 0.20, 0.24), 0)
            line((center_x, center_y - 190), (center_x, center_y + 180),
                 (0.14, 0.16, 0.20), 0)
            for positions, color, radius in (
                (old, (0.98, 0.30, 0.32), 2),
                (new, (0.23, 0.95, 0.51), 1),
                (source, (0.90, 0.92, 1.00), 0),
            ):
                def projected(key):
                    value = positions[key]
                    horizontal = value.x if row == 0 else value.z
                    return (round(center_x + horizontal * 160),
                            round(center_y + value.y * 160))
                for start, end in EDGES:
                    line(projected(start), projected(end), color, radius)
                for key in ("head", "chest", "hip", "wrist_l", "wrist_r",
                            "knee_l", "knee_r", "ankle_l", "ankle_r"):
                    x, y = projected(key)
                    dot(x, y, color, radius + 2)

    image = bpy.data.images.new("retarget_skeletons", width=WIDTH, height=HEIGHT, alpha=True)
    image.pixels.foreach_set(pixels)
    image.file_format = "PNG"
    args.output.parent.mkdir(parents=True, exist_ok=True)
    image.filepath_raw = str(args.output.resolve())
    image.save()
    print("SKELETON_RENDER_WROTE", args.output, "top=front bottom=side",
          "columns=0.10s,0.50s,1.00s,1.50s",
          "white=source red=old green=new")


if __name__ == "__main__":
    main()
