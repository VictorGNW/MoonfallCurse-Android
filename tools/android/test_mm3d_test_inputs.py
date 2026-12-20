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
            (source / "another.zip").write_bytes(archive.read_bytes())
            with self.assertRaisesRegex(ValueError, "Ambiguous A32"):
                inputs.embedded_registry(work, source.parent)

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

    def test_catalogue_translation_checks_every_member_offline(self):
        from hashlib import sha256
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive = root / "verified-translated.zip"
            title = {"plugin": {"sha256": "plugin"}, "inputs": {"code": {"sha256": "code"}},
                     "translator_identity_sha256": "translator"}
            for contents in (b"source", b"changed"):
                with zipfile.ZipFile(archive, "w") as out:
                    out.writestr("source.cpp", contents)
                    out.writestr("TITLE_SOURCE_MANIFEST.json", json.dumps({
                        "format": "triaevum_translated_title_source_v1",
                        "files": {"source.cpp": sha256(b"source").hexdigest()},
                        "build": {"plugin_sha256": "plugin", "code_sha256": "code", "program_sha256": "program",
                                  "translator_identity_sha256": "translator"}}))
                title["sources"] = [{"path": archive.name, "bytes": archive.stat().st_size,
                                     "sha256": inputs.sha256_file(archive)}]
                if contents == b"source":
                    folder = inputs.translated_sources(root, root, [title, title])
                    self.assertEqual((folder / "source.cpp").read_bytes(), contents)
                else:
                    with self.assertRaisesRegex(ValueError, "Invalid translated source member"):
                        inputs.translated_sources(root, root, [title])

    def test_missing_digest_requires_exact_name_and_verified_bytes(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            name = "Moonfall-Curse-Android-a32-source.zip"
            url = "https://github.com/VictorGNW/MoonfallCurse-Android/releases/download/new/" + name

            def respond(location, target):
                assets = [{"name": name, "browser_download_url": url}] if "VictorGNW" in location else []
                target.write_text(json.dumps([{"assets": assets}]))

            with patch.object(inputs, "download", respond):
                self.assertEqual(inputs.release_registry(work, inputs.ARCHIVES["registry"][1]), url)
            with patch.object(inputs, "download") as download:
                with self.assertRaisesRegex(ValueError, "Unexpected SHA-256"):
                    inputs.prepare(work / "out", work / "releases.json")
                download.assert_not_called()
