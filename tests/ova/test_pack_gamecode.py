import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/ova"))
from pack_gamecode import MODULES, VM_MAGIC, pack
from release_asset_policy import AssetPolicy


class GamecodePackageTest(unittest.TestCase):
    def test_refuses_to_package_models_without_a_reviewed_runtime_shader(self):
        policy = AssetPolicy.from_file()
        del policy.gamecode["scripts/ova_oa_gauntlet.shader"]
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            module = struct.pack("<I", VM_MAGIC[0]) + b"\0" * 28
            for name in MODULES:
                (root / f"{name}.qvm").write_bytes(module)
            output = root / "gamecode.pk3"
            with patch("pack_gamecode.AssetPolicy.from_file", return_value=policy):
                with self.assertRaisesRegex(ValueError, r"Missing runtime shader approval: scripts/ova_oa_gauntlet\.shader"):
                    pack(root, output)
            self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main()
