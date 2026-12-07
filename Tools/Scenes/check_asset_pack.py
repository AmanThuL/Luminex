#!/usr/bin/env python3
"""Check a scene-set asset pack against the loader's format rules and the set's budgets.

A pack is a directory with `models/*.glb`, `placements.json` and optionally
`environment/*.hdr`. Ceilings live in `asset_budgets.json` beside this file. Counts follow the
asset contract: triangles after triangulation, vertices as exported, texture memory as
uncompressed RGBA8 with a full mip chain, each distinct image counted once.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import struct
import sys
import tempfile
from dataclasses import dataclass, field
from pathlib import Path

BUDGETS = Path(__file__).with_name("asset_budgets.json")
ATTRIBUTES = {"POSITION", "NORMAL", "TANGENT", "TEXCOORD_0"}
PNG_MAGIC = b"\x89PNG\r\n\x1a\n"


@dataclass
class Model:
    name: str
    triangles: int = 0
    vertices: int = 0
    materials: tuple[str, ...] = ()
    images: dict[str, int] = field(default_factory=dict)  # sha256 -> bytes with mips
    problems: list[str] = field(default_factory=list)


def texture_bytes(width: int, height: int, bytes_per_pixel: int) -> int:
    """Counts all mip levels, including the 1-by-N tail of rectangular images."""
    if width < 1 or height < 1:
        raise ValueError("image dimensions must be positive")
    total = 0
    while width > 1 or height > 1:
        total += width * height * bytes_per_pixel
        width, height = max(1, width // 2), max(1, height // 2)
    return total + bytes_per_pixel


def read_glb(path: Path) -> tuple[dict, bytes]:
    data = path.read_bytes()
    if len(data) < 20 or data[:4] != b"glTF" or struct.unpack_from("<I", data, 4)[0] != 2:
        raise ValueError("not a glTF 2.0 binary file")
    json_length, json_type = struct.unpack_from("<II", data, 12)
    if json_type != 0x4E4F534A:
        raise ValueError("first chunk is not JSON")
    document = json.loads(data[20 : 20 + json_length])
    offset = 20 + json_length
    binary = b""
    if offset + 8 <= len(data):
        length, kind = struct.unpack_from("<II", data, offset)
        if kind == 0x004E4942:
            binary = data[offset + 8 : offset + 8 + length]
    return document, binary


def inspect_model(path: Path, allowed_extensions: set[str]) -> Model:
    model = Model(path.stem)
    try:
        doc, binary = read_glb(path)
    except (ValueError, json.JSONDecodeError, struct.error) as error:
        model.problems.append(str(error))
        return model
    bad = model.problems.append
    for key in ("extensionsUsed", "extensionsRequired"):
        for extension in doc.get(key, []):
            if extension not in allowed_extensions:
                bad(f"{key} names unsupported {extension}")
    if doc.get("skins"):
        bad("skins are not supported")
    accessors = doc.get("accessors", [])
    for mesh in doc.get("meshes", []):
        for primitive in mesh.get("primitives", []):
            label = mesh.get("name", "mesh")
            if primitive.get("mode", 4) != 4:
                bad(f"{label}: only triangle primitives are supported")
                continue
            if primitive.get("targets"):
                bad(f"{label}: morph targets are not supported")
            attributes = set(primitive.get("attributes", {}))
            if missing := ATTRIBUTES - attributes:
                bad(f"{label}: missing {', '.join(sorted(missing))}")
            if extra := attributes - ATTRIBUTES:
                bad(f"{label}: unsupported attributes {', '.join(sorted(extra))}")
            if "indices" not in primitive or "POSITION" not in attributes:
                bad(f"{label}: primitive needs indices and POSITION")
                continue
            model.triangles += accessors[primitive["indices"]]["count"] // 3
            model.vertices += accessors[primitive["attributes"]["POSITION"]]["count"]
    names = []
    for index, material in enumerate(doc.get("materials", [])):
        names.append(material.get("name", f"material {index}"))
        if material.get("alphaMode", "OPAQUE") not in ("OPAQUE", "MASK"):
            bad(f"{names[-1]}: alpha mode must be OPAQUE or MASK")
    model.materials = tuple(names)
    views = doc.get("bufferViews", [])
    for index, image in enumerate(doc.get("images", [])):
        if "bufferView" not in image:
            bad(f"image {index}: must be embedded")
            continue
        view = views[image["bufferView"]]
        start = view.get("byteOffset", 0)
        payload = binary[start : start + view["byteLength"]]
        if payload[:8] != PNG_MAGIC:
            bad(f"image {index}: not a PNG")
            continue
        width, height = struct.unpack_from(">II", payload, 16)
        if not width or not height or width & (width - 1) or height & (height - 1):
            bad(f"image {index}: {width}x{height} is not power-of-two")
            continue
        model.images[hashlib.sha256(payload).hexdigest()] = texture_bytes(width, height, 4)
    nodes = doc.get("nodes", [])
    for animation in doc.get("animations", []):
        for sampler in animation.get("samplers", []):
            if sampler.get("interpolation", "LINEAR") not in ("LINEAR", "STEP"):
                bad("animation interpolation must be LINEAR or STEP")
        for channel in animation.get("channels", []):
            target = channel.get("target", {})
            if target.get("path") not in ("translation", "rotation", "scale"):
                bad(f"animation path {target.get('path')} is not supported")
            elif "matrix" in nodes[target["node"]]:
                bad("an animated node uses a matrix transform")
    return model


def hdr_bytes(path: Path) -> int:
    match = re.search(rb"-Y (\d+) \+X (\d+)", path.read_bytes()[:4096])
    if not match:
        raise ValueError(f"{path.name}: no Radiance resolution line")
    return texture_bytes(int(match[2]), int(match[1]), 8)  # RGBA16F


def check_pack(pack: Path, set_name: str, budgets: dict) -> tuple[list[str], dict]:
    """Returns (problems, totals) for one pack directory."""
    problems: list[str] = []
    if set_name not in budgets["sets"]:
        return [f"unknown set {set_name}"], {}
    limits = budgets["sets"][set_name]
    placements = json.loads((pack / "placements.json").read_text())
    allowed = set(budgets["allowedExtensions"])
    models = {p.stem: inspect_model(p, allowed) for p in sorted((pack / "models").glob("*.glb"))}
    if not models:
        return [f"{pack}: no models"], {}
    drawn, materials, images = 0, set(), {}
    palette_max = 0
    for name, model in models.items():
        entry = placements.get(name)
        if entry is None and name.endswith("-sculpt"):
            kind, count = "sculpt", 0
            class_name = "sculpt"
        elif entry is None:
            problems.append(f"{name}: not listed in placements.json")
            continue
        else:
            kind, count = entry["kind"], entry.get("placements", 0)
            class_name = limits.get("classOverrides", {}).get(name) or budgets["kinds"].get(kind)
        if class_name is None:
            problems.append(f"{name}: unknown kind {kind!r}")
            continue
        problems += [f"{name}: {text}" for text in model.problems]
        ceiling = budgets["classes"][class_name]
        for key, value in (
            ("triangles", model.triangles),
            ("vertices", model.vertices),
            ("materials", len(model.materials)),
        ):
            if ceiling[key] is not None and value > ceiling[key]:
                problems.append(f"{name}: {value} {key} exceeds the {class_name} ceiling {ceiling[key]}")
        if kind in ("future", "sculpt"):
            continue
        if kind == "palette":
            palette_max = max(palette_max, model.triangles)
        drawn += model.triangles * (count + limits.get("generatedPlacements", {}).get(name, 0))
        materials.update(model.materials)
        images.update(model.images)
    drawn += palette_max * limits.get("paletteInstances", 0)
    texture_bytes = sum(images.values())
    for hdr in sorted((pack / "environment").glob("*.hdr")):
        texture_bytes += hdr_bytes(hdr)
    totals = {"triangles": drawn, "materials": len(materials), "textureBytes": texture_bytes}
    for key, value in totals.items():
        if value > limits[key]:
            problems.append(f"{set_name}: {value} {key} exceeds the set ceiling {limits[key]}")
    return problems, totals


def selftest() -> int:
    def glb(material: dict, triangles: int) -> bytes:
        doc = {
            "asset": {"version": "2.0"},
            "accessors": [{"count": triangles * 3}, {"count": 4}],
            "meshes": [{"name": "m", "primitives": [{"indices": 0, "material": 0, "attributes": {
                "POSITION": 1, "NORMAL": 1, "TANGENT": 1, "TEXCOORD_0": 1}}]}],
            "materials": [material],
        }
        text = json.dumps(doc).encode()
        text += b" " * (-len(text) % 4)
        return b"glTF" + struct.pack("<II", 2, 20 + len(text)) + struct.pack("<II", len(text), 0x4E4F534A) + text

    assert texture_bytes(4, 2, 8) == (8 + 2 + 1) * 8
    assert texture_bytes(1, 1, 4) == 4
    budgets = json.loads(BUDGETS.read_text())
    with tempfile.TemporaryDirectory() as scratch:
        pack = Path(scratch)
        (pack / "models").mkdir()
        (pack / "environment").mkdir()
        (pack / "models/good.glb").write_bytes(glb({"name": "a"}, 100))
        (pack / "placements.json").write_text(json.dumps({"good": {"kind": "small goods", "placements": 3}}))
        problems, totals = check_pack(pack, "light-lab", budgets)
        assert not problems and totals["triangles"] == 300, (problems, totals)
        (pack / "models/survey-marker.glb").write_bytes(glb({"name": "marker"}, 108))
        (pack / "placements.json").write_text(json.dumps({
            "good": {"kind": "palette", "placements": 0},
            "survey-marker": {"kind": "frustum probe", "placements": 0},
        }))
        problems, totals = check_pack(pack, "visibility-lab", budgets)
        assert not problems and totals["triangles"] == 4091 * 100 + 5 * 108, (problems, totals)
        (pack / "models/survey-marker.glb").unlink()
        (pack / "placements.json").write_text(json.dumps({"good": {"kind": "small goods", "placements": 3}}))
        (pack / "models/good.glb").write_bytes(glb({"name": "a", "alphaMode": "BLEND"}, 4000))
        problems, _ = check_pack(pack, "light-lab", budgets)
        assert any("OPAQUE or MASK" in p for p in problems) and any("goods ceiling" in p for p in problems), problems
    print("check_asset_pack selftest passed")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("pack", nargs="?", type=Path, help="pack directory")
    parser.add_argument("--set", dest="set_name", help="set name; defaults to the directory name")
    parser.add_argument("--selftest", action="store_true")
    args = parser.parse_args()
    if args.selftest:
        return selftest()
    if args.pack is None:
        parser.error("a pack directory is required")
    set_name = args.set_name or args.pack.name
    problems, totals = check_pack(args.pack, set_name, json.loads(BUDGETS.read_text()))
    for problem in problems:
        print(f"error: {problem}", file=sys.stderr)
    if totals:
        print(f"{set_name}: {totals['triangles']} triangles drawn, {totals['materials']} materials, "
              f"{totals['textureBytes']} texture bytes")
    print("asset pack check failed" if problems else "asset pack check passed")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
