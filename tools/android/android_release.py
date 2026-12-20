#!/usr/bin/env python3
"""The Android release recipe of one title: the exact command list, from the
title facts (titles/<title>/android.json) and the publisher's inputs.

Steps: runtime and renderer, title module (TRIAEVUM_ANDROID_TITLE), Rust
Forge (the title's forge_features), staging with the release ELF checks,
Forge package (signed when TRIAEVUM_RELEASE_SIGNING_KEY is set), Gradle
<flavor>Release (signed when the four TRIAEVUM_ANDROID_* signing variables
are set, else an unsigned candidate), then the APK audit.

By default the commands are printed. `--check` checks local prerequisites
without compiling or signing anything. `--run` executes the commands in
order and stops at the first failure. Every path comes from the arguments:
this file names no build machine, drive or user folder.

    python -I tools/android/android_release.py --title mm3d --ndk <ndk> --work <build dir> \\
        --translated-sources <dir> --reference-package <desktop release> --source-commit <40 hex> \\
        --a32-registry <dir> --gradle <gradle> [--check | --run]
"""
from __future__ import annotations

import argparse
import os
import re
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/triaevum_release"))
from android_release_policy import android_facts  # noqa: E402
from common import release_manifest_path  # noqa: E402

API = 29
TARGET = "aarch64-linux-android"
SIGNING_VARIABLES = ("TRIAEVUM_ANDROID_KEYSTORE", "TRIAEVUM_ANDROID_KEYSTORE_PASS",
                     "TRIAEVUM_ANDROID_KEY_ALIAS", "TRIAEVUM_ANDROID_KEY_PASS")


def ndk_tool(ndk: Path, name: str, windows: bool) -> str:
    host = "windows-x86_64" if windows else "linux-x86_64"
    suffix = ".cmd" if windows and "clang" in name else (".exe" if windows else "")
    return str(ndk / "toolchains/llvm/prebuilt" / host / "bin" / f"{name}{suffix}")


def cmake_base(source: Path, build: Path, ndk: Path) -> list[str]:
    return ["cmake", "-S", str(source), "-B", str(build), "-G", "Ninja",
            f"-DCMAKE_TOOLCHAIN_FILE={ndk / 'build/cmake/android.toolchain.cmake'}",
            "-DANDROID_ABI=arm64-v8a", f"-DANDROID_PLATFORM=android-{API}",
            "-DANDROID_STL=c++_shared", "-DCMAKE_BUILD_TYPE=Release"]


def forge_rustflags() -> str:
    """CARGO_ENCODED_RUSTFLAGS of the Android Forge (rust_forge_build.py)."""
    completed = subprocess.run([sys.executable, "-m", "tools.triaevum_release.rust_forge_build",
                                "--print-rustflags", "--target", TARGET], cwd=ROOT, check=True,
                               capture_output=True, text=True)
    return completed.stdout.strip()


