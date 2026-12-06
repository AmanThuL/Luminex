#!/usr/bin/env python3
"""Rebuild the TemporalLab document around the orrery court pack.

Every probe node keeps its name, pose, animation channels and motion class and becomes a carrier:
its saved primitive is removed and the pack's visual is attached as a child asset placement. The
visual's origin, the base centre of each model, sits at the bottom centre of the probe it replaces
plus the pack's placement offset; a child scale cancels the carrier's scale so a model keeps its
file size. The emissive sign stays a saved mesh, because its emissive-strength channel drives a
document material: the tube's glowing primitive replaces the sign's quad and its bracket primitive
becomes a second saved mesh. The orrery, the wind instrument and the court shell are placements.
Run from the repository root after staging the pack under `Assets/Fetched/C1/temporal-lab/`,
one folder per GLB.
"""

from __future__ import annotations

import argparse
import copy
import hashlib
import io
import json
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import canonical_json as cj  # noqa: E402
import pack_integration as pack  # noqa: E402

ROOT = pack.ROOT
STEM = "temporal-lab"
STAGED = f"Fetched/C1/{STEM}"
# Probe node, then the model attached to it.
CARRIERS = [
    ("temporal-lab floor", "court-set"),
    ("temporal-lab rotating cube", "armillary"),
    ("temporal-lab reference cube", "armillary"),
    ("temporal-lab orbit sphere", "orbit-globe"),
    *[(f"temporal-lab pole {i}", "slender-mast") for i in range(5)],
    ("temporal-lab invalid cube", "split-flap-signal"),
]
SIGN = "temporal-lab emissive sign"
GLOW_MATERIAL = "Amber glow"
# Root placements; the wind instrument stands at the pack's suggested court position.
ROOT_PLACEMENTS = [("Orrery drive", "orrery-drive", None), ("Wind and escapement", "wind-and-escapement", (-5.3, 0.0, -4.9))]
ENVIRONMENT = {"file": "observatory-pass.hdr", "yaw": 0, "scale": 0.4, "faceSize": 256, "diffuseFaceSize": 32}


def staged_model(model: str) -> Path:
    return ROOT / "Assets" / pack.staged_uri(STEM, model)


def quat_rotate(q, v):
    x, y, z, w = q
    tx, ty, tz = 2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0])
    return (v[0] + w * tx + y * tz - z * ty, v[1] + w * ty + z * tx - x * tz, v[2] + w * tz + x * ty - y * tx)


def node_trs(node: dict):
    t = [float(v) for v in node.get("translation", [0, 0, 0])]
    r = [float(v) for v in node.get("rotation", [0, 0, 0, 1])]
    s = [float(v) for v in node.get("scale", [1, 1, 1])]
    return t, r, s


def probe_bottom(doc: dict, node: dict) -> list[float]:
    """World-space bottom centre of a saved probe at its rest pose."""
    t, r, s = node_trs(node)
    accessor = doc["accessors"][int(doc["meshes"][int(node["mesh"])]["primitives"][0]["attributes"]["POSITION"])]
    lo, hi = [float(v) for v in accessor["min"]], [float(v) for v in accessor["max"]]
    corners = []
    for corner in range(8):
        local = [(hi if corner >> k & 1 else lo)[k] * s[k] for k in range(3)]
        rotated = quat_rotate(r, local)
        corners.append([rotated[k] + t[k] for k in range(3)])
    minimum = [min(c[k] for c in corners) for k in range(3)]
    maximum = [max(c[k] for c in corners) for k in range(3)]
    return [(minimum[0] + maximum[0]) / 2, minimum[1], (minimum[2] + maximum[2]) / 2]


def visual_origin(doc: dict, node: dict, entry: dict) -> list[float]:
    """World position of the visual's origin: the probe's bottom centre plus the pack offset."""
    bottom = probe_bottom(doc, node)
    return [bottom[k] + entry["translation_gltf_m"][k] for k in range(3)]


