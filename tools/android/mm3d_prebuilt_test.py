"""Stage verified Moonfall payloads for isolated launcher and driver builds.

The runtime (including the renderer), title, Forge, hooks and drivers stay
byte-identical. Gradle builds the app and packages a freshly compiled Vulkan
proxy. This path is never used for a release.
"""
import argparse
import json
import shutil
import subprocess
from pathlib import Path
import zipfile

from tools.android.android_elf_checks import check_stage, dynamic_symbols
from tools.android.android_release import ROOT, verify_apk
from tools.triaevum_release import android_forge_package as forge
from tools.triaevum_release.common import sha256_file

BASE_SHA256 = "49ce993146b55d0ebfb76058069f66280ea936b2a30ff6b5d5606e9c2b68015d"
RUNTIME = "5a886203a802906e49e888486e95d23461e6e7d1"
TITLE = "1b2647d9d3259576aadc010c21144298fd54ca93"
PROXY = "libtriaevum_vulkan.so"
LIB = "lib/arm64-v8a/"
ASSETS = ("assets/forge-package/", "assets/notices/")
APP_MAIN = ROOT / "ports/android/app/src/main"


def verify_payload(apk):
    counts = forge.verify_packaged_apk(apk, title="mm3d", source_commit=RUNTIME,
                                       title_commit=TITLE, signed=True)
    print(f"Verified signed Forge package: {counts[0]} entries, {counts[1]} references")


def stage(base, work, proxy):
    if sha256_file(base) != BASE_SHA256:
        raise ValueError("Expected the pinned Moonfall Curse v0.5.2 APK")
    cert = (ROOT / "ports/android/signing/mm3d-apk-cert.sha256").read_text().strip()
    verify_apk("apksigner", base, cert)
    verify_payload(base)
    libs = work / "native/arm64-v8a"
    libs.mkdir(parents=True)
    with zipfile.ZipFile(base) as z:
        original, _ = dynamic_symbols(z.read(LIB + PROXY))
        exports, _ = dynamic_symbols(proxy.read_bytes())
        if not original or not original <= exports:
            raise ValueError(f"Vulkan proxy ABI mismatch: {sorted(original - exports)}")
        for name in z.namelist():
            if name.startswith(LIB) and name.endswith(".so"):
                if name == LIB + PROXY:
                    continue
                target = libs / Path(name).name
            elif name.startswith("assets/drivers/") and not name.endswith("/"):
                target = work / "native/driver-assets" / name.removeprefix("assets/")
            elif name.startswith(ASSETS) and not name.endswith("/"):
                # Gradle already merges the driver's license notices from src/main.
                local = APP_MAIN / name
                if local.is_file():
                    if local.read_bytes() != z.read(name):
                        raise ValueError(f"Conflicting app asset: {name}")
                    continue
                target = work / "assets" / name.removeprefix("assets/")
            else:
                continue
            target.parent.mkdir(parents=True, exist_ok=True)
            with z.open(name) as source, target.open("xb") as output:
                shutil.copyfileobj(source, output)
    shutil.copyfile(proxy, libs / PROXY)
    errors = check_stage(libs)
    if errors:
        raise ValueError("; ".join(errors))
    (work / "provenance.txt").write_text(
        f"base_apk_sha256={BASE_SHA256}\nruntime_and_renderer_commit={RUNTIME}\n"
        f"title_commit={TITLE}\nrebuilt=launcher,vulkan_proxy\nproxy_sha256={sha256_file(proxy)}\n")

def verify_test_payload(apk, source_commit):
    with zipfile.ZipFile(apk) as z:
        inventory = json.loads(z.read("assets/forge-package/forge-package.json"))
    if inventory.get("source_commit") != source_commit:
        raise ValueError("Unexpected renderer test source commit")
    counts = forge.verify_packaged_apk(apk, title="mm3d", source_commit=source_commit,
                                       title_commit=source_commit, signed=False)
    print(f"Verified renderer test Forge package: {counts[0]} entries, {counts[1]} references")


