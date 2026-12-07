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
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import canonical_json as cj  # noqa: E402
import pack_integration as pack  # noqa: E402

ROOT = pack.ROOT
STEM = "material-lab"
STAGED = f"Fetched/C1/{STEM}"
SKIPPED_KINDS = {"future", "probe replacement"}


def ball_geometry(chart: Path, offset: tuple[float, float, float]) -> tuple[bytes, bytes, list, list]:
    """Returns the first chart ball as interleaved 48-byte vertices in the sphere node's space."""
    doc, binary = pack.read_glb(chart)
    node = doc["nodes"][0]
    if node["name"] != "material-lab sphere r0c0":
        raise SystemExit(f"{chart.name}: first node is {node['name']}, expected the r0c0 ball")
    primitive = doc["meshes"][node["mesh"]]["primitives"][0]

    def place(position, normal, tangent):
        return tuple(position[i] + offset[i] for i in range(3)), normal, tangent

    return pack.pack_primitive(doc, binary, primitive, place)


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


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("pack", type=Path, help="the material-lab pack directory")
    args = parser.parse_args()
    scenes = ROOT / "Assets/Scenes"
    path = scenes / f"{STEM}.scene.gltf"
    doc = cj.loads(path.read_text(encoding="utf-8"))
    if pack.carries_set(doc, STAGED):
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
    staff = placements["survey-staff"]
    offset = staff["offset_from_probe_center_gltf_m"]
    bindings = json.loads((args.pack / "probe-bindings.json").read_text())
    anchors = [anchor["node"] for anchor in bindings["anchors"] if anchor["visual"] == "survey-staff"]
    if len(anchors) != 3 or len(set(anchors)) != 3 or staff["placements"] != 3:
        raise SystemExit("expected one survey staff on each of the three depth probes")
    nodes = {node["name"]: node for node in doc["nodes"]}
    for anchor in anchors:
        center = nodes[anchor]["translation"]
        position = [float(value) + delta for value, delta in zip(center, offset, strict=True)]
        name = "Survey Staff " + anchor.rsplit(" ", 1)[-1].title()
        doc["nodes"].append(pack.asset_node(name, pack.staged_uri(STEM, "survey-staff"), position))
        roots.append(len(doc["nodes"]) - 1)
    for name, entry in placements.items():
        if entry["kind"] in SKIPPED_KINDS:
            continue
        title = "Studio" if entry["kind"] == "static" else name.replace("-", " ").title()
        doc["nodes"].append(pack.asset_node(title, pack.staged_uri(STEM, name), entry["translation_gltf_m"],
                                            scale=entry.get("scale")))
        roots.append(len(doc["nodes"]) - 1)
    path.write_text(cj.dumps(doc), encoding="utf-8")
    print(f"{path.name}: {len(vertices) // 48} ball vertices, {len(roots)} root nodes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
