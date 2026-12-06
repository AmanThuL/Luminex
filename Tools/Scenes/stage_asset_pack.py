#!/usr/bin/env python3
"""Stage a checked scene-set asset pack under Assets/Fetched/C1/<set>/ for local integration.

Each `models/<stem>.glb` is copied to `<set>/<stem>/<stem>.glb`, one folder per model, because
the engine looks for a model's baked mip chain at `<model dir>/Baked/image<N>.dds` and two models
in one folder would collide. Environment maps are copied to `<set>/environment/`. The pack must
pass `check_asset_pack.py` first; a failing pack stages nothing. With `--texture-bake`, every
staged model's base-color and normal images are baked the way `xmake setup` bakes Sponza.
"""

from __future__ import annotations

import argparse
import filecmp
import json
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import bake_gltf_textures  # noqa: E402
import check_asset_pack  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_DESTINATION = ROOT / "Assets/Fetched/C1"


def copy_if_changed(source: Path, target: Path) -> bool:
    """Copies `source` to `target` unless an identical file is already there."""
    if target.is_file() and filecmp.cmp(source, target, shallow=False):
        return False
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, target)
    return True


def stage_pack(pack: Path, set_name: str, destination: Path, budgets: dict) -> list[Path]:
    """Checks then stages `pack`. Returns the staged model paths; raises ValueError on a bad pack."""
    problems, _ = check_asset_pack.check_pack(pack, set_name, budgets)
    if problems:
        raise ValueError("\n".join(problems))
    root = destination / set_name
    models = []
    for model in sorted((pack / "models").glob("*.glb")):
        target = root / model.stem / model.name
        copy_if_changed(model, target)
        models.append(target)
    for environment in sorted((pack / "environment").glob("*.hdr")):
        copy_if_changed(environment, root / "environment" / environment.name)
    return models


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("pack", type=Path, help="pack directory")
    parser.add_argument("--set", dest="set_name", help="set name; defaults to the directory name")
    parser.add_argument("--destination", type=Path, default=DEFAULT_DESTINATION,
                        help="staging root (default: Assets/Fetched/C1)")
    parser.add_argument("--texture-bake", help="TextureBake binary; bakes mips when given")
    args = parser.parse_args()
    set_name = args.set_name or args.pack.resolve().name
    budgets = json.loads(check_asset_pack.BUDGETS.read_text())
    try:
        models = stage_pack(args.pack, set_name, args.destination, budgets)
    except ValueError as error:
        for problem in str(error).splitlines():
            print(f"error: {problem}", file=sys.stderr)
        print(f"{set_name}: asset pack check failed; nothing staged", file=sys.stderr)
        return 1
    print(f"{set_name}: staged {len(models)} models")
    if args.texture_bake:
        for model in models:
            baked, skipped = bake_gltf_textures.bake_gltf_textures(model, args.texture_bake)
            print(f"{model.name}: {baked} baked, {skipped} already current")
    return 0


if __name__ == "__main__":
    sys.exit(main())
