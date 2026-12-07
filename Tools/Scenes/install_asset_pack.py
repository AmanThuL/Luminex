#!/usr/bin/env python3
"""Install a pinned release's catalog GLBs, panorama, license and attribution, then bake its maps."""

from __future__ import annotations

import argparse
import fcntl
import hashlib
import json
import os
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from bake_gltf_textures import bake_gltf_textures

ROOT = Path(__file__).resolve().parents[2]


def file_hash(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def catalog_files(value, prefix: str):
    """Yield asset paths and document hashes, including generator palette and wall entries."""
    if isinstance(value, list):
        for entry in value:
            yield from catalog_files(entry, prefix)
    elif isinstance(value, dict):
        uri = value.get("uri", "")
        if uri.startswith(prefix):
            relative = Path(uri.removeprefix(prefix))
            if len(relative.parts) != 2 or relative.parts[0] == ".." or relative.is_absolute():
                raise ValueError(f"invalid pack path in catalog: {uri}")
            yield relative, value["sha256"]
        for entry in value.values():
            yield from catalog_files(entry, prefix)


def install_file(target: Path, data: bytes) -> None:
    if target.is_file() and file_hash(target) == hashlib.sha256(data).hexdigest():
        return
    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=target.parent) as scratch:
        pending = Path(scratch) / target.name
        pending.write_bytes(data)
        os.replace(pending, target)


def install_archive(archive: Path, document: Path, destination: Path, texture_bake: str, source: str):
    name = destination.name
    refs = list(catalog_files(json.loads(document.read_bytes()), f"Fetched/C1/{name}/"))
    if not refs:
        raise ValueError(f"{document}: no references into {name}")
    files = {}
    for path, digest in refs:
        if files.setdefault(path, digest) != digest:
            raise ValueError(f"{document}: conflicting hashes for {path}")
    with zipfile.ZipFile(archive) as pack:
        for path, digest in files.items():
            if path.suffix == ".glb" and path.parent.name == path.stem:
                member = f"{name}/models/{path.name}"
            elif path.suffix == ".hdr" and path.parent.name == "environment":
                member = f"{name}/{path.as_posix()}"
            else:
                raise ValueError(f"unsupported catalog pack reference: {path}")
            data = pack.read(member)
            if hashlib.sha256(data).hexdigest() != digest:
                raise ValueError(f"{member}: release contents differ from the catalog hash")
            install_file(destination / path, data)
        install_file(destination / "LICENSE.md", pack.read(f"{name}/LICENSE.md"))
        for member in pack.namelist():
            if member.startswith(f"{name}/provenance/") and not member.endswith("/"):
                relative = Path(member).relative_to(name)
                if ".." in relative.parts:
                    raise ValueError(f"invalid provenance path: {member}")
                install_file(destination / relative, pack.read(member))
    for path in files:
        if path.suffix == ".glb":
            bake_gltf_textures(destination / path, texture_bake)
    install_file(destination / "SOURCE.txt", source.encode())
    print(f"{name}: verified and staged {len(files)} catalog assets")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("name", choices=("material-lab", "temporal-lab", "light-lab", "visibility-lab"))
    parser.add_argument("url")
    parser.add_argument("sha256")
    parser.add_argument("texture_bake", type=Path)
    args = parser.parse_args()
    if len(args.sha256) != 64 or any(c not in "0123456789abcdef" for c in args.sha256):
        parser.error("expected a lowercase SHA-256 digest")
    cache = ROOT / ".cache/c1-archives"
    cache.mkdir(parents=True, exist_ok=True)
    with (cache / (args.name + ".lock")).open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        archive = cache / (args.sha256 + ".zip")
        if not archive.is_file() or file_hash(archive) != args.sha256:
            with tempfile.TemporaryDirectory(dir=cache) as scratch:
                download = Path(scratch) / "pack.zip"
                subprocess.run(["curl", "--fail", "--location", "--retry", "3", "--max-time", "1200",
                                "--output", str(download), args.url], check=True)
                if file_hash(download) != args.sha256:
                    raise ValueError(f"{args.name}: release archive checksum mismatch")
                os.replace(download, archive)
        install_archive(archive, ROOT / "Assets/Scenes" / (args.name + ".scene.gltf"),
                        ROOT / "Assets/Fetched/C1" / args.name, str(args.texture_bake.resolve()),
                        f"{args.url}\nSHA-256 {args.sha256}\nSee LICENSE.md and provenance/.\n")


if __name__ == "__main__":
    main()
