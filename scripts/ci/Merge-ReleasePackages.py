"""Verify the Windows installer before publishing a release."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil


def digest(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def assemble(source, destination, version, commit, qt_version="6.12.1"):
    source, destination = Path(source), Path(destination)
    if not re.fullmatch(r"(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)", version):
        raise ValueError("Invalid release version")
    if not re.fullmatch(r"[a-f0-9]{40}", commit):
        raise ValueError("Invalid source commit")
    if not re.fullmatch(r"6\.12\.\d+", qt_version):
        raise ValueError("Expected a Qt 6.12 version")
    if destination.exists() and any(destination.iterdir()):
        raise ValueError("Release output must be empty")
    names = {"NestZip-windows-x64.exe", "build-info.json"}
    if {path.name for path in source.iterdir()} != names | {"SHA256SUMS.txt"}:
        raise ValueError("Unexpected release artifact files")
    hashes = {}
    for line in (source / "SHA256SUMS.txt").read_text(encoding="ascii").splitlines():
        match = re.fullmatch(r"([a-fA-F0-9]{64})  (.+)", line)
        if not match or match[2] not in names or match[2] in hashes:
            raise ValueError("Invalid or duplicate checksum entry")
        hashes[match[2]] = match[1].lower()
    for name in names:
        path = source / name
        if path.is_symlink() or not path.is_file() or digest(path) != hashes.get(name):
            raise ValueError(f"Checksum mismatch: {name}")
    metadata = json.loads((source / "build-info.json").read_text(encoding="utf-8-sig"))
    expected = {"version": version, "commit": commit, "architecture": "x64", "toolchain": "ucrt",
                "compilerId": "GNU", "qtVersion": qt_version, "smokeTest": "passed"}
    if not metadata.get("compilerVersion") or any(metadata.get(k) != v for k, v in expected.items()):
        raise ValueError("Build identity or verification mismatch")
    destination.mkdir(parents=True, exist_ok=True)
    for name in names:
        shutil.copyfile(source / name, destination / name)
    checksums = [f"{digest(path)}  {path.name}" for path in sorted(destination.iterdir())]
    (destination / "SHA256SUMS.txt").write_text("\n".join(checksums) + "\n", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--version", required=True)
    parser.add_argument("--commit", required=True)
    parser.add_argument("--qt-version", default="6.12.1")
    args = parser.parse_args()
    assemble(args.source, args.destination, args.version, args.commit, args.qt_version)
