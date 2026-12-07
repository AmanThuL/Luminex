"""Shared helpers for rebuilding catalog scene documents around a staged scene-set asset pack.

Packs are staged under `Assets/Fetched/C1/<set>/<model>/<model>.glb` by `stage_asset_pack.py`.
These helpers read GLB geometry, pack primitives into the scene document's 48-byte vertex layout
and write asset-placement nodes that reference a staged model by URI and SHA-256.
"""

from __future__ import annotations

import hashlib
import json
import struct
from pathlib import Path

import canonical_json as cj

ROOT = Path(__file__).resolve().parents[2]
COMPONENTS = {"VEC2": 2, "VEC3": 3, "VEC4": 4, "SCALAR": 1}
INDEX_FORMATS = {5121: "B", 5123: "H", 5125: "I"}


def staged_uri(set_name: str, model: str) -> str:
    """Returns the Assets-relative URI of a staged model."""
    return f"Fetched/C1/{set_name}/{model}/{model}.glb"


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


def pack_primitive(doc: dict, binary: bytes, primitive: dict, place) -> tuple[bytes, bytes, list, list]:
    """Packs one primitive as interleaved 48-byte vertices and 32-bit indices.

    `place(position, normal, tangent)` maps each vertex into the document node's local space and
    returns the new position, normal and tangent xyz. Returns vertices, indices and position bounds.
    """
    attributes = primitive["attributes"]
    positions = accessor_values(doc, binary, attributes["POSITION"])
    normals = accessor_values(doc, binary, attributes["NORMAL"])
    tangents = accessor_values(doc, binary, attributes["TANGENT"])
    uvs = accessor_values(doc, binary, attributes["TEXCOORD_0"])
    packed = []
    for i in range(len(positions)):
        position, normal, tangent = place(positions[i], normals[i], tangents[i][:3])
        packed.append(struct.pack("<12f", *position, *normal, *tangent, tangents[i][3], *uvs[i]))
    vertices = b"".join(packed)
    indices = [value[0] for value in accessor_values(doc, binary, primitive["indices"])]
    stored = [struct.unpack_from("<3f", vertices, i * 48) for i in range(len(positions))]
    minimum = [min(p[k] for p in stored) for k in range(3)]
    maximum = [max(p[k] for p in stored) for k in range(3)]
    return vertices, struct.pack(f"<{len(indices)}I", *indices), minimum, maximum


def model_bounds(doc: dict) -> tuple[list[float], list[float]]:
    """Returns the union of every primitive's POSITION bounds, ignoring node transforms."""
    minimum, maximum = [float("inf")] * 3, [float("-inf")] * 3
    for mesh in doc["meshes"]:
        for primitive in mesh["primitives"]:
            accessor = doc["accessors"][primitive["attributes"]["POSITION"]]
            minimum = [min(a, b) for a, b in zip(minimum, accessor["min"])]
            maximum = [max(a, b) for a, b in zip(maximum, accessor["max"])]
    return minimum, maximum


def asset_reference(uri: str) -> dict:
    digest = hashlib.sha256((ROOT / "Assets" / uri).read_bytes()).hexdigest()
    return {"uri": uri, "sha256": digest}


def asset_node(name: str, uri: str, translation, scale=None, rotation=None) -> dict:
    """Returns an enabled asset-placement node, omitting identity components as the writer does."""
    node = {"name": name}
    if any(float(v) != 0.0 for v in translation):
        node["translation"] = [cj.float32(v) for v in translation]
    if rotation is not None and [float(v) for v in rotation] != [0.0, 0.0, 0.0, 1.0]:
        node["rotation"] = [cj.float32(v) for v in rotation]
    if scale is not None:
        node["scale"] = [cj.float32(v) for v in scale]
    node["extensions"] = {"LMX_scene": {"enabled": True, "asset": asset_reference(uri)}}
    return node


def node_trs(node: dict):
    """Returns a document node's translation, rotation quaternion (xyzw) and scale as floats."""
    t = [float(v) for v in node.get("translation", [0, 0, 0])]
    r = [float(v) for v in node.get("rotation", [0, 0, 0, 1])]
    s = [float(v) for v in node.get("scale", [1, 1, 1])]
    return t, r, s


def quat_rotate(q, v):
    x, y, z, w = q
    tx, ty, tz = 2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0])
    return (v[0] + w * tx + y * tz - z * ty, v[1] + w * ty + z * tx - x * tz, v[2] + w * tz + x * ty - y * tx)


def attach(doc: dict, carrier_index: int, name: str, uri: str, origin: list[float]) -> None:
    """Turns a saved node into a carrier of `uri`, whose origin lands at the world point `origin`.

    The carrier keeps its name, pose and extensions but loses its mesh; a child scale cancels the
    carrier's scale so the model keeps its file size.
    """
    carrier = doc["nodes"][carrier_index]
    t, r, s = node_trs(carrier)
    if r != [0.0, 0.0, 0.0, 1.0]:
        raise SystemExit(f"{carrier['name']}: carriers must rest unrotated")
    local = [(origin[k] - t[k]) / s[k] for k in range(3)]
    inverse = None if s == [1.0, 1.0, 1.0] else [1.0 / v for v in s]
    doc["nodes"].append(asset_node(name, uri, local, inverse))
    rebuilt = {"name": carrier["name"], "children": [cj.Number(str(len(doc["nodes"]) - 1))]}
    for key, value in carrier.items():
        if key not in ("name", "mesh", "children"):
            rebuilt[key] = value
    doc["nodes"][carrier_index] = rebuilt


def write_geometry(doc: dict, geometries: list[tuple[bytes, bytes, list, list]]) -> bytes:
    """Replaces the document's saved geometry with `geometries`, in the writer's layout.

    Animation views and accessors (buffer 0) are kept first; each geometry becomes a 48-byte
    vertex view, a 32-bit index view and five accessors. Returns the new geometry buffer bytes.
    """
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
    """Returns a one-primitive mesh over the five accessors `write_geometry` emits per geometry."""
    return {"name": name, "primitives": [{
        "attributes": {"POSITION": first_accessor, "NORMAL": first_accessor + 1, "TANGENT": first_accessor + 2, "TEXCOORD_0": first_accessor + 3},
        "indices": first_accessor + 4, "material": material}]}


def carries_set(doc: dict, staged: str) -> bool:
    """Whether any asset node already references a model staged under `staged`."""
    return any(staged in n["extensions"]["LMX_scene"].get("asset", {}).get("uri", "") for n in doc["nodes"])
