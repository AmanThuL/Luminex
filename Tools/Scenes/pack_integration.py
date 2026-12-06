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


def asset_node(name: str, uri: str, translation, scale=None) -> dict:
    """Returns an enabled asset-placement node, omitting a zero translation as the writer does."""
    node = {"name": name}
    if any(float(v) != 0.0 for v in translation):
        node["translation"] = [cj.float32(v) for v in translation]
    if scale is not None:
        node["scale"] = [cj.float32(v) for v in scale]
    node["extensions"] = {"LMX_scene": {"enabled": True, "asset": asset_reference(uri)}}
    return node


def carries_set(doc: dict, staged: str) -> bool:
    """Whether any asset node already references a model staged under `staged`."""
    return any(staged in n["extensions"]["LMX_scene"].get("asset", {}).get("uri", "") for n in doc["nodes"])
