"""Minimal Player MSKN v4 reader for the external verify_player prototype."""
import hashlib
from pathlib import Path
import struct

MODEL = Path("DirectX12/Data/Model/mmdl/mskin/player.mskn")


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def read_mskn():
    data = MODEL.read_bytes()
    header = struct.Struct("<4s8I2f")
    bone = struct.Struct("<64si3f4f3f")
    magic, version, vertices, indices, count, *_ = header.unpack_from(data)
    start = header.size + vertices * 56 + indices * 4
    if magic != b"MSKN" or version != 4 or count != 91 or start + bone.size * count > len(data):
        raise ValueError("Expected Player MSKN v4 with 91 bones")
    bones = []
    for index in range(count):
        raw, parent, *rest = bone.unpack_from(data, start + bone.size * index)
        name = raw.partition(b"\0")[0].decode("utf-8")
        if not name or parent < -1 or parent >= index:
            raise ValueError(f"Invalid Player bone {index}")
        bones.append(dict(name=name, parent=parent, rest=rest))
    return bones
