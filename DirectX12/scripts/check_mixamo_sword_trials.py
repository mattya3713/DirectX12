"""Rebuild and measure two Player sword trials from the local purchased Mixamo pack."""

import argparse
import csv
import hashlib
import json
import math
import sys
import tempfile
import zipfile
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import analyze_dual_sword_retarget as fk
import import_mixamo
import make_player_run_hybrid as mclp
import retarget_mixamo_swords as bake
import fit_mixamo_sword_clearance as clearance


PROJECT = Path(__file__).resolve().parents[1]
TRIALS = ("AttackCombo1_Stage1_IP", "AttackCombo2_Stage1_IP")
# Pommel, physical tip and opposite edges of a second blade cross section.
AUDIT_VERTICES = {"L": (62743, 62977, 62938, 63120),
                  "R": (60865, 60859, 61506, 60750)}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def angle(a, b):
    return math.degrees(math.atan2(a.cross(b).length, a.dot(b)))


def expected(source, prefix, side, axis):
    # Independent finger pair. Neither Middle nor Ring was fitted in calibration.
    hand = source.pose.bones[prefix + bake.SIDES[side] + "Hand"]
    loops = [[axis @ source.pose.bones[hand.name + finger + str(i)].head for i in range(1, 5)]
             for finger in ("Middle", "Ring")]
    middle, ring = [sum(loop, Vector()) / len(loop) for loop in loops]
    along = (middle - ring).normalized()
    knuckles = (loops[0][0] + loops[1][0]) / 2 - axis @ hand.head
    width = (knuckles - along * along.dot(knuckles)).normalized()
    return along, width, (middle + ring) / 2, axis @ hand.head


def measured(matrix, points):
    pommel, tip, edge_a, edge_b = [matrix @ point for point in points]
    along = (tip - pommel).normalized()
    width = edge_a - edge_b
    width = (width - along * along.dot(width)).normalized()
    return along, width, tip


def vector_fields(row, label, value):
    for component, coordinate in zip("xyz", value):
        row[label + "_" + component] = round(coordinate, 7)


def measure(source_path, skeleton, paths):
    rig, prefix, action = bake.load_mixamo(source_path)
    # These two Mixamo assets are Z-up in Blender. Check the named anatomy and
    # use the source points directly, independent of the converter's rotation map.
    axis = Matrix(((1, 0, 0), (0, 0, 1), (0, 1, 0)))
    src_bones = rig.data.bones
    hip_name = prefix + "Hips"
    if (src_bones[prefix + "Head"].head_local - src_bones[hip_name].head_local).z <= 0:
        raise ValueError("Expected V4 Z-up skeleton")
    bones = import_mixamo.read_skeleton(skeleton)
    names = {b["name"]: i for i, b in enumerate(bones)}
    hip = names["player_Wast"]
    rest = fk.target_worlds(bones, {}, 0)
    scale = rest[hip].translation.y / src_bones[hip_name].head_local.z
    markers = bake.sword_points(skeleton, AUDIT_VERTICES)
    tracks = {}
    first, last = map(round, action.frame_range)
    fps = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base
    for version, path in paths.items():
        clip, duration = mclp.read_clip(path)
        if abs(duration - (last - first + 1) / fps) > 1e-5:
            raise ValueError("Clip duration differs from source")
        tracks[version] = clip
    rows = []
    for half_step in range(2 * (last - first) + 1):
        frame = first + half_step / 2
        bpy.context.scene.frame_set(int(frame), subframe=frame % 1)
        time = (frame - first) / fps
        target = {version: fk.target_worlds(bones, clip, time) for version, clip in tracks.items()}
        src_hip = axis @ rig.pose.bones[hip_name].head
        for side in bake.SIDES:
            ref_long, ref_edge, grip, wrist = expected(rig, prefix, side, axis)
            # Compare hip-relative tips in Player model units. Match weapon length
            # at the station closest to the target wrist along the pommel-tip line.
            pommel, tip, _, _ = markers[side]
            length = tip.dot((tip - pommel).normalized())
            ref_tip = (grip - src_hip) * scale + ref_long * length
            for version, matrices in target.items():
                hand = matrices[names["player_Hand_" + side]]
                actual, edge, tip_world = measured(hand, markers[side])
                tip_relative = tip_world - matrices[hip].translation
                edge_swung = actual.rotation_difference(ref_long) @ edge
                roll = math.degrees(math.atan2(ref_long.dot(ref_edge.cross(edge_swung)), ref_edge.dot(edge_swung)))
                row = dict(frame=frame, time_s=round(time, 8), side=side, version=version,
                           tip_deg=angle(actual, ref_long), edge_deg=angle(edge, ref_edge), roll_deg=roll,
                           tip_position_error=(tip_relative - ref_tip).length,
                           wrist_position_error=((wrist - src_hip) * scale -
                                                 (hand.translation - matrices[hip].translation)).length)
                for label, v in (("ref_tip", ref_tip), ("tip", tip_relative), ("ref_axis", ref_long),
                                 ("axis", actual), ("ref_edge", ref_edge), ("edge", edge)):
                    vector_fields(row, label, v)
                rows.append(row)
    return rows, dict(bones=len(src_bones), prefix=prefix, objects=[(o.name, o.type) for o in bpy.data.objects],
                      fps=fps, first=first, last=last, source_to_player_scale=scale)


