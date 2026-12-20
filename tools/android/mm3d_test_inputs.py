"""Prepare public, pinned source inputs for the isolated ARM64 test APK only."""
import argparse
import json
from pathlib import Path
import subprocess
import zipfile
from urllib.parse import urlsplit

from tools.triaevum_release import android_forge_package as forge
from tools.triaevum_release.common import sha256_file

ARCHIVES = {
    "registry": (
        "https://github.com/VictorGNW/MoonfallCurse-Android/releases/download/v0.5.0-beta.1-xclipse-sgsr-test/Moonfall-Curse-Android-a32-source.zip",
        "73191c3e5364d51ed3e56b07af8e3122859e1aa7c5602239c7a43f7d1f56a3a8"),
    "desktop": (
        "https://github.com/coccofresco/TriAevum/releases/download/moonfall-curse-v0.5.0-alpha.1/Moonfall_Curse-v0.5.0-alpha.1-Windows-x64.zip",
        "7bebaa57ef18284bc5700fd156c036957ab9c0871123b30e1c4606ecea3dd13f"),
}

REGISTRY = ("registry.cpp", "oot3d_a32_generated.h", "oot3d_a32_true_aot_generated.h",
            "oot3d_a32_true_aot_generated.cpp")


def download(url, path):
    subprocess.run(["curl", "--proto", "=https", "--fail", "--location", "--retry", "3",
                    "--silent", "--show-error", "--max-time", "300", "-o", str(path), url], check=True)


def extract(archive, out, expected):
    if sha256_file(archive) != expected:
        raise ValueError("Unexpected SHA-256 for " + out.name)
    with zipfile.ZipFile(archive) as source:
        print(out.name, "verified", expected, "files", len(source.infolist()), flush=True)
        source.extractall(out)
    return out


def release_registry(work, digest):
    # The old beta tag was removed. Accept a re-upload under any tag only
    # when the downloaded bytes match the original, preferring published digests.
    filename = Path(urlsplit(ARCHIVES["registry"][0]).path).name
    candidates = []
    for repo in ("VictorGNW/MoonfallCurse-Android", "coccofresco/TriAevum"):
        metadata = work / "releases.json"
        download(f"https://api.github.com/repos/{repo}/releases?per_page=100", metadata)
        for release in json.loads(metadata.read_text()):
            for asset in release.get("assets", []):
                verified = asset.get("digest") == "sha256:" + digest
                if not verified and (asset.get("digest") or asset.get("name") != filename):
                    continue
                url = asset["browser_download_url"]
                if not url.startswith(f"https://github.com/{repo}/releases/download/"):
                    raise ValueError("Unexpected release URL")
                if verified:
                    return url
                # Older assets may lack a server-side digest. extract() still
                # verifies the pinned hash before reading any ZIP member.
                candidates.append(url)
    if len(candidates) == 1:
        return candidates[0]
    raise ValueError(f"Missing rule-D8 A32 registry. Restore {filename} "
                     f"(SHA-256 {digest}) as a public project release asset, or configure the publisher bundle.")


def embedded_registry(work, reference):
    # Some source distributions nest the generated code inside their source
    # package. The complete desktop ZIP is SHA-pinned before any reads here.
    matches = []
    for archive in sorted(reference.rglob("*.zip")):
        if "source" not in archive.relative_to(reference).parts:
            continue
        with zipfile.ZipFile(archive) as source:
            members = set(source.namelist())
            roots = {Path(m).parent for m in members if Path(m).name == "registry.cpp"}
            print(archive.name, "source members", len(members), "registry candidates", len(roots), flush=True)
            for root in roots:
                if not all((root / n).as_posix() in members for n in REGISTRY):
                    continue
                if not any(Path(m).parent == root and Path(m).match("shard_*.cpp") for m in members):
                    continue
                matches.append((archive, root))
    if len(matches) > 1:
        raise ValueError("Ambiguous A32 registries in reference package")
    if not matches:
        return None
    archive, root = matches[0]
    out = work / "registry"
    with zipfile.ZipFile(archive) as source:
        source.extractall(out, members=[m for m in source.namelist() if Path(m).parent == root])
    return out


def unpack(work, name, reference=None):
    url, sha = ARCHIVES[name]
    archive = work / (name + ".zip")
    out = work / name
    if reference is not None:
        member = Path(urlsplit(url).path).name
        for candidate in reference.rglob(member):
            if sha256_file(candidate) == sha:
                return extract(candidate, out, sha)
    try:
        download(url, archive)
    except subprocess.CalledProcessError as exc:
        if name != "registry" or exc.returncode != 22:
            raise
        download(release_registry(work, sha), archive)
    extract(archive, out, sha)
    archive.unlink()
    return out


