import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import struct
import sys


SOURCES = (
    ("LegacyGround", "Data/Mesh/Static/Ground/Ground.x", "ground.bmp",
     "ddbd330004d6fce192d747012da1f7baf31a9920f6c7ecc8049440d4a7b0df82"),
    ("LegacySky", "Data/Mesh/Static/SkyBox/1.x", "Skydome151003by.jpg",
     "a7b3dfa8fd436e4fdef10d2027e8deb7bd9fa5da33262e721b09983177dc8bcd"),
)
TOKEN = re.compile(r'"[^"\r\n]*"|[A-Za-z_]\w*|[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?|[{};,]')


def require(condition, message):
    if not condition:
        raise ValueError(message)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def tokenize(data):
    text = data.decode("ascii")
    header, text = text.split("\n", 1)
    require(header.strip() in ("xof 0303txt 0032", "xof 0302txt 0064"), "Not a supported text X header")
    text = re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)
    # Template Mesh is a declaration, not geometry.
    while True:
        match = re.search(r"\btemplate\s+\w+\s*\{", text)
        if not match:
            break
        depth = 1
        end = match.end()
        while end < len(text) and depth:
            depth += (text[end] == "{") - (text[end] == "}")
            end += 1
        require(depth == 0, "Unterminated template")
        text = text[:match.start()] + "\n" + text[end:]
    tokens = []
    end = 0
    for match in TOKEN.finditer(text):
        require(not text[end:match.start()].strip(), "Unknown X token")
        tokens.append(match.group())
        end = match.end()
    require(not text[end:].strip(), "Unknown trailing X data")
    return tokens


class Reader:
    def __init__(self, data):
        self.tokens = tokenize(data)
        self.index = 0

    def peek(self):
        while self.index < len(self.tokens) and self.tokens[self.index] in (",", ";"):
            self.index += 1
        return self.tokens[self.index] if self.index < len(self.tokens) else None

    def take(self):
        value = self.peek()
        require(value is not None, "Unexpected X end")
        self.index += 1
        return value

    def expect(self, value):
        require(self.take() == value, "Expected X token: " + value)

    def begin(self, kind):
        self.expect(kind)
        if self.peek() != "{":
            require(re.fullmatch(r"[A-Za-z_]\w*", self.take()), "Invalid block name")
        self.expect("{")

    def integer(self):
        value = self.take()
        require(re.fullmatch(r"\d+", value), "Expected nonnegative integer")
        return int(value)

    def number(self):
        value = float(self.take())
        require(math.isfinite(value), "Non-finite X value")
        return value

    def vectors(self, width):
        count = self.integer()
        require(count > 0, "Empty vector array")
        return [tuple(self.number() for _ in range(width)) for _ in range(count)]

    def faces(self):
        count = self.integer()
        require(count > 0, "Empty face array")
        result = []
        for _ in range(count):
            size = self.integer()
            require(size >= 3, "Face has fewer than three corners")
            result.append(tuple(self.integer() for _ in range(size)))
        return result


def read_mesh(reader, texture):
    reader.begin("Mesh")
    positions = reader.vectors(3)
    faces = reader.faces()
    parts = {}
    while reader.peek() != "}":
        kind = reader.peek()
        require(kind in ("MeshNormals", "MeshTextureCoords", "MeshMaterialList") and kind not in parts,
                "Unexpected or duplicate mesh child")
        reader.begin(kind)
        if kind == "MeshNormals":
            parts[kind] = (reader.vectors(3), reader.faces())
        elif kind == "MeshTextureCoords":
            parts[kind] = reader.vectors(2)
        else:
            require(reader.integer() == 1, "Expected one material")
            require(reader.integer() == len(faces), "Material face count differs")
            require(all(reader.integer() == 0 for _ in faces), "Invalid material index")
            reader.begin("Material")
            for _ in range(11):
                reader.number()
            reader.begin("TextureFilename")
            require(reader.take() == '"' + texture + '"', "Unexpected source texture")
            reader.expect("}")
            reader.expect("}")
            parts[kind] = True
        reader.expect("}")
    reader.expect("}")
    require(len(parts) == 3, "Missing mesh data")
    normals, normal_faces = parts["MeshNormals"]
    uvs = parts["MeshTextureCoords"]
    require(len(uvs) == len(positions) and len(normal_faces) == len(faces), "Mesh array counts differ")
    vertices, indices, corners = [], [], {}
    for face, normal_face in zip(faces, normal_faces):
        require(len(face) == len(normal_face), "Normal face topology differs")
        polygon = []
        for position_index, normal_index in zip(face, normal_face):
            require(position_index < len(positions) and normal_index < len(normals), "Mesh index out of range")
            key = (position_index, normal_index)
            if key not in corners:
                corners[key] = len(vertices)
                vertices.append(positions[position_index] + normals[normal_index] + uvs[position_index])
                require(len(vertices) <= 65536, "Vertex count exceeds uint16 indexing")
            polygon.append(corners[key])
        for corner in range(1, len(polygon) - 1):
            indices.extend((polygon[0], polygon[corner], polygon[corner + 1]))
    require(len(indices) <= 0xffffffff, "Index count exceeds MSTC header")
    bounds = {"min": [min(p[i] for p in positions) for i in range(3)],
              "max": [max(p[i] for p in positions) for i in range(3)]}
    return vertices, indices, bounds