def summary(rows):
    results = {}
    for side in bake.SIDES:
        results[side] = {}
        for mode in dict.fromkeys(r["version"] for r in rows):
            subset = [r for r in rows if r["side"] == side and r["version"] == mode]
            metrics = {}
            for field in ("tip_deg", "edge_deg", "roll_deg", "tip_position_error", "wrist_position_error"):
                values = np.abs([r[field] for r in subset])
                metrics[field] = dict(mean=float(np.mean(values)), p95=float(np.percentile(values, 95)),
                                      max=float(np.max(values)), worst_frame=subset[np.argmax(values)]["frame"])
            for label in ("ref_tip", "tip"):
                xyz = np.array([[r[label + "_" + c] for c in "xyz"] for r in subset])
                metrics[label + "_path_length"] = float(np.linalg.norm(np.diff(xyz, axis=0), axis=1).sum())
            results[side][mode] = metrics
    return results


def clearance_deltas(rows):
    result = {}
    for side in bake.SIDES:
        subsets = [[r for r in rows if r["side"] == side and r["version"] == version]
                   for version in ("v1", "after")]
        deltas = []
        for original, adjusted in zip(*subsets, strict=True):
            if original["frame"] != adjusted["frame"]:
                raise ValueError("Mismatched clearance sample times")
            def field(row, prefix):
                return Vector([row[prefix + "_" + c] for c in "xyz"])
            deltas.append((original["frame"], angle(field(original, "axis"), field(adjusted, "axis")),
                           angle(field(original, "edge"), field(adjusted, "edge")),
                           (field(original, "tip") - field(adjusted, "tip")).length))
        result[side] = dict(tip_angle_max=max(d[1] for d in deltas), edge_angle_max=max(d[2] for d in deltas),
                            key_orientation_max=max(max(d[1:3]) for d in deltas if d[0].is_integer()),
                            tip_displacement_max=max(d[3] for d in deltas))
    return result


