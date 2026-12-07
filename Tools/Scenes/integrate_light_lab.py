#!/usr/bin/env python3
"""Rebuild the LightLab document around the lantern market pack.

The saved floor stays. Each pillar and sphere keeps its node, name and pose and becomes a carrier:
its saved primitive is removed and the pack's gate post or bronze finial is attached as a child
asset placement whose origin, the model's base centre, sits at the probe's bottom centre; a child
scale cancels the pillar's scale so the post keeps its file size. The market shell and the lantern
tree are root placements, and the ewers and market lamps are placed from the pack's dressing
poses under two groups. Future layers are not placed, and the generated lanterns belong to the
LightLab generator. The look is retuned for night. Run from the repository root after staging the
pack under `Assets/Fetched/C1/light-lab/`, one folder per GLB.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import canonical_json as cj  # noqa: E402
import pack_integration as pack  # noqa: E402

ROOT = pack.ROOT
STEM = "light-lab"
STAGED = f"Fetched/C1/{STEM}"
FLOOR = "Floor"
# Saved probe prefix, the model attached to each of its eight columns, and the child title.
CARRIERS = [("Pillar", "gate-post", "Gate post"), ("Sphere", "bronze-finial", "Bronze finial")]
COLUMNS = 8
ROOT_PLACEMENTS = [("Market", "market-set"), ("Lantern tree", "lantern-tree")]
# Group name, model and child title for each multi-placement file.
DRESSING = [("Ewers", "hammered-ewer", "Ewer"), ("Market lamps", "pierced-market-lamp", "Market lamp")]
ENVIRONMENT = {"file": "observatory-pass.hdr", "yaw": 0, "scale": 0.25, "faceSize": 256, "diffuseFaceSize": 32}
# Night look: weak cool moonlight on the existing rig directions, brighter exposure, lower bloom
# threshold so the lanterns glow. Light colours are linear RGB.
MOONLIGHT = {"Key": ([0.55, 0.65, 0.9], 0.06), "Fill": ([0.35, 0.42, 0.6], 0.01), "Rim": ([0.35, 0.42, 0.6], 0.01)}
EXPOSURE_EV = 0.5
BLOOM = {"threshold": 1.0, "intensity": 0.2}


def staged_uri(model: str) -> str:
    return pack.staged_uri(STEM, model)


def bottom_centre(doc: dict, node: dict) -> list[float]:
    """World-space bottom centre of an unrotated saved probe."""
    t, r, s = pack.node_trs(node)
    if r != [0.0, 0.0, 0.0, 1.0]:
        raise SystemExit(f"{node['name']}: probes must rest unrotated")
    accessor = doc["accessors"][int(doc["meshes"][int(node["mesh"])]["primitives"][0]["attributes"]["POSITION"])]
    low, high = [float(v) for v in accessor["min"]], [float(v) for v in accessor["max"]]
    return [t[0] + (low[0] + high[0]) / 2 * s[0], t[1] + low[1] * s[1], t[2] + (low[2] + high[2]) / 2 * s[2]]


def floor_geometry(doc: dict, binary: bytes, floor: dict) -> tuple[bytes, bytes, list, list]:
    """Returns the saved floor's vertex and index bytes and bounds from the geometry buffer."""
    primitive = doc["meshes"][int(floor["mesh"])]["primitives"][0]
    position = doc["accessors"][int(primitive["attributes"]["POSITION"])]
    indices = doc["accessors"][int(primitive["indices"])]

    def view_bytes(accessor: dict) -> bytes:
        view = doc["bufferViews"][int(accessor["bufferView"])]
        if int(view["buffer"]) != 1:
            raise SystemExit("the floor must live in the geometry buffer")
        start = int(view.get("byteOffset", 0))
        return binary[start : start + int(view["byteLength"])]

    if int(position.get("byteOffset", 0)) != 0 or int(indices.get("byteOffset", 0)) != 0:
        raise SystemExit("the floor's accessors must start their views")
    return (view_bytes(position), view_bytes(indices),
            [float(v) for v in position["min"]], [float(v) for v in position["max"]])


def yaw_quaternion(degrees: float) -> list[float]:
    half = math.radians(degrees) / 2
    return [0.0, math.sin(half), 0.0, math.cos(half)]


