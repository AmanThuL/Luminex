"""Run the asset-pack checker's self-test so hosted CI keeps it working."""
from __future__ import annotations

import subprocess
import sys
import unittest
from pathlib import Path

TOOL = Path(__file__).resolve().parents[1] / "Scenes" / "check_asset_pack.py"


class AssetPackCheckerTests(unittest.TestCase):
    def test_checker_passes_its_selftest(self) -> None:
        result = subprocess.run([sys.executable, str(TOOL), "--selftest"], capture_output=True,
                                text=True, timeout=60)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
