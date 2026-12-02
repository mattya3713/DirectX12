"""Offline V4 Mixamo dual-sword retarget. Run with Blender -b -P ... -- --help."""

import argparse
import math
import os
import struct
import sys
import tempfile
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import adjust_player_sword_grip as mesh
import import_dual_sword_pack as pack
import import_mixamo
import make_player_run_hybrid as mclp
import retarget_dual_sword_arms as arms
import retarget_player_world as world


SIDES = {"L": "Left", "R": "Right"}
# Measured on player.mskn: opposite handle vertices, tip, then two blade edges.
# Both signed width axes point towards the knuckles in the Player bind pose.
FIT_VERTICES = {"L": (62776, 62796, 62977, 62982, 63164),
                "R": (60904, 60928, 60859, 61543, 60788)}
DEFAULT_CALIBRATION = (Path(__file__).resolve().parents[2] /
                       ".ai-project/technical/imports/DualSwordAnimationV4/IP/"
                       "A_DualSwordAnimationV4_AttackCombo1_Stage1_IP.FBX")


def blade_frame(long_axis, edge):
    if min(long_axis.length, edge.length) < 1e-7:
        raise ValueError("Zero-length blade landmark")
    along = long_axis.normalized()
    width = edge - along * along.dot(edge)
    if width.length < edge.length * 0.1:
        raise ValueError("Ambiguous blade width")
    width.normalize()
    return Matrix((along, width, along.cross(width))).transposed()


def sword_points(path, markers):
    data, vo, io, bones, slots, submeshes = mesh.load(path)
    slot_base = io + mesh.HEADER.unpack_from(data)[3] * 4 + len(bones) * mesh.BONE.size
    result = {}
    cursor = 0
    for i, (_, count, _) in enumerate(submeshes):
        start = io + 4 * cursor
        cursor += count
        if i < len(submeshes) - 2:
            continue
        indices = set(struct.unpack_from(f"<{count}I", data, start))
        points = {}
        owners = set()
        for index in indices:
            base = vo + index * mesh.VERTEX_SIZE
            slot = struct.unpack_from("<H", data, base + 32)[0]
            weights = struct.unpack_from("<4f", data, base + 40)
            if slot >= len(slots) or any(abs(w - ref) > 1e-5 for w, ref in zip(weights, (1, 0, 0, 0))):
                raise ValueError("Expected a rigidly skinned Player sword")
            owners.add(bones[slots[slot]][0])
            values = mesh.SLOT.unpack_from(data, slot_base + slot * mesh.SLOT.size)[1:]
            offset = Matrix([values[j:j + 4] for j in (0, 4, 8, 12)]).transposed()
            points[index] = offset @ Vector(struct.unpack_from("<3f", data, base))
        if len(owners) != 1:
            raise ValueError("Sword spans multiple bones")
        owner = owners.pop()
        side = owner.removeprefix("player_Hand_")
        if side not in markers or not set(markers[side]) <= indices:
            raise ValueError(f"Player sword topology changed: {owner}")
        result[side] = [points[index] for index in markers[side]]
    if set(result) != set(SIDES):
        raise ValueError("Missing one of the Player swords")
    return result


def load_mixamo(path):
    # Restrict this profile to actual Mixamo-type input before any UE renaming.
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(path.resolve()))
    return import_mixamo.select_rig()