def run(args, work):
    skeleton = PROJECT / "Data/Model/mmdl/mskin/player.mskn"
    outputs = [args.output]
    if args.runtime:
        runtime_folders = []
        for root in (PROJECT.parent, PROJECT):
            for config in ("Debug", "Release"):
                executable = root / "x64" / config / "DirectX12.exe"
                if executable.is_file():
                    model = executable.parent / "Data/Model/mmdl"
                    if (model / "mskin/player.mskn").read_bytes() != skeleton.read_bytes():
                        raise ValueError(f"Runtime Player differs from conversion skeleton: {executable}")
                    runtime_folders.append(model / "mstc")
                    print("RUNTIME", executable, "->", model / "mstc", flush=True)
        if not runtime_folders:
            raise FileNotFoundError("No x64 Debug or Release DirectX12.exe in the solution or project layout")
        outputs.extend(runtime_folders)
    report = dict(blender=bpy.app.version_string, skeleton_sha256=sha(skeleton.read_bytes()))
    artifacts = {}
    all_rows = []
    with zipfile.ZipFile(args.archive) as archive:
        for i, suffix in enumerate(TRIALS, start=1):
            v1_name = f"mixamo_v4_blade_combo{i}_stage1_trial_v1"
            name = v1_name[:-1] + "2" if args.head_clearance else v1_name
            member = f"DualSwordAnimationV4/IP/A_DualSwordAnimationV4_{suffix}.FBX"
            source = work / Path(member).name
            source.write_bytes(archive.read(member))
            if i == 1:
                offsets = bake.calibrate(source, skeleton)
                report.update(calibration_sha256=sha(source.read_bytes()), calibration_frame=1,
                              offsets_wxyz={side: list(q) for side, q in offsets.items()}, trials={})
            data, palm = bake.convert(source, skeleton, v1_name, offsets, work)
            paths = {key: work / (key + ".mclp") for key in ("before", "palm", "after")}
            paths["palm"].write_bytes(palm)
            if args.head_clearance:
                paths["v1"] = work / "v1.mclp"
                paths["v1"].write_bytes(data)
                bones = import_mixamo.read_skeleton(skeleton)
                data, changes = clearance.fit(skeleton, bones, paths["v1"], name)
            paths["after"].write_bytes(data)
            rows, metadata = measure(source, skeleton, paths)
            for row in rows:
                row["clip"] = name
            all_rows.extend(rows)
            report["trials"][name] = dict(source=member, sha256=sha(source.read_bytes()), rig=metadata,
                                          clip_sha256=sha(data), errors=summary(rows))
            if args.head_clearance:
                audit = clearance.check_mesh(skeleton, bones, paths["after"])
                if any(audit["hits"].values()):
                    raise ValueError(f"Remaining head contact: {name} {audit}")
                trial = report["trials"][name]
                trial.update(v1_sha256=sha(paths["v1"].read_bytes()), adjusted_keys=changes, head_audit=audit)
                delta = clearance_deltas(rows)
                if any(d["key_orientation_max"] > .01 or max(d["tip_angle_max"], d["edge_angle_max"]) > 1
                       for d in delta.values()):
                    raise ValueError(f"Clearance changed blade orientation: {name} {delta}")
                artifacts[args.evidence / f"{name}_delta.json"] = (json.dumps(delta, indent=2) + "\n").encode()
                print("HEAD_CLEARANCE", name, audit, changes, flush=True)
            for folder in outputs:
                artifacts[folder / f"player__{name}.mclp"] = data
            if not args.head_clearance:
                artifacts[args.evidence / f"player__{name}_before.mclp"] = paths["before"].read_bytes()
    # Preflight every destination before publishing either clip.
    for path, data in artifacts.items():
        if path.exists() and path.read_bytes() != data:
            raise FileExistsError(path)
    csv_path = work / "trajectory.csv"
    with csv_path.open("w", encoding="utf-8", newline="") as out:
        writer = csv.DictWriter(out, fieldnames=list(all_rows[0]))
        writer.writeheader()
        writer.writerows(all_rows)
    args.evidence.mkdir(parents=True, exist_ok=True)
    bake.save_new(args.evidence / "trajectory.csv", csv_path.read_bytes())
    bake.save_new(args.evidence / "report.json", (json.dumps(report, indent=2) + "\n").encode())
    # Proxy agreement criterion for this trial, including inter-key samples.
    for name, trial in report["trials"].items():
        for side, modes in trial["errors"].items():
            print(name, side, {key: round(modes["after"][key]["max"], 3)
                               for key in ("tip_deg", "edge_deg", "roll_deg")})
            for field in ("tip_deg", "edge_deg", "roll_deg"):
                peak = modes["after"][field]["max"]
                if not math.isfinite(peak) or peak > 10 or modes["after"][field]["mean"] >= modes["before"][field]["mean"]:
                    raise ValueError(f"Angular check failed: {name}/{side}/{field}")
    for path, data in artifacts.items():
        bake.save_new(path, data)
        if sha(path.read_bytes()) != sha(data):
            raise ValueError(f"Written file hash differs: {path}")
        print("VERIFIED", path)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, required=True)
    parser.add_argument("--output", type=Path, default=PROJECT / "Data/Model/mmdl/mstc")
    parser.add_argument("--evidence", type=Path, required=True)
    parser.add_argument("--runtime", action="store_true")
    parser.add_argument("--head-clearance", action="store_true", help="Generate v2 using automatic arm clearance")
    with tempfile.TemporaryDirectory() as tmp:
        run(parser.parse_args(sys.argv[sys.argv.index("--") + 1:]), Path(tmp))
