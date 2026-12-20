#!/usr/bin/env python3
"""Tests of the Android release recipe (android_release.py): nothing is built."""
from contextlib import redirect_stderr
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
import sys
import subprocess
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
import android_release  # noqa: E402
from android_release import SIGNING_VARIABLES, main, recipe  # noqa: E402

ARGS = dict(ndk=Path("/ndk"), work=Path("/work"), translated_sources=Path("/sources"),
            reference_package=Path("/reference"), source_commit="a" * 40, windows=False,
            a32_registry=Path("/overlay_r18"),
            rustflags="-C\x1flink-arg=-Wl,-z,max-page-size=16384")


def steps(title, environ=None):
    return {step: (command, extra) for step, command, extra in recipe(title, environ=environ or {}, **ARGS)}


class AndroidReleaseRecipeTests(unittest.TestCase):
    def test_isolated_test_never_builds_release_or_accepts_publisher_keys(self):
        plan = recipe("mm3d", environ={}, isolated_test=True, **ARGS)
        self.assertIn(":app:assembleMcDebug", plan[-1][1])
        self.assertIn("-PtriaevumIsolatedTest=true", plan[-1][1])
        self.assertNotIn("--sign", plan[-2][1])
        for key in (*SIGNING_VARIABLES, "TRIAEVUM_RELEASE_SIGNING_KEY"):
            with self.assertRaises(ValueError):
                recipe("mm3d", environ={key: "dummy"}, isolated_test=True, **ARGS)
        with self.assertRaises(ValueError):
            recipe("oot3d", environ={}, isolated_test=True, **ARGS)

    def test_prebuilt_registry_only_allowed_in_isolated_mm3d(self):
        provider = Path("/test/libmm3d_registry_052.so")
        args = dict(ARGS, a32_registry=None, test_registry_provider=provider)
        plan = {step: command for step, command, _ in recipe("mm3d", environ={}, isolated_test=True, **args)}
        self.assertIn(f"-DTRIAEVUM_MM3D_TEST_REGISTRY={provider}", plan["runtime configure"])
        self.assertIn("oot3d_native_game", plan["runtime build"])
        self.assertIn(str(provider), plan["stage"])
        self.assertIn(":app:assembleMcDebug", plan["apk"])
        with self.assertRaises(ValueError):
            recipe("mm3d", environ={}, **args)
        with self.assertRaises(ValueError):
            recipe("mm3d", environ={}, isolated_test=True, test_registry_provider=provider, **ARGS)

    def test_mc_recipe(self):
        result = steps("mm3d")
        self.assertIn("-DTRIAEVUM_ANDROID_TITLE=mm3d", result["title configure"][0])
        self.assertIn("-DTRIAEVUM_ANDROID_TITLE_OPTIMIZATION=1", result["title configure"][0])
        self.assertEqual(result["forge build"][0][-2:], ["--features", "title-mm3d"])
        self.assertIn(":app:assembleMcRelease", result["apk"][0])
        self.assertIn("-PtriaevumUnsignedReleaseCandidate=true", result["apk"][0])
        package = result["forge package"][0]
        self.assertEqual(package[package.index("--title") + 1], "mm3d")
        self.assertNotIn("--sign", package)

    def test_mc_runtime_compiles_the_rule_d8_registry(self):
        self.assertIn(f"-DOOT3D_A32_AOT_GENERATED_DIR={Path('/overlay_r18')}", steps("mm3d")["runtime configure"][0])
        self.assertFalse(any("OOT3D_A32_AOT_GENERATED_DIR" in arg for arg in steps("oot3d")["runtime configure"][0]))
        with self.assertRaisesRegex(ValueError, "a32-registry"):
            recipe("mm3d", environ={}, **dict(ARGS, a32_registry=None))

    def test_eot_recipe_has_no_forge_features(self):
        result = steps("oot3d")
        self.assertIn("-DTRIAEVUM_ANDROID_TITLE=oot3d", result["title configure"][0])
        self.assertNotIn("--features", result["forge build"][0])
        self.assertIn(":app:assembleEotRelease", result["apk"][0])

    def test_signing_only_from_the_environment(self):
        environ = {name: "x" for name in SIGNING_VARIABLES}
        environ["TRIAEVUM_RELEASE_SIGNING_KEY"] = "k"
        result = steps("oot3d", environ)
        self.assertNotIn("-PtriaevumUnsignedReleaseCandidate=true", result["apk"][0])
        self.assertIn("--sign", result["forge package"][0])
        partial = dict(environ)
        del partial["TRIAEVUM_ANDROID_KEY_PASS"]
        self.assertIn("-PtriaevumUnsignedReleaseCandidate=true", steps("oot3d", partial)["apk"][0])

    def test_only_the_permanent_apk_certificate_is_accepted(self):
        expected = "a" * 64
        line = "Signer #1 certificate SHA-256 digest: "
        for output in (line + "b" * 64, line + expected + "\n" + line + expected, ""):
            with self.subTest(output=output):
                verified = subprocess.CompletedProcess([], 0, stdout=output)
                with patch("android_release.subprocess.run", return_value=verified):
                    with self.assertRaisesRegex(ValueError, "exactly one signer"):
                        android_release.verify_apk("apksigner", Path("moonfall-release.apk"), expected)

    def test_local_preflight(self):
        with TemporaryDirectory() as temp, patch("android_release.subprocess.run") as execute, \
                patch("android_release.shutil.which", return_value="found"):
            root = Path(temp)
            argv = ["--check", "--title", "mm3d", "--work", temp, "--ndk", temp,
                    "--translated-sources", temp, "--a32-registry", temp,
                    "--reference-package", temp, "--source-commit", "a" * 40]
            env = {name: "private-value" for name in SIGNING_VARIABLES}
            env["TRIAEVUM_ANDROID_KEYSTORE"] = str(root / "private-store")
            env["TRIAEVUM_RELEASE_SIGNING_KEY"] = str(root / "private-key")
            with patch.dict("os.environ", env, clear=True):
                errors = StringIO()
                with redirect_stderr(errors), self.assertRaises(SystemExit):
                    main(argv)
                for label in ("--ndk", "--a32-registry", "--translated-sources", "--reference-package",
                              "TRIAEVUM_RELEASE_SIGNING_KEY", "TRIAEVUM_ANDROID_KEYSTORE"):
                    self.assertIn(label, errors.getvalue())
                self.assertNotIn("private-", errors.getvalue())
                for relative in ("build/cmake/android.toolchain.cmake", "registry.cpp", "oot3d_a32_generated.h",
                                 "oot3d_a32_true_aot_generated.h", "oot3d_a32_true_aot_generated.cpp",
                                 "TITLE_SOURCE_MANIFEST.json", "docs/release-manifest.json",
                                 "private-store", "private-key"):
                    (root / relative).parent.mkdir(parents=True, exist_ok=True)
                    (root / relative).touch()
                self.assertEqual(main(argv), 0)
                with patch.dict("os.environ", TRIAEVUM_ANDROID_SIGNER_SHA256="0" * 64), \
                        redirect_stderr(StringIO()), self.assertRaises(SystemExit):
                    main(argv)
            with patch.dict("os.environ", clear=True):
                self.assertEqual(main([*argv, "--unsigned-candidate"]), 0)
                with redirect_stderr(StringIO()), self.assertRaises(SystemExit):
                    main([*argv, "--run"])
            execute.assert_not_called()

    def test_negative_bad_inputs(self):
        with self.assertRaises(ValueError):
            recipe("zelda", environ={}, **ARGS)
        with self.assertRaises(ValueError):
            recipe("mm3d", environ={}, **dict(ARGS, source_commit="abc"))
        with self.assertRaises(SystemExit):
            main(["--title", "mm3d", "--ndk", "n", "--work", str(android_release.ROOT / "build"),
                  "--translated-sources", "s", "--reference-package", "r", "--source-commit", "a" * 40])

    def test_runtime_and_forge_are_per_product(self):
        mc, eot = steps("mm3d"), steps("oot3d")
        self.assertIn("-DTRIAEVUM_TITLES=oot3d;mm3d", mc["runtime configure"][0])
        self.assertIn("-DTRIAEVUM_PRODUCT_TITLE=mm3d", mc["runtime configure"][0])
        self.assertIn("-DTRIAEVUM_TITLES=oot3d", eot["runtime configure"][0])
        self.assertIn("-DTRIAEVUM_PRODUCT_TITLE=oot3d", eot["runtime configure"][0])
        for result in (mc, eot):
            self.assertIn("-DTRIAEVUM_DEVELOPER_TOOLS=OFF", result["runtime configure"][0])
            self.assertIn("max-page-size=16384", result["forge build"][1]["CARGO_ENCODED_RUSTFLAGS"])
        self.assertNotEqual(mc["forge build"][1]["CARGO_TARGET_DIR"], eot["forge build"][1]["CARGO_TARGET_DIR"])
        self.assertNotEqual(mc["runtime build"][0], eot["runtime build"][0])

    def test_python_steps_start(self):
        # Every Python step must at least parse its arguments the way the recipe runs it.
        import subprocess
        for step in ("stage", "forge package"):
            command = steps("mm3d")[step][0]
            completed = subprocess.run([*command[:3], "--help"], cwd=android_release.ROOT,
                                       capture_output=True, text=True)
            self.assertEqual(completed.returncode, 0, f"{step}: {completed.stderr[-400:]}")

    def test_no_private_paths_in_the_recipe_source(self):
        text = Path(android_release.__file__).read_text(encoding="utf-8")
        for marker in ("C:/", "I:/", "E:/", "/home/", "Users"):
            self.assertNotIn(marker, text)


if __name__ == "__main__":
    unittest.main()