def recipe(title: str, *, ndk: Path, work: Path, translated_sources: Path, reference_package: Path,
           a32_registry: Path | None = None, test_registry_provider: Path | None = None,
           source_commit: str, gradle: str = "gradle", windows: bool = os.name == "nt",
           environ: dict | None = None, rustflags: str | None = None,
           isolated_test: bool = False) -> list[tuple[str, list[str], dict]]:
    """[(step, argv, extra environment)] for `title`."""
    facts = android_facts(title)
    environ = os.environ if environ is None else environ
    if isolated_test and (title != "mm3d" or any(environ.get(k) for k in
                                               (*SIGNING_VARIABLES, "TRIAEVUM_RELEASE_SIGNING_KEY"))):
        raise ValueError("Isolated Moonfall test builds must not use publisher credentials")
    if len(source_commit) != 40 or any(c not in "0123456789abcdef" for c in source_commit):
        raise ValueError("--source-commit must be a full Git commit ID")
    # Rule D8: the MM3D runtime compiles the A32 registry a32_generated_overlay_r18 (its
    # guest-patch and lighting-hook blocks); without it the game stops at start.
    if test_registry_provider is not None:
        if not isolated_test or a32_registry is not None:
            raise ValueError("The registry provider is exclusive to isolated tests without registry sources")
        registry = [f"-DTRIAEVUM_MM3D_TEST_REGISTRY={test_registry_provider}"]
    elif title == "mm3d" and a32_registry is None:
        raise ValueError("the MM3D runtime needs --a32-registry (a32_generated_overlay_r18, rule D8)")
    else:
        registry = [f"-DOOT3D_A32_AOT_GENERATED_DIR={a32_registry}"] if title == "mm3d" else []
    flavor = facts["flavor"][0].upper() + facts["flavor"][1:]
    # Runtime and Forge are per title: the runtime's adapters (runtime_titles)
    # and the Forge's features differ between the products.
    runtime, title_build, forge = work / f"runtime-{title}", work / f"title-{title}", work / f"forge-{title}"
    stage, package = work / f"stage-{title}", work / f"forge-package-{title}"
    features = [item.split("/", 1)[1] for item in facts["forge_features"]]
    rustflags = forge_rustflags() if rustflags is None else rustflags
    clang = ndk_tool(ndk, f"aarch64-linux-android{API}-clang", windows)
    steps = [
        ("runtime configure", cmake_base(ROOT / "ports/android/runtime", runtime, ndk) + [
            f"-DTRIAEVUM_TITLES={';'.join(facts['runtime_titles'])}", f"-DTRIAEVUM_PRODUCT_TITLE={title}",
            "-DTRIAEVUM_DEVELOPER_TOOLS=OFF", *registry], {}),
        ("runtime build", ["cmake", "--build", str(runtime), "--target", "oot3d_native_game", "--parallel", "2"], {}),
        ("title configure", cmake_base(ROOT / "ports/android/native", title_build, ndk) + [
            "-DTRIAEVUM_ANDROID_BUILD_NRI=OFF", f"-DTRIAEVUM_ANDROID_TITLE={title}",
            f"-DTRIAEVUM_TRANSLATED_TITLE_DIR={translated_sources}",
            "-DTRIAEVUM_ANDROID_TITLE_OPTIMIZATION=1", "-DTRIAEVUM_ANDROID_TITLE_DEBUG_INFO=OFF"], {}),
        ("title build", ["cmake", "--build", str(title_build), "--target", "triaevum_android_title",
                         "--parallel", "1"], {}),
        ("forge build", ["cargo", "build", "--release", "--manifest-path",
                         str(ROOT / "tools/triaevum_forge/Cargo.toml"), "-p", "forge-android", "--target", TARGET,
                         *(["--features", ",".join(features)] if features else [])],
         {"CARGO_TARGET_AARCH64_LINUX_ANDROID_LINKER": clang, "CC_aarch64_linux_android": clang,
          "AR_aarch64_linux_android": ndk_tool(ndk, "llvm-ar", windows), "CARGO_TARGET_DIR": str(forge),
          # 16 KiB pages and the build-path remaps of the publisher Forge build.
          "CARGO_ENCODED_RUSTFLAGS": rustflags}),
        ("stage", [sys.executable, "-I", str(ROOT / "tools/android/stage_native_app.py"),
                   "--runtime-build", str(runtime), "--title-module", str(title_build / "libtriaevum_title_aot.so"),
                   "--forge-library", str(forge / TARGET / "release/libtriaevum_forge.so"),
                   "--ndk", str(ndk), "--output", str(stage),
                   *(["--test-registry-provider", str(test_registry_provider)] if test_registry_provider else [])], {}),
        # A package module (relative imports): run with -m from the repository root.
        ("forge package", [sys.executable, "-m", "tools.triaevum_release.android_forge_package",
                           "--title", title, "--reference-package", str(reference_package),
                           "--native-stage", str(stage), "--source-commit", source_commit, "--output", str(package),
                           *(["--sign"] if environ.get("TRIAEVUM_RELEASE_SIGNING_KEY") else [])], {}),
    ]
    signed = all(environ.get(name) for name in SIGNING_VARIABLES)
    variant = "Debug" if isolated_test else "Release"
    apk_flags = (["-PtriaevumIsolatedTest=true"] if isolated_test else
                 [] if signed else ["-PtriaevumUnsignedReleaseCandidate=true"])
    steps.append(("apk", [gradle, "-p", str(ROOT / "ports/android"), f":app:assemble{flavor}{variant}",
                          f"-PtriaevumSdlSource={runtime / '_deps/sdl2-src'}", f"-PtriaevumNativeStage={stage}",
                          f"-PtriaevumForgePackage={package}",
                          *apk_flags,
                          "--no-daemon", "--max-workers=2"], {}))
    return steps


