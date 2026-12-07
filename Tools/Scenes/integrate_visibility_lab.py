#!/usr/bin/env python3
"""Rebuild the VisibilityLab document around the sentinel field pack.

The generator keeps its population, seed and creation order and gains the ground layout, the
pack's terrace grade and a mesh palette: the eight sentinel statues and four field props drawn in
the field, the screen wall then the partition wall for `--lab-occluders`, and the survey marker at
the five boundary probes. The excavation and the unique commander take their pack placements. Every pack
reference is optional, so a checkout without the pack still loads the lab with its original
primitives and neutral sky. The look becomes a low sun on the existing Key/Fill/Rim rig under the
pack's mountain sky. Camera and rail are unchanged. Run from the repository root after staging the
pack under `Assets/Fetched/C1/visibility-lab/`, one folder per GLB.
"""

from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import canonical_json as cj  # noqa: E402
import pack_integration as pack  # noqa: E402

ROOT = pack.ROOT
STEM = "visibility-lab"
GENERATOR = "visibility-lab"
# Statues first, then props; the generator sorts them by material into its surface classes.
PALETTE = ["sentinel-herald", "sentinel-reed", "sentinel-wicker", "sentinel-fold", "sentinel-net",
           "sentinel-sun", "sentinel-gate", "sentinel-pinion", "field-prop-urn-collared",
           "field-prop-urn-ribbed", "field-prop-standard-net", "field-prop-standard-sun"]
WALLS = ["screen-wall", "partition-wall"]
MARKER = "survey-marker"
PLACEMENTS = [("Excavation", "excavation-set"), ("Commander", "sentinel-commander")]
ENVIRONMENT = {"file": "observatory-pass.hdr", "yaw": 0, "scale": 0.72, "faceSize": 256, "diffuseFaceSize": 32}
# Low sun: the Key becomes a warm sun from the east, a little behind the rail's start, at a grazing
# elevation, side-lighting the ranks the rail and the review camera look along; Fill and Rim keep
# their directions as cool sky light. The one scene-wide shadow map spans the whole excavation, so
# the ranks' long shadows stay soft. Colours are linear RGB; the sky scale controls the diffuse fill.
SUN_TRAVEL_XZ = (-0.94, -0.34)
SUN_ELEVATION_DEGREES = 12.0
LIGHTS = {"Key": ([1.0, 0.92, 0.82], 4.8), "Fill": ([0.55, 0.65, 0.85], 0.08), "Rim": ([0.7, 0.75, 0.85], 0.12)}
EXPOSURE_EV = 0.0


def optional_reference(model: str) -> dict:
    return {**pack.asset_reference(pack.staged_uri(STEM, model)), "optional": True}


def sun_rotation(travel_xz: tuple[float, float], elevation_degrees: float) -> list:
    """Returns a yaw-then-pitch quaternion (xyzw) whose -Z travels along `travel_xz`, descending."""
    yaw = math.atan2(-travel_xz[0], -travel_xz[1])
    pitch = -math.radians(elevation_degrees)
    cy, sy, cp, sp = math.cos(yaw / 2), math.sin(yaw / 2), math.cos(pitch / 2), math.sin(pitch / 2)
    # q = yaw about +Y, then pitch about +X.
    return [cy * sp, sy * cp, -sy * sp, cy * cp]


def generator_params(grade: dict, instances, occluders) -> dict:
    return {
        "instances": instances,
        "occluders": occluders,
        "layout": "ground",
        "gradeStep": cj.Number(repr(float(grade["step_height_m"]))),
        "gradeBreaks": [cj.Number(repr(float(value))) for value in grade["breaks_s_m"]],
        "palette": [optional_reference(model) for model in PALETTE],
        "walls": [optional_reference(model) for model in WALLS],
        "marker": [optional_reference(MARKER)],
    }


def retune_look(doc: dict, by_name: dict) -> None:
    lmx = doc["extensions"]["LMX_scene"]
    look = lmx["look"]
    look["exposure"]["ev"] = cj.float32(EXPOSURE_EV)
    hdri_uri = f"Fetched/C1/{STEM}/environment/{ENVIRONMENT['file']}"
    look["environment"]["hdri"] = {
        **pack.asset_reference(hdri_uri), "optional": True,
        "yaw": cj.float32(ENVIRONMENT["yaw"]), "scale": cj.float32(ENVIRONMENT["scale"]),
        "faceSize": cj.Number(str(ENVIRONMENT["faceSize"])),
        "diffuseFaceSize": cj.Number(str(ENVIRONMENT["diffuseFaceSize"])),
    }
    key = doc["nodes"][by_name["Key"]]
    key["rotation"] = [cj.float32(v) for v in sun_rotation(SUN_TRAVEL_XZ, SUN_ELEVATION_DEGREES)]
    for light in doc["extensions"]["KHR_lights_punctual"]["lights"]:
        colour, intensity = LIGHTS[light["name"]]
        light["color"] = [cj.float32(v) for v in colour]
        light["intensity"] = cj.float32(intensity)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("pack", type=Path, help="the visibility-lab pack directory")
    args = parser.parse_args()
    path = ROOT / "Assets/Scenes" / f"{STEM}.scene.gltf"
    doc = cj.loads(path.read_text(encoding="utf-8"))
    if pack.carries_set(doc, f"Fetched/C1/{STEM}"):
        raise SystemExit("the document already carries the sentinel field")
    by_name = {node["name"]: index for index, node in enumerate(doc["nodes"])}
    generator = doc["nodes"][by_name["VisibilityLab"]]["extensions"]["LMX_scene"]["generator"]
    if generator["name"] != GENERATOR or set(generator["params"]) != {"instances", "occluders"}:
        raise SystemExit("the VisibilityLab generator already carries a layout or palette")
    placements = json.loads((args.pack / "placements.json").read_text())
    if {name for name, entry in placements.items() if entry["kind"] == "palette"} != set(PALETTE):
        raise SystemExit("the pack's rank palette does not match the generator's twelve slots")
    grade = json.loads((args.pack / "terrain-grade.json").read_text())
    params = generator["params"]
    generator["params"] = generator_params(grade, params["instances"], params["occluders"])

    for title, model in PLACEMENTS:
        entry = placements[model]
        if entry["placements"] != 1:
            raise SystemExit(f"expected one {model} placement")
        node = pack.asset_node(title, pack.staged_uri(STEM, model), entry["translation_gltf_m"], entry.get("scale"))
        node["extensions"]["LMX_scene"]["asset"]["optional"] = True
        doc["nodes"].append(node)
        doc["scenes"][0]["nodes"].append(cj.Number(str(len(doc["nodes"]) - 1)))

    retune_look(doc, by_name)
    path.write_text(cj.dumps(doc), encoding="utf-8")
    print(f"{path.name}: {len(PALETTE)} palette models, {len(WALLS)} walls, grade {grade['breaks_s_m']}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
