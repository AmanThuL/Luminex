"""Stage asset packs one model per folder, and refuse packs that fail the checker."""
from __future__ import annotations

import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Scenes"))
import check_asset_pack  # noqa: E402
import stage_asset_pack  # noqa: E402


def _glb(alpha_mode: str) -> bytes:
    doc = {
        "asset": {"version": "2.0"},
        "accessors": [{"count": 300}, {"count": 4}],
        "meshes": [{"name": "m", "primitives": [{"indices": 0, "material": 0, "attributes": {
            "POSITION": 1, "NORMAL": 1, "TANGENT": 1, "TEXCOORD_0": 1}}]}],
        "materials": [{"name": "a", "alphaMode": alpha_mode}],
    }
    text = json.dumps(doc).encode()
    text += b" " * (-len(text) % 4)
    header = struct.pack("<II", 2, 20 + len(text)) + struct.pack("<II", len(text), 0x4E4F534A)
    return b"glTF" + header + text


def _pack(root: Path, alpha_mode: str) -> Path:
    pack = root / "light-lab"
    (pack / "models").mkdir(parents=True)
    (pack / "environment").mkdir()
    for stem in ("ewer", "finial"):
        (pack / "models" / f"{stem}.glb").write_bytes(_glb(alpha_mode))
    (pack / "environment" / "sky.hdr").write_bytes(b"#?RADIANCE\n\n-Y 2 +X 4\n")
    placements = {stem: {"kind": "small goods", "placements": 1} for stem in ("ewer", "finial")}
    (pack / "placements.json").write_text(json.dumps(placements))
    return pack


class StageAssetPackTests(unittest.TestCase):
    def setUp(self) -> None:
        self.budgets = json.loads(check_asset_pack.BUDGETS.read_text())

    def test_each_model_gets_its_own_folder_and_environment_maps_are_shared(self) -> None:
        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            pack = _pack(root, "OPAQUE")
            staged = stage_asset_pack.stage_pack(pack, "light-lab", root / "out", self.budgets)
            expected = [root / "out/light-lab/ewer/ewer.glb", root / "out/light-lab/finial/finial.glb"]
            self.assertEqual(staged, expected)
            self.assertTrue(all(path.is_file() for path in expected))
            self.assertTrue((root / "out/light-lab/environment/sky.hdr").is_file())

    def test_a_pack_that_fails_the_checker_stages_nothing(self) -> None:
        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            pack = _pack(root, "BLEND")
            with self.assertRaisesRegex(ValueError, "OPAQUE or MASK"):
                stage_asset_pack.stage_pack(pack, "light-lab", root / "out", self.budgets)
            self.assertFalse((root / "out").exists())


if __name__ == "__main__":
    unittest.main()