def retune_look(doc: dict) -> None:
    lmx = doc["extensions"]["LMX_scene"]
    look = lmx["look"]
    look["exposure"]["ev"] = cj.float32(EXPOSURE_EV)
    look["bloom"]["threshold"] = cj.float32(BLOOM["threshold"])
    look["bloom"]["intensity"] = cj.float32(BLOOM["intensity"])
    hdri_uri = f"{STAGED}/environment/{ENVIRONMENT['file']}"
    look["environment"]["hdri"] = {
        **pack.asset_reference(hdri_uri),
        "yaw": cj.float32(ENVIRONMENT["yaw"]), "scale": cj.float32(ENVIRONMENT["scale"]),
        "faceSize": cj.Number(str(ENVIRONMENT["faceSize"])),
        "diffuseFaceSize": cj.Number(str(ENVIRONMENT["diffuseFaceSize"])),
    }
    for light in doc["extensions"]["KHR_lights_punctual"]["lights"]:
        colour, intensity = MOONLIGHT[light["name"]]
        light["color"] = [cj.float32(v) for v in colour]
        light["intensity"] = cj.float32(intensity)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("pack", type=Path, help="the light-lab pack directory")
    args = parser.parse_args()
    scenes = ROOT / "Assets/Scenes"
    path = scenes / f"{STEM}.scene.gltf"
    geometry_path = scenes / f"{STEM}.scene.geometry.bin"
    doc = cj.loads(path.read_text(encoding="utf-8"))
    if pack.carries_set(doc, STAGED):
        raise SystemExit("the document already carries the lantern market")
    placements = json.loads((args.pack / "placements.json").read_text())
    dressing = json.loads((args.pack / "market-dressing.json").read_text())
    by_name = {node["name"]: index for index, node in enumerate(doc["nodes"])}

    floor = doc["nodes"][by_name[FLOOR]]
    floor_material = doc["materials"][int(doc["meshes"][int(floor["mesh"])]["primitives"][0]["material"])]
    vertices, indices, minimum, maximum = floor_geometry(doc, geometry_path.read_bytes(), floor)
    # Bottom centres come from the saved probes, so take them all before any primitive goes.
    probes = [(f"{prefix} {column}", model, title) for column in range(COLUMNS) for prefix, model, title in CARRIERS]
    origins = {name: bottom_centre(doc, doc["nodes"][by_name[name]]) for name, _, _ in probes}
    for name, model, title in probes:
        offset = placements[model]["translation_gltf_m"]
        origin = [origins[name][k] + offset[k] for k in range(3)]
        pack.attach(doc, by_name[name], f"{name} · {title}", staged_uri(model), origin)

    doc["materials"] = [floor_material]
    geometry = pack.write_geometry(doc, [(vertices, indices, minimum, maximum)])
    doc["meshes"] = [pack.mesh_json(FLOOR, len(doc["accessors"]) - 5, 0)]
    floor["mesh"] = cj.Number("0")

    roots = doc["scenes"][0]["nodes"]
    for title, model in ROOT_PLACEMENTS:
        doc["nodes"].append(pack.asset_node(title, staged_uri(model), placements[model]["translation_gltf_m"]))
        roots.append(cj.Number(str(len(doc["nodes"]) - 1)))
    for group, model, title in DRESSING:
        poses = dressing[model]
        if len(poses) != placements[model]["placements"]:
            raise SystemExit(f"{model}: {len(poses)} dressing poses, {placements[model]['placements']} placements")
        children = []
        for index, pose in enumerate(poses):
            doc["nodes"].append(pack.asset_node(f"{title} {index}", staged_uri(model), pose["position"],
                                                rotation=yaw_quaternion(pose["yaw_degrees"])))
            children.append(cj.Number(str(len(doc["nodes"]) - 1)))
        doc["nodes"].append({"name": group, "children": children, "extensions": {"LMX_scene": {"enabled": True}}})
        roots.append(cj.Number(str(len(doc["nodes"]) - 1)))

    retune_look(doc)
    geometry_path.write_bytes(geometry)
    doc["extensions"]["LMX_scene"]["contentHashes"] = {geometry_path.name: hashlib.sha256(geometry).hexdigest()}
    path.write_text(cj.dumps(doc), encoding="utf-8")
    print(f"{path.name}: {len(probes)} carriers, {len(roots)} root nodes, {len(geometry)} geometry bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