def parse_x(data, texture):
    reader = Reader(data)
    meshes = []

    def walk():
        while reader.peek() not in (None, "}"):
            kind = reader.peek()
            if kind == "Frame":
                reader.begin(kind)
                walk()
                reader.expect("}")
            elif kind == "FrameTransformMatrix":
                reader.begin(kind)
                matrix = [reader.number() for _ in range(16)]
                require(matrix == [float(i % 5 == 0) for i in range(16)], "Nonidentity frame transform")
                reader.expect("}")
            elif kind == "Header":
                reader.begin(kind)
                for _ in range(3):
                    reader.integer()
                reader.expect("}")
            elif kind == "Mesh":
                meshes.append(read_mesh(reader, texture))
            else:
                raise ValueError("Unsupported X block: " + str(kind))

    walk()
    require(reader.peek() is None and len(meshes) == 1, "Expected exactly one complete Mesh")
    return meshes[0]


def mstc_bytes(vertices, indices, material):
    name = material.encode("ascii")
    header = struct.pack("<4sIIII", b"MSTC", 1, len(vertices), len(indices), len(name))
    return (header + b"".join(struct.pack("<8f", *vertex) for vertex in vertices)
            + b"".join(struct.pack("<H", index) for index in indices) + name)


def mmat_bytes(texture):
    path = ("Data/Model/mmdl/textures/LegacyStage/" + texture).encode("ascii")
    require(len(path) <= 127, "Material texture path too long")
    header = struct.pack("<4sIIIII", b"MMAT", 3, len(path), 0, 0, 0)
    values = struct.pack("<11f2I", 0, 0, 0, 1, 0, 0, 0, 0, 2, 2, 2, 0, 0)
    return header + values + path.ljust(128, b"\0") + b"\0" * 384


def main():
    parser = argparse.ArgumentParser(description="Import only the two owned legacy stage X meshes")
    parser.add_argument("--legacy-root", type=Path, required=True)
    parser.add_argument("--output-root", type=Path, required=True)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--write", action="store_true")
    mode.add_argument("--verify", action="store_true")
    args = parser.parse_args()
    legacy_root = args.legacy_root.resolve()
    output_root = args.output_root.resolve()
    require(output_root != legacy_root and legacy_root not in output_root.parents
            and output_root not in legacy_root.parents, "Output overlaps legacy repository")
    outputs, models = {}, []
    for name, relative, texture, expected_sha in SOURCES:
        source = legacy_root / relative
        data = source.read_bytes()
        require(sha(data) == expected_sha, "Source SHA mismatch: " + str(source))
        vertices, indices, bounds = parse_x(data, texture)
        outputs[Path("mstc") / (name + ".mstc")] = mstc_bytes(vertices, indices, name + ".mmat")
        outputs[Path("mmat") / (name + ".mmat")] = mmat_bytes(texture)
        models.append({"source": str(source), "source_sha256": sha(data), "vertices": len(vertices),
                       "triangles": len(indices) // 3, "source_bounds": bounds,
                       "texture": "Data/Model/mmdl/textures/LegacyStage/" + texture})
    for relative in outputs:
        require(output_root in (output_root / relative).resolve().parents, "Output escapes output root")
    if args.write:
        for relative in outputs:
            target = output_root / relative
            require(not target.exists() and not target.is_symlink(), "Output already exists: " + str(target))
        # Exclusive creation also protects against a race after preflight.
        for relative, payload in outputs.items():
            target = output_root / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            with target.open("xb") as stream:
                require(stream.write(payload) == len(payload), "Short write: " + str(target))
    elif args.verify:
        for relative, payload in outputs.items():
            require((output_root / relative).read_bytes() == payload, "Output differs: " + str(relative))
    print(json.dumps({"mode": "write" if args.write else "verify" if args.verify else "plan", "models": models,
                      "outputs": [{"path": str(output_root / relative), "bytes": len(payload), "sha256": sha(payload)}
                                  for relative, payload in outputs.items()]}, indent=2))


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, OverflowError, struct.error) as error:
        print("legacy stage import failed: " + str(error), file=sys.stderr)
        sys.exit(1)