def calibrate(path, skeleton):
    rig, prefix, action = load_mixamo(path)
    bpy.context.scene.frame_set(round(action.frame_range[0]))
    basis = world.source_basis(rig, prefix)
    mesh_points = sword_points(skeleton, FIT_VERTICES)
    offsets = {}
    for side, label in SIDES.items():
        hand = rig.pose.bones[prefix + label + "Hand"]
        def joint(finger, n):
            return basis @ rig.pose.bones[hand.name + finger + str(n)].head
        centers = [sum((joint(finger, n) for n in range(1, 5)), Vector()) / 4
                   for finger in ("Index", "Pinky")]
        knuckles = (joint("Index", 1) + joint("Pinky", 1)) / 2 - basis @ hand.head
        source_blade = blade_frame(centers[0] - centers[1], knuckles)
        handle_a, handle_b, tip, edge_a, edge_b = mesh_points[side]
        target_blade = blade_frame(tip - (handle_a + handle_b) / 2, edge_a - edge_b)
        # Keep the handedness change on both sides of the hand rotation.
        hand_basis = basis @ hand.matrix.to_quaternion().to_matrix() @ basis.transposed()
        offsets[side] = (hand_basis.transposed() @ source_blade @ target_blade.transposed()).to_quaternion()
    return offsets


def convert(source, skeleton, name, offsets, work):
    rig, prefix, action = load_mixamo(source)
    bones = import_mixamo.read_skeleton(skeleton)
    base, _, _, duration = import_mixamo.build_clip(rig, prefix, action, bones, name + "_before", False, None)
    base_path = work / "before.mclp"
    base_path.write_bytes(base)
    tracks, _ = mclp.read_clip(base_path)
    pack.transfer(rig, prefix, action, bones, tracks)
    palm_only = arms.encode(tracks, duration, name, len(bones))
    hands = {s: next(i for i, b in enumerate(bones) if b["name"] == "player_Hand_" + s) for s in SIDES}
    basis = world.source_basis(rig, prefix)
    first, last = map(round, action.frame_range)
    for index, frame in enumerate(range(first, last + 1)):
        bpy.context.scene.frame_set(frame)
        if math.degrees(rig.matrix_world.to_quaternion().angle) > 0.1:
            raise ValueError("Expected an in-place V4 armature without object rotation")
        target = arms.build_worlds(bones, tracks, index)
        for side, index_hand in hands.items():
            pose = rig.pose.bones[prefix + SIDES[side] + "Hand"].matrix
            rotation = (basis @ pose.to_quaternion().to_matrix() @ basis.transposed()).to_quaternion()
            arms.set_world_rotation(bones, tracks, index, target, index_hand, rotation @ offsets[side])
    return arms.encode(tracks, duration, name, len(bones)), palm_only


def save_new(path, data):
    """Allow a byte-identical rerun while protecting different assets."""
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.is_file() and path.read_bytes() == data:
        return
    temp = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, suffix=".tmp", delete=False) as out:
            temp = Path(out.name)
            out.write(data)
        try:
            if os.name == "nt":
                temp.rename(path)  # Windows fails atomically if the destination exists.
            else:
                os.link(temp, path)
        except FileExistsError:
            if path.read_bytes() != data:
                raise FileExistsError(f"Different asset already exists: {path}") from None
    finally:
        if temp is not None:
            temp.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--skeleton", type=Path, required=True)
    parser.add_argument("--calibration-fbx", type=Path, default=DEFAULT_CALIBRATION)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--head-clearance", action="store_true",
                        help="Fit the arm position before writing the clip and check the head surface")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    name = args.output.stem.removeprefix("player__")
    if args.output.name != f"player__{name}.mclp" or not name.isascii() or not name.isidentifier():
        parser.error("Expected player__<ASCII_clip_name>.mclp")
    offsets = calibrate(args.calibration_fbx, args.skeleton)
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        data, _ = convert(args.fbx, args.skeleton, name, offsets, work)
        if args.head_clearance:
            import fit_mixamo_sword_clearance as clearance
            staged = work / "clearance.mclp"
            staged.write_bytes(data)
            bones = import_mixamo.read_skeleton(args.skeleton)
            data, _ = clearance.fit(args.skeleton, bones, staged, name)
            staged.write_bytes(data)
            audit = clearance.check_mesh(args.skeleton, bones, staged)
            if any(audit["hits"].values()):
                raise ValueError(f"Remaining head contact: {audit}")
    save_new(args.output, data)
    print("MIXAMO_SWORDS", args.output)


if __name__ == "__main__":
    main()