def translated_sources(work, root, titles):
    # checked_file verifies each archive against the pinned desktop catalogue.
    # Prefer the bound source even if the old Android beta URL disappears.
    archive, identity = forge._translated_source(root, titles[0])
    for title in titles[1:]:
        if forge._translated_source(root, title)[1] != identity:
            raise ValueError("Desktop catalogue contains different translated sources")
    out = work / "translated"
    with zipfile.ZipFile(archive) as source:
        source.extractall(out)
    for name, digest in identity[3].items():
        if Path(name).name != name or sha256_file(out / name) != digest:
            raise ValueError("Invalid translated source member")
    print("Verified catalogue translation:", len(identity[3]), "files", sha256_file(archive), flush=True)
    return out


def fetch_provider(work):
    from tools.android import mm3d_prebuilt_test as base
    from tools.android.android_elf_checks import dynamic_symbols
    import re

    apk = work / "base.apk"
    download("https://github.com/VictorGNW/MoonfallCurse-Android/releases/download/v0.5.2/"
             "Moonfall-Curse-0.5.2-arm64.apk", apk)
    if sha256_file(apk) != base.BASE_SHA256:
        raise ValueError("Unexpected 0.5.2 APK")
    cert = (base.ROOT / "ports/android/signing/mm3d-apk-cert.sha256").read_text().strip()
    base.verify_apk("apksigner", apk, cert)
    base.verify_payload(apk)
    provider = work / "libmm3d_registry_052.so"
    with zipfile.ZipFile(apk) as source:
        provider.write_bytes(source.read(base.LIB + "libTriAevum.so"))
    apk.unlink()
    exports, _ = dynamic_symbols(provider.read_bytes())
    bridge = base.ROOT / "ports/android/runtime/mm3d_registry_provider.cpp"
    required = set(re.findall(r'"(_ZN15Oot3dNativeGame\w+)"', bridge.read_text()))
    if len(required) != 6 or not required <= exports:
        raise ValueError(f"Unexpected 0.5.2 provider ABI: {required - exports}")
    print("Verified 0.5.2 registry API", sha256_file(provider), flush=True)


def prepare(work, registry_zip=None, use_provider=False):
    work.mkdir(parents=True, exist_ok=False)
    registry = None
    if registry_zip is not None:
        registry = extract(registry_zip, work / "registry", ARCHIVES["registry"][1])
    desktop = unpack(work, "desktop")
    catalogues = [p.parent.parent for p in desktop.rglob("precompiled-titles.json") if p.parent.name == "recipes"]
    if len(catalogues) != 1:
        raise ValueError("Desktop reference missing or ambiguous")
    root = catalogues[0]
    catalogue = forge.load_catalog(root)
    data = forge._reference_data(root)
    if forge.package_title(data, "mm3d") != "mm3d":
        raise ValueError("Expected Moonfall Curse desktop data")
    if forge.forbidden_data(data, forge.load_json_object(forge.DEFAULT_POLICY)):
        raise ValueError("Game content found in the reference data")
    translated = translated_sources(work, root, catalogue["titles"])
    if use_provider:
        fetch_provider(work)
        (work / "translated-sources").symlink_to(translated.resolve(), target_is_directory=True)
        (work / "desktop-reference").symlink_to(root.resolve(), target_is_directory=True)
        return
    if registry is None:
        registry = embedded_registry(work, desktop) or unpack(work, "registry", desktop)
    registries = [p.parent for p in registry.rglob("registry.cpp")
                  if all((p.parent / n).is_file() for n in REGISTRY)
                  and any(p.parent.glob("shard_*.cpp"))]
    if len(registries) != 1:
        raise ValueError("A32 registry missing, incomplete or ambiguous")
    for name, source in (("translated-sources", translated), ("a32-registry", registries[0]),
                         ("desktop-reference", root)):
        (work / name).symlink_to(source.resolve(), target_is_directory=True)
    print("Verified matching MM3D inputs:", len(data), "reference files")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path)
    registry = parser.add_mutually_exclusive_group()
    registry.add_argument("--test-registry-provider", action="store_true")
    registry.add_argument("--registry-zip", type=Path, help="Local copy of the original SHA-pinned A32 archive")
    args = parser.parse_args()
    try:
        prepare(args.work, args.registry_zip, args.test_registry_provider)
    except ValueError as error:
        parser.error(str(error))