def stage_test(work, base, source_commit, proxy):
    cert = subprocess.run(["apksigner", "verify", "--verbose", str(base)],
                          check=True, text=True, capture_output=True).stdout
    if "Verifies" not in cert:
        raise ValueError("Invalid signed test APK")
    badging = subprocess.run(["aapt2", "dump", "badging", str(base)],
                             check=True, text=True, capture_output=True).stdout
    if ("package: name='org.triaevum.moonfallcurse.test'" not in badging or
            "native-code: 'arm64-v8a'" not in badging):
        raise ValueError("Unexpected test APK identity")
    verify_test_payload(base, source_commit)
    libs = work / "native/arm64-v8a"
    libs.mkdir(parents=True)
    with zipfile.ZipFile(base) as z:
        original, _ = dynamic_symbols(z.read(LIB + PROXY))
        exports, _ = dynamic_symbols(proxy.read_bytes())
        if not original or not original <= exports:
            raise ValueError(f"Vulkan proxy ABI mismatch: {sorted(original - exports)}")
        for name in z.namelist():
            if name.startswith(LIB) and name.endswith(".so"):
                target = libs / Path(name).name
            elif name.startswith("assets/drivers/") and not name.endswith("/"):
                target = work / "native/driver-assets" / name.removeprefix("assets/")
            elif name.startswith(ASSETS) and not name.endswith("/"):
                local = APP_MAIN / name
                if local.is_file():
                    if local.read_bytes() != z.read(name):
                        raise ValueError(f"Conflicting app asset: {name}")
                    continue
                target = work / "assets" / name.removeprefix("assets/")
            else:
                continue
            target.parent.mkdir(parents=True, exist_ok=True)
            with z.open(name) as source, target.open("xb") as output:
                shutil.copyfileobj(source, output)
    shutil.copyfile(proxy, libs / PROXY)
    errors = check_stage(libs)
    if errors:
        raise ValueError("; ".join(errors))
    (work / "provenance.txt").write_text(
        f"base_renderer_test_commit={source_commit}\n"
        f"base_apk_sha256={sha256_file(base)}\nproxy_sha256={sha256_file(proxy)}\n")


def verify_test_final(apk, work, source_commit):
    verify_test_payload(apk, source_commit)
    with zipfile.ZipFile(apk) as z:
        for root, prefix in ((work / "native/arm64-v8a", LIB),
                             (work / "native/driver-assets", "assets/"),
                             (APP_MAIN / "assets", "assets/"),
                             (work / "assets", "assets/")):
            for path in root.rglob("*"):
                if path.is_file():
                    name = prefix + path.relative_to(root).as_posix()
                    if z.getinfo(name).file_size != path.stat().st_size:
                        raise ValueError(f"Size mismatch: {name}")
                    with path.open("rb") as src, z.open(name) as packaged:
                        while block := src.read(1024 * 1024):
                            if packaged.read(len(block)) != block:
                                raise ValueError(f"Packaged bytes changed: {name}")


def verify_final(apk, work):
    verify_payload(apk)
    with zipfile.ZipFile(apk) as z:
        for root, prefix in ((work / "native/arm64-v8a", LIB),
                             (work / "native/driver-assets", "assets/"),
                             (APP_MAIN / "assets", "assets/"),
                             (work / "assets", "assets/")):
            for path in root.rglob("*"):
                if path.is_file():
                    name = prefix + path.relative_to(root).as_posix()
                    if z.getinfo(name).file_size != path.stat().st_size:
                        raise ValueError(f"Size mismatch: {name}")
                    with path.open("rb") as src, z.open(name) as packaged:
                        while block := src.read(1024 * 1024):
                            if packaged.read(len(block)) != block:
                                raise ValueError(f"Packaged bytes changed: {name}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path)
    parser.add_argument("apk", type=Path)
    parser.add_argument("--stage-with-proxy", type=Path)
    parser.add_argument("--verified-test-base", action="store_true")
    parser.add_argument("--source-commit")
    args = parser.parse_args()
    if args.verified_test_base:
        if not args.source_commit or not args.stage_with_proxy:
            parser.error("--verified-test-base requires --source-commit and --stage-with-proxy")
        stage_test(args.work, args.apk, args.source_commit, args.stage_with_proxy)
    elif args.source_commit:
        verify_test_final(args.apk, args.work, args.source_commit)
    elif args.stage_with_proxy:
        stage(args.apk, args.work, args.stage_with_proxy)
    else:
        verify_final(args.apk, args.work)
