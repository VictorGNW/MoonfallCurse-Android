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
    "translated": (
        "https://github.com/VictorGNW/MoonfallCurse-Android/releases/download/v0.5.0-beta.1-xclipse-sgsr-test/mm3d-eur-local-6eec27b1-translated.zip",
        "4c418a507320adfce2b32dec4033c9ea6ebb7022dbb38bb63f1f72427662e933"),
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
    # when both the release metadata and the downloaded bytes match.
    for repo in ("VictorGNW/MoonfallCurse-Android", "coccofresco/TriAevum"):
        metadata = work / "releases.json"
        download(f"https://api.github.com/repos/{repo}/releases?per_page=100", metadata)
        for release in json.loads(metadata.read_text()):
            for asset in release.get("assets", []):
                if asset.get("digest") != "sha256:" + digest:
                    continue
                url = asset["browser_download_url"]
                if not url.startswith(f"https://github.com/{repo}/releases/download/"):
                    raise ValueError("Unexpected release URL")
                return url
    raise ValueError(f"Missing rule-D8 A32 registry. Restore {Path(urlsplit(ARCHIVES['registry'][0]).path).name} "
                     f"(SHA-256 {digest}) as a public project release asset, or configure the publisher bundle.")


def embedded_registry(work, reference):
    # Some source distributions nest the generated code inside their source
    # package. The complete desktop ZIP is SHA-pinned before any reads here.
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
                out = work / "registry"
                source.extractall(out, members=[m for m in members if Path(m).parent == root])
                return out
    return None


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


def prepare(work):
    work.mkdir(parents=True, exist_ok=False)
    desktop = unpack(work, "desktop")
    # The pinned desktop catalogue already binds a translated archive.
    # Avoid a second network dependency when it has the same digest.
    registry = embedded_registry(work, desktop) or unpack(work, "registry", desktop)
    translated = unpack(work, "translated", desktop)
    for folder, marker in ((registry, "registry.cpp"), (translated, "TITLE_SOURCE_MANIFEST.json"),
                           (desktop, "precompiled-titles.json")):
        print(folder.name, marker, [str(p.relative_to(folder)) for p in folder.rglob(marker)][:8], flush=True)
    registries = [p.parent for p in registry.rglob("registry.cpp")
                  if all((p.parent / n).is_file() for n in REGISTRY)]
    if len(registries) != 1:
        raise ValueError("A32 registry missing or ambiguous")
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
    (manifest,) = translated.rglob("TITLE_SOURCE_MANIFEST.json")
    metadata = json.loads(manifest.read_text())
    build = metadata["build"]
    expected = (build["code_sha256"], build["program_sha256"], build["translator_identity_sha256"], metadata["files"])
    for title in catalogue["titles"]:
        _, identity = forge._translated_source(root, title)
        if identity != expected:
            raise ValueError("Published translated sources and desktop reference differ")
    for name, digest in metadata["files"].items():
        if Path(name).name != name or sha256_file(manifest.parent / name) != digest:
            raise ValueError("Invalid translated source member")
    for name, source in (("translated-sources", manifest.parent), ("a32-registry", registries[0]),
                         ("desktop-reference", root)):
        (work / name).symlink_to(source.resolve(), target_is_directory=True)
    print("Verified matching MM3D inputs:", len(metadata["files"]), "source files,", len(data), "reference files")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path)
    prepare(parser.parse_args().work)
