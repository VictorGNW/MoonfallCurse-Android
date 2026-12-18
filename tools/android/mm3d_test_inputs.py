"""Prepare public, pinned source inputs for the isolated ARM64 test APK only."""
import argparse
import json
from pathlib import Path
import subprocess
import zipfile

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


def unpack(work, name):
    url, sha = ARCHIVES[name]
    archive = work / (name + ".zip")
    subprocess.run(["curl", "--proto", "=https", "--fail", "--location", "--retry", "3",
                    "--silent", "--show-error", "--max-time", "300", "-o", str(archive), url], check=True)
    if sha256_file(archive) != sha:
        raise ValueError("Unexpected SHA-256 for " + name)
    out = work / name
    with zipfile.ZipFile(archive) as source:
        print(name, "verified", sha, "files", len(source.infolist()), flush=True)
        source.extractall(out)
    archive.unlink()
    return out


def prepare(work):
    work.mkdir(parents=True, exist_ok=False)
    registry = unpack(work, "registry")
    translated = unpack(work, "translated")
    desktop = unpack(work, "desktop")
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
