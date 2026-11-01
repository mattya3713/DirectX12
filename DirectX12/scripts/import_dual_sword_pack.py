"""Import every UE FBX in the purchased archive without replacing adopted clips."""
import argparse
import hashlib
import json
import math
import struct
import sys
import zipfile
from pathlib import Path

import bpy
from mathutils import Matrix, Quaternion, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_mixamo
import make_player_run_hybrid
import retarget_dual_sword_arms
import retarget_player_world

ADOPTED = {
    'Idle_IP': 'idle_fk_v1', 'Run_Fw_IP': 'run_fk_v1',
    'Run_Bw_IP': 'run_bw_sync_v1', 'Run_L_FacingFw_IP': 'run_l_facingfw_sync_v1',
    'Run_R_FacingFw_IP': 'run_r_facingfw_sync_v1',
    'AttackCombo1_Stage1_IP': 'attack_stage1_clearance_v1',
    'AttackCombo1_Stage2_IP': 'attack_stage2_fk_v1',
    'AttackCombo1_Stage3_IP': 'attack_stage3_clearance_v1',
    'AttackCombo4_IP': 'attack_combo4_fk_v1', 'AttackCombo6_IP': 'attack_combo6_clearance_v1',
    'Dash_Fw_RM': 'dash_fw_fk_v1', 'Block_IP': 'block_fk_v1',
    'BlockOnce_IP': 'block_once_fk_v1', 'BlockConstant_IP': 'block_constant_fk_v1',
    'Hit_RM': 'hit_fk_v1', 'AttackCombo5_IP': 'special_combo5_fk_v1',
}


