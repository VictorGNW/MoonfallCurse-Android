import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile

from tools.android import mm3d_test_inputs as inputs


class TestInputs(unittest.TestCase):
    def test_embedded_registry_needs_all_files_and_shards(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            source = work / "desktop" / "source"
            source.mkdir(parents=True)
            archive = source / "build.zip"
            with zipfile.ZipFile(archive, "w") as out:
                for name in inputs.REGISTRY:
                    out.writestr("generated/" + name, "sample")
                out.writestr("elsewhere/shard_01.cpp", "wrong")
            self.assertIsNone(inputs.embedded_registry(work, source.parent))
            with zipfile.ZipFile(archive, "a") as out:
                out.writestr("generated/shard_01.cpp", "right")
            root = inputs.embedded_registry(work, source.parent)
            self.assertEqual((root / "generated/shard_01.cpp").read_text(), "right")
            self.assertFalse((root / "elsewhere").exists())

    def test_relocated_asset_checks_downloaded_bytes(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            digest = inputs.ARCHIVES["registry"][1]
            url = "https://github.com/VictorGNW/MoonfallCurse-Android/releases/download/new/a32.zip"

            def respond(_, target):
                target.write_text(json.dumps([{"assets": [
                    {"digest": "sha256:" + digest, "browser_download_url": url}]}]))

            with patch.object(inputs, "download", respond):
                self.assertEqual(inputs.release_registry(work, digest), url)
                with self.assertRaisesRegex(ValueError, "rule-D8"):
                    inputs.release_registry(work, "0" * 64)
                with self.assertRaisesRegex(ValueError, "Unexpected SHA-256"):
                    inputs.unpack(work, "registry")
