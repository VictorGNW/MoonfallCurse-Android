"""Synthetic-only integration checks for the compiler shipped with Forge."""

import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path


def inventory_source(source):
    data = source.encode()
    def digest(seed):
        for byte in data:
            seed = ((seed ^ byte) * 1099511628211) & ((1 << 64) - 1)
        return f"0x{seed or 1:016x}"
    return {"stage": "vertex", "source_id": digest(1469598103934665603),
            "secondary_hash": digest(1099511628211 ^ len(data)),
            "source_size": len(data), "source": source}


@unittest.skipUnless(os.environ.get("TRIAEVUM_TEST_SHADER_COMPILER"), "requires built shader compiler")
class ShaderCompilerTests(unittest.TestCase):
    def test_renderer_builtin_and_disk_accounting(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            cache = root / "cache"
            manifest = root / "prepared.json"
            def prepare():
                subprocess.run([os.environ["TRIAEVUM_TEST_SHADER_COMPILER"],
                    "--prepare-renderer-cache", str(cache), "--manifest", str(manifest)],
                    check=True, capture_output=True, timeout=60)
                return json.loads(manifest.read_text())
            cold = prepare()
            self.assertGreaterEqual(cold["modules"], 72)
            self.assertEqual(cold["builtin_hits"], cold["modules"])
            self.assertEqual(cold["compiled"], 0)
            self.assertEqual(cold["writes"], 0)
            self.assertEqual(cold["write_failed"], 0)
            self.assertFalse(cold["game_booted"])
            warm = prepare()
            for receipt in (cold, warm):
                self.assertEqual(receipt["hits"], cold["modules"])
                self.assertEqual(receipt["hits"], receipt["disk_hits"] + receipt["builtin_hits"])
                self.assertEqual(receipt["compiled"], 0)
                self.assertEqual(receipt["writes"], 0)

    def test_multibatch_pack_order_across_worker_counts_and_cache_restart(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            inventory = root / "input.json"
            shaders = [inventory_source(
                f"#version 450\nvoid main(){{gl_Position=vec4({i}.0,0,0,1);}}\n") for i in range(67)]
            inventory.write_text(json.dumps({"format": "oot3d_pica_effective_shader_inventory_v1",
                "descriptor_schema_version": 3, "shaders": shaders}))

            def prepare(name, jobs, cache):
                pack, manifest = root / (name + ".o3ps"), root / (name + ".json")
                subprocess.run([os.environ["TRIAEVUM_TEST_SHADER_COMPILER"],
                    "--inventory", str(inventory), "--compile-cache", str(root / cache),
                    "--jobs", str(jobs), "--pack", str(pack), "--manifest", str(manifest)],
                    check=True, capture_output=True, timeout=60)
                report = json.loads(manifest.read_text())
                return pack.read_bytes(), report["shaders"], report["compilation"]["cache"]

            serial = prepare("serial", 1, "cache1")
            parallel = prepare("parallel", 3, "cache2")
            warm = prepare("warm", 2, "cache2")
            self.assertEqual(serial[:2], parallel[:2])
            self.assertEqual(serial[:2], warm[:2])
            self.assertGreaterEqual(serial[2]["compiled"], len(shaders))
            self.assertEqual(parallel[2]["compiled"], serial[2]["compiled"])
            self.assertEqual(warm[2]["hits"], serial[2]["compiled"])
            self.assertEqual(warm[2]["compiled"], 0)

    def test_compile_cache_restart_damage_and_failed_publication(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            inventory, cache = root / "input.json", root / "cache"
            pack, manifest = root / "out.o3ps", root / "prepared.json"
            def prepare(source, success=True):
                inventory.write_text(json.dumps({"format": "oot3d_pica_effective_shader_inventory_v1",
                    "descriptor_schema_version": 3, "shaders": [inventory_source(source)]}))
                result = subprocess.run([os.environ["TRIAEVUM_TEST_SHADER_COMPILER"],
                    "--inventory", str(inventory), "--compile-cache", str(cache),
                    "--pack", str(pack), "--manifest", str(manifest)],
                    capture_output=True, timeout=60)
                self.assertEqual(result.returncode == 0, success, result.stderr)
                return json.loads(manifest.read_text())["compilation"]["cache"]
            valid = "#version 450\nvoid main(){gl_Position=vec4(0,0,0,1);}\n"
            cold = prepare(valid)
            self.assertGreater(cold["compiled"], 0)
            original = pack.read_bytes()
            warm = prepare(valid)
            self.assertEqual(warm["hits"], cold["compiled"])
            self.assertEqual(warm["compiled"], 0)
            self.assertEqual(pack.read_bytes(), original)
            next((cache / "spirv-v2").glob("*.spvc")).write_bytes(b"damaged")
            repaired = prepare(valid)
            self.assertEqual(repaired["compiled"], 1)
            self.assertEqual(repaired["rejected"], 1)
            self.assertEqual(repaired["hits"], cold["compiled"] - 1)
            self.assertEqual(pack.read_bytes(), original)
            receipt = manifest.read_bytes()
            prepare("#version 450\nnot valid glsl\n", success=False)
            self.assertEqual(pack.read_bytes(), original)
            self.assertEqual(manifest.read_bytes(), receipt)
            self.assertFalse(list(root.glob("*.tmp")))

    def test_renderer_sources_included_deduplicated_and_diagnostic_independent(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            inventory = root / "input.json"
            inventory.write_text(json.dumps({"format": "oot3d_pica_effective_shader_inventory_v1",
                "descriptor_schema_version": 3, "shaders": [inventory_source(
                    "#version 450\nvoid main(){gl_Position=vec4(0,0,0,1);}\n")]}))
            def compile(name, inputs, diagnostic):
                env = dict(os.environ, TRIAEVUM_GUIDE_DIAGNOSTIC_VIEW=str(diagnostic))
                pack = root / (name + ".o3ps")
                manifest = root / (name + ".json")
                merged = root / (name + "-merged.json")
                command = [os.environ["TRIAEVUM_TEST_SHADER_COMPILER"], "--pack", str(pack),
                           "--manifest", str(manifest), "--merged-inventory", str(merged)]
                for path in inputs:
                    command.extend(("--inventory", str(path)))
                subprocess.run(command, check=True, capture_output=True, timeout=60, env=env)
                return pack.read_bytes(), json.loads(manifest.read_text()), merged
            first, report, merged = compile("first", [inventory], 0)
            self.assertEqual(report["shader_count"], 3)
            self.assertEqual(report["renderer_sources_added"], 2)
            sources = json.loads(merged.read_text())["shaders"]
            scanout = [value for value in sources if "physical_scanout" in value["source"]]
            self.assertEqual(len(scanout), 1)
            self.assertIn("oot3d_guide_diagnostic_mode = 0;", scanout[0]["source"])
            second, _, _ = compile("diagnostic-env", [inventory], 7)
            self.assertEqual(first, second)
            reused, report, _ = compile("merged", [inventory, merged, merged], 4)
            self.assertEqual(first, reused)
            self.assertEqual(report["renderer_sources_added"], 0)


if __name__ == "__main__":
    unittest.main()