def verify_apk(apksigner: str, apk: Path, expected_signer: str) -> None:
    verified = subprocess.run([apksigner, "verify", "--verbose", "--print-certs", str(apk)],
                              check=True, text=True, stdout=subprocess.PIPE)
    digests = re.findall(r"^Signer #\d+ certificate SHA-256 digest: ([0-9a-fA-F]{64})$",
                         verified.stdout, re.MULTILINE)
    if [digest.lower() for digest in digests] != [expected_signer.lower()]:
        raise ValueError("APK must have exactly one signer matching the permanent certificate")
    print(verified.stdout, end="")


def missing_inputs(args, environ: dict) -> list[str]:
    """Report names only. Contents and signatures are verified by the build."""
    missing = []
    if not re.fullmatch(r"[0-9a-f]{40}", args.source_commit):
        missing.append("--source-commit (full lowercase Git SHA)")
    if not (args.ndk / "build/cmake/android.toolchain.cmake").is_file():
        missing.append("--ndk (android.toolchain.cmake)")
    if not (args.translated_sources / "TITLE_SOURCE_MANIFEST.json").is_file():
        missing.append("--translated-sources (TITLE_SOURCE_MANIFEST.json)")
    if not release_manifest_path(args.reference_package).is_file():
        missing.append("--reference-package (release-manifest.json)")
    if args.test_registry_provider:
        if not args.test_registry_provider.is_file():
            missing.append("--test-registry-provider")
    elif args.title == "mm3d":
        registry_files = ("registry.cpp", "oot3d_a32_generated.h",
                          "oot3d_a32_true_aot_generated.h", "oot3d_a32_true_aot_generated.cpp")
        if not args.a32_registry or not all((args.a32_registry / name).is_file() for name in registry_files):
            missing.append("--a32-registry (incomplete A32 registry)")
    for name, tool in (("cmake", "cmake"), ("ninja", "ninja"), ("cargo", "cargo"), ("--gradle", args.gradle)):
        if not shutil.which(tool):
            missing.append(name)
    if not args.unsigned_candidate:
        if not shutil.which(args.apksigner):
            missing.append("--apksigner")
        for name in SIGNING_VARIABLES:
            if not environ.get(name):
                missing.append(name)
        store = environ.get("TRIAEVUM_ANDROID_KEYSTORE")
        if store and not (ROOT / "ports/android/app" / store).is_file():
            missing.append("TRIAEVUM_ANDROID_KEYSTORE (file)")
        if args.title == "mm3d":
            key = environ.get("TRIAEVUM_RELEASE_SIGNING_KEY")
            if not key or not (ROOT / key).is_file():
                missing.append("TRIAEVUM_RELEASE_SIGNING_KEY")
    return missing


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--title", required=True, choices=("oot3d", "mm3d"))
    parser.add_argument("--ndk", type=Path, required=True)
    parser.add_argument("--work", type=Path, required=True, help="build directory (outside the repository)")
    parser.add_argument("--translated-sources", type=Path, required=True)
    registry = parser.add_mutually_exclusive_group()
    registry.add_argument("--test-registry-provider", type=Path)
    registry.add_argument("--a32-registry", type=Path,
                        help="MM3D: the A32 registry directory a32_generated_overlay_r18 (rule D8)")
    parser.add_argument("--reference-package", type=Path, required=True)
    parser.add_argument("--source-commit", required=True)
    parser.add_argument("--gradle", default="gradle")
    parser.add_argument("--apksigner", default="apksigner", help="Android SDK apksigner executable")
    flavor_mode = parser.add_mutually_exclusive_group()
    flavor_mode.add_argument("--unsigned-candidate", action="store_true", help="build an unsigned release candidate")
    flavor_mode.add_argument("--isolated-test", action="store_true", help="Moonfall only: separate .test debug APK")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true", help="check local prerequisites without building")
    mode.add_argument("--run", action="store_true", help="execute the steps (default: print them)")
    args = parser.parse_args(argv)
    if args.test_registry_provider and not args.isolated_test:
        parser.error("a registry provider requires --isolated-test")
    if args.isolated_test:
        if args.title != "mm3d" or any(os.environ.get(k) for k in (*SIGNING_VARIABLES, "TRIAEVUM_RELEASE_SIGNING_KEY")):
            parser.error("isolated tests require mm3d and no publisher credentials")
        # The native package uses the existing non-publisher preparation path.
        # Only assembleMcDebug signs the separate test app with the SDK's debug key.
        args.unsigned_candidate = True
    if args.work.resolve().is_relative_to(ROOT):
        parser.error("--work must be outside the repository")
    environ = dict(os.environ)
    signed = not args.unsigned_candidate and all(environ.get(name) for name in SIGNING_VARIABLES)
    expected_signer = environ.get("TRIAEVUM_ANDROID_SIGNER_SHA256", "").lower()
    if args.check:
        missing = missing_inputs(args, environ)
        if missing:
            parser.error("missing or invalid prerequisites: " + ", ".join(missing))
    if args.title == "mm3d" and (args.run or args.check) and not args.unsigned_candidate:
        pinned = (ROOT / "ports/android/signing/mm3d-apk-cert.sha256").read_text().strip()
        if expected_signer and expected_signer != pinned:
            parser.error("Moonfall Curse must use the signing certificate of the published app")
        expected_signer = pinned
    if (args.run or args.check) and not args.unsigned_candidate:
        if not signed:
            parser.error("set all Android signing variables or pass --unsigned-candidate")
        if args.title == "mm3d" and not environ.get("TRIAEVUM_RELEASE_SIGNING_KEY"):
            parser.error("set the separate Forge publisher key in TRIAEVUM_RELEASE_SIGNING_KEY")
        if not re.fullmatch(r"[0-9a-fA-F]{64}", expected_signer):
            parser.error("set TRIAEVUM_ANDROID_SIGNER_SHA256 to the permanent certificate SHA-256")
        if shutil.which(args.apksigner) is None:
            parser.error("supply --apksigner from Android SDK Build Tools")
    if args.check:
        print("Required files and commands found. Contents, tool versions and signatures remain unverified.")
        return 0
    if args.unsigned_candidate:
        for name in SIGNING_VARIABLES:
            environ.pop(name, None)
    steps = recipe(args.title, ndk=args.ndk, work=args.work, translated_sources=args.translated_sources,
                   a32_registry=args.a32_registry, test_registry_provider=args.test_registry_provider,
                   reference_package=args.reference_package, source_commit=args.source_commit, gradle=args.gradle,
                   environ=environ, isolated_test=args.isolated_test)
    for step, command, extra in steps:
        prefix = " ".join(f"{key}={shlex.quote(value)}" for key, value in extra.items())
        print(f"# {step}\n{prefix + ' ' if prefix else ''}{shlex.join(command)}")
        if args.run:
            completed = subprocess.run(command, cwd=ROOT, env={**environ, **extra})
            if completed.returncode:
                print(f"step {step!r} failed with exit code {completed.returncode}", file=sys.stderr)
                return completed.returncode
    if args.run:
        from android_forge_package import ASSET_ROOT, verify_packaged_apk
        flavor = android_facts(args.title)["flavor"]
        variant = "debug" if args.isolated_test else "release"
        suffix = "-unsigned" if args.unsigned_candidate and not args.isolated_test else ""
        folder = ROOT / "ports/android/app/build/outputs/apk" / flavor / variant
        apk = folder / f"app-{flavor}-{variant}{suffix}.apk"
        try:
            if signed:
                verify_apk(args.apksigner, apk, expected_signer)
            records, references = verify_packaged_apk(
                apk, title=args.title, source_commit=args.source_commit, signed=signed,
                staged=args.work / f"forge-package-{args.title}" / ASSET_ROOT)
            print(f"Verified final APK against {records} Forge inventory entries and {references} catalog references")
        except (OSError, ValueError, KeyError, TypeError, zipfile.BadZipFile, subprocess.CalledProcessError) as exc:
            print(f"Final APK verification failed: {exc}", file=sys.stderr)
            return 1
    print("# then: aapt2 dump badging, apksigner verify --print-certs, android_release_policy.py audit "
          f"<apk> --title {args.title} (docs/TRIAEVUM_ANDROID_RELEASE.md)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
