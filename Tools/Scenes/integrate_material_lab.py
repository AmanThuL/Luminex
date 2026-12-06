#!/usr/bin/env python3
"""Rebuild the MaterialLab document around the instrument maker's studio pack.

The 25 chart spheres keep their nodes, names, poses and factor-only materials; only the shared
sphere geometry is replaced by the pack's lookdev ball. Set dressing is added as asset placements.
Run from the repository root after staging the pack under `Assets/Fetched/C1/material-lab/`,
one folder per GLB.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import canonical_json as cj  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
STEM = "material-lab"
STAGED = f"Fetched/C1/{STEM}"
SKIPPED_KINDS = {"future", "probe replacement"}
COMPONENTS = {"VEC2": 2, "VEC3": 3, "VEC4": 4, "SCALAR": 1}
INDEX_FORMATS = {5121: "B", 5123: "H", 5125: "I"}


def read_glb(path: Path) -> tuple[dict, bytes]:
    data = path.read_bytes()
    length = struct.unpack_from("<I", data, 12)[0]
    return json.loads(data[20 : 20 + length]), data[28 + length :]


def accessor_values(doc: dict, binary: bytes, index: int) -> list[tuple]:
    accessor = doc["accessors"][index]
    view = doc["bufferViews"][accessor["bufferView"]]
    width = COMPONENTS[accessor["type"]]
    code = INDEX_FORMATS.get(accessor["componentType"], "f")
    size = struct.calcsize(code) * width
    stride = view.get("byteStride", size)
    start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
    return [struct.unpack_from(f"<{width}{code}", binary, start + i * stride) for i in range(accessor["count"])]


def ball_geometry(chart: Path, offset: tuple[float, float, float]) -> tuple[bytes, bytes, list, list]:
    """Returns the first chart ball as interleaved 48-byte vertices in the sphere node's space."""
    doc, binary = read_glb(chart)
    node = doc["nodes"][0]
    if node["name"] != "material-lab sphere r0c0":
        raise SystemExit(f"{chart.name}: first node is {node['name']}, expected the r0c0 ball")
    primitive = doc["meshes"][node["mesh"]]["primitives"][0]
    attributes = primitive["attributes"]
    positions = accessor_values(doc, binary, attributes["POSITION"])
    normals = accessor_values(doc, binary, attributes["NORMAL"])
    tangents = accessor_values(doc, binary, attributes["TANGENT"])
    uvs = accessor_values(doc, binary, attributes["TEXCOORD_0"])
    local = [tuple(p[i] + offset[i] for i in range(3)) for p in positions]
    vertices = b"".join(struct.pack("<12f", *local[i], *normals[i], *tangents[i], *uvs[i]) for i in range(len(local)))
    indices = [value[0] for value in accessor_values(doc, binary, primitive["indices"])]
    packed = [struct.unpack_from("<3f", vertices, i * 48) for i in range(len(local))]
    minimum = [min(p[i] for p in packed) for i in range(3)]
    maximum = [max(p[i] for p in packed) for i in range(3)]
    return vertices, struct.pack(f"<{len(indices)}I", *indices), minimum, maximum


def replace_first_geometry(doc: dict, old: bytes, vertices: bytes, indices: bytes, minimum, maximum) -> bytes:
    views = doc["bufferViews"]
    vertex_view, index_view = views[0], views[1]
    old_end = int(index_view["byteOffset"]) + int(index_view["byteLength"])
    if int(vertex_view["byteOffset"]) != 0 or int(index_view["byteOffset"]) != int(vertex_view["byteLength"]):
        raise SystemExit("the sphere geometry is not the first vertex/index pair")
    shift = len(vertices) + len(indices) - old_end
    vertex_view["byteLength"] = len(vertices)
    index_view["byteOffset"] = len(vertices)
    index_view["byteLength"] = len(indices)
    for view in views[2:]:
        view["byteOffset"] = int(view["byteOffset"]) + shift
    for accessor in doc["accessors"]:
        if int(accessor["bufferView"]) == 0:
            accessor["count"] = len(vertices) // 48
            if "min" in accessor:
                accessor["min"] = [cj.float32(v) for v in minimum]
                accessor["max"] = [cj.float32(v) for v in maximum]
        elif int(accessor["bufferView"]) == 1:
            accessor["count"] = len(indices) // 4
    content = vertices + indices + old[old_end:]
    doc["buffers"][0]["byteLength"] = len(content)
    return content


def asset_node(name: str, file_stem: str, translation) -> dict:
    uri = f"{STAGED}/{file_stem}/{file_stem}.glb"
    digest = hashlib.sha256((ROOT / "Assets" / uri).read_bytes()).hexdigest()
    return {
        "name": name,
        "translation": [cj.float32(v) for v in translation],
        "extensions": {"LMX_scene": {"enabled": True, "asset": {"uri": uri, "sha256": digest}}},
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("pack", type=Path, help="the material-lab pack directory")
    args = parser.parse_args()
    scenes = ROOT / "Assets/Scenes"
    path = scenes / f"{STEM}.scene.gltf"
    doc = cj.loads(path.read_text(encoding="utf-8"))
    if any("asset" in n["extensions"]["LMX_scene"] and STAGED in n["extensions"]["LMX_scene"]["asset"]["uri"]
           for n in doc["nodes"]):
        raise SystemExit("the document already carries the studio set")
    placements = json.loads((args.pack / "placements.json").read_text())
    chart = placements["factor-chart"]
    sphere = doc["nodes"][0]
    offset = tuple(chart["translation_gltf_m"][i] - float(sphere["translation"][i]) for i in range(3))
    geometry_path = scenes / f"{STEM}.scene.geometry.bin"
    vertices, indices, minimum, maximum = ball_geometry(
        ROOT / "Assets" / STAGED / "factor-chart/factor-chart.glb", offset)
    content = replace_first_geometry(doc, geometry_path.read_bytes(), vertices, indices, minimum, maximum)
    geometry_path.write_bytes(content)
    doc["extensions"]["LMX_scene"]["contentHashes"][geometry_path.name] = hashlib.sha256(content).hexdigest()
    roots = doc["scenes"][0]["nodes"]
    for name, entry in placements.items():
        if entry["kind"] in SKIPPED_KINDS:
            continue
        title = "Studio" if entry["kind"] == "static" else name.replace("-", " ").title()
        doc["nodes"].append(asset_node(title, name, entry["translation_gltf_m"]))
        roots.append(len(doc["nodes"]) - 1)
    path.write_text(cj.dumps(doc), encoding="utf-8")
    print(f"{path.name}: {len(vertices) // 48} ball vertices, {len(roots)} root nodes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