def transfer(armature, prefix, action, bones, tracks):
    names = {bone['name']: i for i, bone in enumerate(bones)}
    rest = retarget_dual_sword_arms.build_worlds(bones, {}, 0)
    basis = retarget_player_world.source_basis(armature, prefix)
    inverse = basis.inverted()
    alignments = {}
    for side, label in (('L', 'Left'), ('R', 'Right')):
        target = [rest[names[f'player_{part}_{side}']].translation
                  for part in ('Hand', 'Middle', 'Index', 'Pinky')]
        source = [basis @ armature.data.bones[prefix + label + part].head_local
                  for part in ('Hand', 'HandMiddle1', 'HandIndex1', 'HandPinky1')]
        alignments[names[f'player_Hand_{side}']] = (
            retarget_player_world.palm_frame(*source) @
            retarget_player_world.palm_frame(*target).inverted()).to_quaternion()
    children = {'Wast': 'Spine', 'Spine': 'Spine1', 'Spine1': 'Spine2',
                'Spine2': 'Neck', 'Neck': 'Head'}
    for side in ('L', 'R'):
        for parent, child in (('Shoulder', 'UpperArm'), ('UpperArm', 'Forearm'),
                              ('Forearm', 'Hand'), ('UpperLeg', 'Foreleg'),
                              ('Foreleg', 'Foot'), ('Foot', 'Toe')):
            children[f'{parent}_{side}'] = f'{child}_{side}'
    mappings = sorted((names[target], target, source) for target, source in import_mixamo.BONE_MAP.items())
    source_rest = {i: (basis @ armature.data.bones[prefix + source].matrix_local.to_3x3()
                       @ inverse).to_quaternion().normalized() for i, _, source in mappings}
    first, last = (round(value) for value in action.frame_range)
    root_samples = []
    max_direction_error = 0.0
    max_palm_error = 0.0
    fps = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base
    for frame_index, frame in enumerate(range(first, last + 1)):
        bpy.context.scene.frame_set(frame)
        root_samples.append({'time': frame_index / fps,
                             'matrix': [float(value) for row in armature.matrix_world for value in row]})
        worlds = {}

        def world(index):
            if index < 0:
                return Matrix.Identity(4)
            if index not in worlds:
                bone = bones[index]
                key = tracks[index][frame_index] if index in tracks else None
                pos = Vector(key[1:4]) if key else bone['position']
                rot = Quaternion((key[7], *key[4:7])).normalized() if key else bone['rotation']
                scale = key[8:11] if key else bone['scale']
                worlds[index] = world(bone['parent']) @ Matrix.Translation(pos) @ rot.to_matrix().to_4x4() @ Matrix.Diagonal((*scale, 1))
            return worlds[index]

        for index, target, source in mappings:
            parent = world(bones[index]['parent'])
            src = (basis @ armature.pose.bones[prefix + source].matrix.to_3x3() @ inverse).to_quaternion().normalized()
            delta = src @ source_rest[index].inverted()
            reference = rest[index].to_quaternion().normalized()
            desired = (delta @ alignments[index] @ reference if index in alignments else delta @ reference).normalized()
            key = tracks[index][frame_index]

            def assign(rotation):
                local = (parent.to_quaternion().inverted() @ rotation).normalized()
                tracks[index][frame_index] = (*key[:4], local.x, local.y, local.z, local.w, *key[8:])
                worlds[index] = parent @ Matrix.Translation(Vector(key[1:4])) @ local.to_matrix().to_4x4() @ Matrix.Diagonal((*key[8:11], 1))

            assign(desired)
            child = children.get(target.removeprefix('player_'))
            if child is not None:
                child_name = 'player_' + child
                child_index = names[child_name]
                child_pos = Vector(tracks[child_index][frame_index][1:4]) if child_index in tracks else bones[child_index]['position']
                actual = worlds[index].to_3x3() @ child_pos
                expected = basis @ (armature.pose.bones[prefix + import_mixamo.BONE_MAP[child_name]].matrix.translation
                                    - armature.pose.bones[prefix + source].matrix.translation)
                assign((actual.rotation_difference(expected) @ worlds[index].to_quaternion()).normalized())
        for parent_name, child_name in children.items():
            target_parent, target_child = 'player_' + parent_name, 'player_' + child_name
            actual = world(names[target_child]).translation - world(names[target_parent]).translation
            expected = basis @ (armature.pose.bones[prefix + import_mixamo.BONE_MAP[target_child]].matrix.translation
                                - armature.pose.bones[prefix + import_mixamo.BONE_MAP[target_parent]].matrix.translation)
            max_direction_error = max(max_direction_error, (actual.normalized() - expected.normalized()).length)
        for side, label in (('L', 'Left'), ('R', 'Right')):
            target = [world(names[f'player_{part}_{side}']).translation for part in ('Hand', 'Middle', 'Index', 'Pinky')]
            source = [basis @ armature.pose.bones[prefix + label + part].matrix.translation
                      for part in ('Hand', 'HandMiddle1', 'HandIndex1', 'HandPinky1')]
            a = retarget_player_world.palm_frame(*target).to_quaternion()
            b = retarget_player_world.palm_frame(*source).to_quaternion()
            angle = a.rotation_difference(b).angle
            max_palm_error = max(max_palm_error, min(angle, 2 * math.pi - angle))
    if max_direction_error > 0.001 or max_palm_error > math.radians(0.1):
        raise ValueError(f'Pose transfer failed: {max_direction_error}, {max_palm_error}')
    return root_samples, {'max_direction_vector_error': max_direction_error,
                          'max_palm_angle_degrees': math.degrees(max_palm_error)}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--archive', type=Path, required=True)
    parser.add_argument('--project', type=Path, required=True)
    parser.add_argument('--source')
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:])
    repo = args.project.resolve()
    imported = repo / '.ai-project/technical/imports/DualSwordAnimationV4/full'
    output = repo / 'DirectX12/Data/Model/mmdl/mstc'
    skeleton = repo / 'DirectX12/Data/Model/mmdl/mskin/player.mskn'
    bones = import_mixamo.read_skeleton(skeleton)
    entries = []
    with zipfile.ZipFile(args.archive) as archive:
        files = sorted((entry for entry in archive.infolist() if entry.filename.lower().endswith('.fbx')), key=lambda x: x.filename)
        for ordinal, entry in enumerate(files):
            suffix = Path(entry.filename).stem.removeprefix('A_DualSwordAnimationV4_')
            if args.source and suffix != args.source:
                continue
            clip_name = 'dual_sword_ue_' + ADOPTED[suffix] if suffix in ADOPTED else 'dual_sword_pack_' + suffix.lower() + '_v1'
            target = output / ('player__' + clip_name + '.mclp')
            entry_bytes = archive.read(entry)
            source_hash = hashlib.sha256(entry_bytes).hexdigest()
            fbx = imported / Path(entry.filename).parent.name / Path(entry.filename).name
            fbx.parent.mkdir(parents=True, exist_ok=True)
            if not fbx.exists():
                fbx.write_bytes(entry_bytes)
            elif hashlib.sha256(fbx.read_bytes()).hexdigest() != source_hash:
                raise ValueError('Existing extracted source differs: ' + str(fbx))
            if not target.exists():
                bpy.ops.wm.read_factory_settings(use_empty=True)
                rig, prefix, action = import_mixamo.load_source_rig(fbx)
                base, _, _, duration = import_mixamo.build_clip(rig, prefix, action, bones, clip_name, False, None)
                base_path = imported / (clip_name + '_base.mclp')
                base_path.write_bytes(base)
                tracks, _ = make_player_run_hybrid.read_clip(base_path)
                root, pose_check = transfer(rig, prefix, action, bones, tracks)
                payload = retarget_dual_sword_arms.encode(tracks, duration, clip_name, len(bones))
                with target.open('xb') as file:
                    file.write(payload)
                (imported / (clip_name + '_source_root.json')).write_text(json.dumps(root), encoding='utf-8')
                (imported / (clip_name + '_pose_check.json')).write_text(json.dumps(pose_check), encoding='utf-8')
            import_mixamo.validate_clip(target.read_bytes(), clip_name, len(bones))
            tracks, duration = make_player_run_hybrid.read_clip(target)
            entries.append({'source': entry.filename, 'sha256': source_hash, 'clip': clip_name,
                            'mode': Path(entry.filename).parent.name, 'duration': duration,
                            'frames': len(next(iter(tracks.values()))),
                            'adopted': suffix in ADOPTED})
            print(f'PACK_PROGRESS {ordinal + 1}/{len(files)} {clip_name} {duration:.3f}s', flush=True)
    if not entries:
        raise ValueError('No matching FBX source')
    if not args.source:
        if len(entries) != len(files) or len({item['clip'] for item in entries}) != len(entries):
            raise ValueError('Archive coverage or clip names are not unique')
        manifest = repo / 'DirectX12/Data/Json/Debug/PlayerMotionPlaylist.json'
        manifest.parent.mkdir(parents=True, exist_ok=True)
        adopted_order = {'dual_sword_ue_' + name: index for index, name in enumerate(ADOPTED.values())}
        entries.sort(key=lambda item: (adopted_order.get(item['clip'], len(adopted_order)), item['source']))
        manifest.write_text(json.dumps({'archive_sha256': hashlib.sha256(args.archive.read_bytes()).hexdigest(),
                                       'clips': entries}, indent=2), encoding='utf-8')
        print('PACK_COMPLETE', len(entries), flush=True)


if __name__ == '__main__':
    main()