def attach(doc: dict, carrier_index: int, name: str, model: str, origin: list[float]) -> None:
    """Attaches `model` beneath a carrier so its origin lands at the world position `origin`."""
    carrier = doc["nodes"][carrier_index]
    t, r, s = node_trs(carrier)
    if r != [0.0, 0.0, 0.0, 1.0]:
        raise SystemExit(f"{carrier['name']}: carriers must rest unrotated")
    local = [(origin[k] - t[k]) / s[k] for k in range(3)]
    inverse = None if s == [1.0, 1.0, 1.0] else [1.0 / v for v in s]
    child = pack.asset_node(name, pack.staged_uri(STEM, model), local, inverse)
    doc["nodes"].append(child)
    rebuilt = {"name": carrier["name"], "children": [cj.Number(str(len(doc["nodes"]) - 1))]}
    for key, value in carrier.items():
        if key not in ("name", "mesh", "children"):
            rebuilt[key] = value
    doc["nodes"][carrier_index] = rebuilt


def srgb_to_linear(value: float) -> float:
    return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4


def texture_mean(doc: dict, binary: bytes, primitive: dict) -> tuple[list[float], float, float]:
    """Area-weighted linear base colour, roughness and metallic of a primitive's textured surface."""
    from PIL import Image

    material = doc["materials"][primitive["material"]]

    def image(texture: dict):
        view = doc["bufferViews"][doc["images"][doc["textures"][texture["index"]]["source"]]["bufferView"]]
        data = binary[view.get("byteOffset", 0) : view.get("byteOffset", 0) + view["byteLength"]]
        return Image.open(io.BytesIO(data)).convert("RGB")

    base = image(material["pbrMetallicRoughness"]["baseColorTexture"])
    orm = image(material["pbrMetallicRoughness"]["metallicRoughnessTexture"])
    positions = pack.accessor_values(doc, binary, primitive["attributes"]["POSITION"])
    uvs = pack.accessor_values(doc, binary, primitive["attributes"]["TEXCOORD_0"])
    indices = [v[0] for v in pack.accessor_values(doc, binary, primitive["indices"])]
    totals, weight = [0.0] * 5, 0.0
    for i in range(0, len(indices), 3):
        a, b, c = (positions[j] for j in indices[i : i + 3])
        cross = [(b[1] - a[1]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[1] - a[1]),
                 (b[2] - a[2]) * (c[0] - a[0]) - (b[0] - a[0]) * (c[2] - a[2]),
                 (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])]
        area = math.sqrt(sum(v * v for v in cross)) / 2
        u = sum(uvs[j][0] for j in indices[i : i + 3]) / 3
        v = sum(uvs[j][1] for j in indices[i : i + 3]) / 3
        x = min(base.width - 1, max(0, int((u % 1.0) * base.width)))
        y = min(base.height - 1, max(0, int((v % 1.0) * base.height)))
        rgb = base.getpixel((x, y))
        packed = orm.getpixel((min(orm.width - 1, x * orm.width // base.width), min(orm.height - 1, y * orm.height // base.height)))
        sample = [srgb_to_linear(channel / 255) for channel in rgb] + [packed[1] / 255, packed[2] / 255]
        totals = [totals[k] + sample[k] * area for k in range(5)]
        weight += area
    mean = [value / weight for value in totals]
    return mean[:3], mean[3], mean[4]


def material_json(name: str, base, metallic, roughness, emissive, strength, double_sided) -> dict:
    return {
        "name": name,
        "pbrMetallicRoughness": {
            "baseColorFactor": [cj.float32(v) for v in base],
            "metallicFactor": cj.float32(metallic),
            "roughnessFactor": cj.float32(roughness),
        },
        "emissiveFactor": [cj.float32(v) for v in emissive],
        "alphaMode": "OPAQUE",
        "alphaCutoff": cj.float32(0.5),
        "doubleSided": double_sided,
        "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": cj.float32(strength)}},
    }


def sign_geometry(doc: dict, sign: dict, entry: dict):
    """Returns the tube's glowing and bracket primitives in the sign node's local space."""
    tube, binary = pack.read_glb(staged_model("workshop-tube"))
    primitives = tube["meshes"][0]["primitives"]
    names = [tube["materials"][p["material"]]["name"] for p in primitives]
    glow = primitives[names.index(GLOW_MATERIAL)]
    bracket = primitives[1 - names.index(GLOW_MATERIAL)]
    origin = visual_origin(doc, sign, entry)
    t, r, _ = node_trs(sign)
    inverse = [-r[0], -r[1], -r[2], r[3]]

    def place(position, normal, tangent):
        world = [position[k] + origin[k] - t[k] for k in range(3)]
        return quat_rotate(inverse, world), quat_rotate(inverse, normal), quat_rotate(inverse, tangent)

    return tube, binary, glow, bracket, place


def write_geometry(doc: dict, geometries: list[tuple[bytes, bytes, list, list]]) -> bytes:
    """Replaces the document's saved geometry with `geometries`, in the writer's layout."""
    animation_views = [v for v in doc["bufferViews"] if int(v["buffer"]) == 0]
    animation_accessors = [a for a in doc["accessors"] if int(doc["bufferViews"][int(a["bufferView"])]["buffer"]) == 0]
    if animation_views != doc["bufferViews"][: len(animation_views)]:
        raise SystemExit("animation buffer views must precede geometry views")
    views, accessors, content = list(animation_views), list(animation_accessors), b""
    for vertices, indices, minimum, maximum in geometries:
        first = len(views)
        views.append({"buffer": 1, "byteOffset": len(content), "byteLength": len(vertices), "byteStride": 48, "target": 34962})
        content += vertices
        views.append({"buffer": 1, "byteOffset": len(content), "byteLength": len(indices), "target": 34963})
        content += indices
        count = len(vertices) // 48
        for offset, kind in ((0, "VEC3"), (12, "VEC3"), (24, "VEC4"), (40, "VEC2")):
            accessor = {"bufferView": first, "byteOffset": offset, "componentType": 5126, "count": count, "type": kind}
            if offset == 0:
                accessor["min"] = [cj.float32(v) for v in minimum]
                accessor["max"] = [cj.float32(v) for v in maximum]
            accessors.append(accessor)
        accessors.append({"bufferView": first + 1, "byteOffset": 0, "componentType": 5125, "count": len(indices) // 4, "type": "SCALAR"})
    doc["bufferViews"], doc["accessors"] = views, accessors
    doc["buffers"][1]["byteLength"] = len(content)
    return content


def mesh_json(name: str, first_accessor: int, material: int) -> dict:
    return {"name": name, "primitives": [{
        "attributes": {"POSITION": first_accessor, "NORMAL": first_accessor + 1, "TANGENT": first_accessor + 2, "TEXCOORD_0": first_accessor + 3},
        "indices": first_accessor + 4, "material": material}]}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("pack", type=Path, help="the temporal-lab pack directory")
    args = parser.parse_args()
    scenes = ROOT / "Assets/Scenes"
    path = scenes / f"{STEM}.scene.gltf"
    doc = cj.loads(path.read_text(encoding="utf-8"))
    if pack.carries_set(doc, STAGED):
        raise SystemExit("the document already carries the orrery court")
    placements = json.loads((args.pack / "placements.json").read_text())
    by_name = {node["name"]: index for index, node in enumerate(doc["nodes"])}

    # Origins come from the saved probes, so compute them all before any primitive is removed.
    origins = {probe: visual_origin(doc, doc["nodes"][by_name[probe]], placements[model]) for probe, model in CARRIERS}
    sign_index = by_name[SIGN]
    sign = doc["nodes"][sign_index]
    old_material = int(doc["meshes"][int(sign["mesh"])]["primitives"][0]["material"])
    tube, binary, glow, bracket, place = sign_geometry(doc, sign, placements["workshop-tube"])
    for probe, model in CARRIERS:
        title = model.replace("-", " ").capitalize()
        attach(doc, by_name[probe], f"{probe} · {title}", model, origins[probe])

    glow_values = tube["materials"][glow["material"]]
    old = doc["materials"][old_material]
    base, roughness, metallic = texture_mean(tube, binary, bracket)
    doc["materials"] = [
        material_json(GLOW_MATERIAL, glow_values["pbrMetallicRoughness"]["baseColorFactor"],
                      glow_values["pbrMetallicRoughness"]["metallicFactor"],
                      glow_values["pbrMetallicRoughness"]["roughnessFactor"], glow_values["emissiveFactor"],
                      float(old["extensions"]["KHR_materials_emissive_strength"]["emissiveStrength"]), True),
        material_json("Tube brackets", [*base, 1.0], metallic, roughness, [0, 0, 0], 1, True),
    ]
    geometry = write_geometry(doc, [pack.pack_primitive(tube, binary, glow, place),
                                    pack.pack_primitive(tube, binary, bracket, place)])
    first = len(doc["accessors"]) - 10
    doc["meshes"] = [mesh_json(SIGN, first, 0), mesh_json(f"{SIGN} brackets", first + 5, 1)]
    sign["mesh"] = cj.Number("0")
    brackets = copy.deepcopy(sign)
    brackets["name"] = f"{SIGN} brackets"
    brackets["mesh"] = cj.Number("1")
    roots = doc["scenes"][0]["nodes"]
    doc["nodes"].append(brackets)
    roots.append(cj.Number(str(len(doc["nodes"]) - 1)))
    for title, model, translation in ROOT_PLACEMENTS:
        offset = translation or placements[model]["translation_gltf_m"]
        doc["nodes"].append(pack.asset_node(title, pack.staged_uri(STEM, model), offset))
        roots.append(cj.Number(str(len(doc["nodes"]) - 1)))

    pointer = f"/materials/{old_material}/extensions/KHR_materials_emissive_strength/emissiveStrength"
    for animation in doc["animations"]:
        for channel in animation["channels"]:
            target = channel["target"].get("extensions", {}).get("KHR_animation_pointer")
            if target and target["pointer"] == pointer:
                target["pointer"] = "/materials/0/extensions/KHR_materials_emissive_strength/emissiveStrength"
    for key in ("textures", "images", "samplers"):
        doc.pop(key, None)
    lmx = doc["extensions"]["LMX_scene"]
    environment = lmx["look"]["environment"]
    hdri_uri = f"{STAGED}/environment/{ENVIRONMENT['file']}"
    environment["hdri"] = {
        **pack.asset_reference(hdri_uri),
        "yaw": cj.float32(ENVIRONMENT["yaw"]), "scale": cj.float32(ENVIRONMENT["scale"]),
        "faceSize": cj.Number(str(ENVIRONMENT["faceSize"])), "diffuseFaceSize": cj.Number(str(ENVIRONMENT["diffuseFaceSize"])),
    }
    geometry_path = scenes / f"{STEM}.scene.geometry.bin"
    geometry_path.write_bytes(geometry)
    lmx["contentHashes"] = {geometry_path.name: hashlib.sha256(geometry).hexdigest()}
    textures = scenes / f"{STEM}.scene.textures"
    for image in sorted(textures.glob("*")) if textures.is_dir() else []:
        image.unlink()
    if textures.is_dir():
        textures.rmdir()
    path.write_text(cj.dumps(doc), encoding="utf-8")
    print(f"{path.name}: {len(CARRIERS)} carriers, {len(roots)} root nodes, {len(geometry)} geometry bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
