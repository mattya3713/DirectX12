"""Combine Player's sword-ready upper body with a retargeted running gait."""

import argparse
import bisect
import math
import os
import struct
import sys
import tempfile
from pathlib import Path

from mathutils import Quaternion, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_mixamo


KEY = struct.Struct("<f3f4f3f")
HEADER = struct.Struct("<4s3If")
LEG_BONES = frozenset(range(73, 81))


def read_clip(path):
    data = path.read_bytes()
    magic, version, count, name_length, duration = HEADER.unpack_from(data)
    if magic != b"MCLP" or version != 2 or not math.isfinite(duration) or duration <= 0:
        raise ValueError(f"Invalid MCLP: {path}")
    offset = HEADER.size
    tracks = {}
    for _ in range(count):
        index, key_count = struct.unpack_from("<II", data, offset)
        offset += 8
        if index in tracks or key_count == 0:
            raise ValueError(f"Invalid track: {path}")
        keys = []
        for _ in range(key_count):
            keys.append(KEY.unpack_from(data, offset))
            offset += KEY.size
        tracks[index] = keys
    if offset + name_length != len(data):
        raise ValueError(f"Invalid payload length: {path}")
    return tracks, duration


def sample(keys, time):
    times = [key[0] for key in keys]
    next_index = bisect.bisect_left(times, time)
    if next_index == 0:
        return keys[0][1:]
    if next_index >= len(keys):
        return keys[-1][1:]
    a, b = keys[next_index - 1], keys[next_index]
    alpha = (time - a[0]) / (b[0] - a[0])
    pos = Vector(a[1:4]).lerp(Vector(b[1:4]), alpha)
    rotation = Quaternion((a[7], *a[4:7])).slerp(Quaternion((b[7], *b[4:7])), alpha)
    scale = Vector(a[8:11]).lerp(Vector(b[8:11]), alpha)
    return (*pos, rotation.x, rotation.y, rotation.z, rotation.w, *scale)


def make_clip(body, gait, body_duration, gait_duration, name, use_gait_root):
    if not LEG_BONES.issubset(gait) or 19 not in body or 19 not in gait:
        raise ValueError("Missing Player hip or leg tracks")
    times = [key[0] for key in gait[19]]
    if len(times) < 2 or times[0] != 0 or times[-1] >= gait_duration:
        raise ValueError("Unexpected gait timestamps")
    tracks = {}
    for index, keys in body.items():
        if index in LEG_BONES or (index == 19 and use_gait_root):
            tracks[index] = gait[index]
        else:
            tracks[index] = [(time, *sample(keys, time / gait_duration * body_duration)) for time in times]
    name_bytes = name.encode("ascii")
    payload = bytearray(HEADER.pack(b"MCLP", 2, len(tracks), len(name_bytes), gait_duration))
    for index, keys in tracks.items():
        payload.extend(struct.pack("<II", index, len(keys)))
        for key in keys:
            payload.extend(KEY.pack(*key))
    payload.extend(name_bytes)
    import_mixamo.validate_clip(payload, name, 91)
    return payload


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--body", type=Path, required=True)
    parser.add_argument("--gait", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--name", required=True)
    parser.add_argument("--use-gait-root", action="store_true")
    args = parser.parse_args()
    if args.output.exists():
        parser.error(f"Output already exists: {args.output}")
    body, body_duration = read_clip(args.body)
    gait, gait_duration = read_clip(args.gait)
    payload = make_clip(body, gait, body_duration, gait_duration, args.name, args.use_gait_root)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    temporary_path = None
    try:
        with tempfile.NamedTemporaryFile(dir=args.output.parent, suffix=".mclp.tmp", delete=False) as file:
            temporary_path = Path(file.name)
            file.write(payload)
            file.flush()
            os.fsync(file.fileno())
        if args.output.exists():
            raise FileExistsError(args.output)
        os.replace(temporary_path, args.output)
    finally:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
    print(f"WROTE {args.output} tracks={len(body)} duration={gait_duration:.3f}s")


if __name__ == "__main__":
    sys.argv = [sys.argv[0], *sys.argv[sys.argv.index("--") + 1:]]
    main()
