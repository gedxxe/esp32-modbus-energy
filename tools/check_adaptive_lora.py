# SPDX-License-Identifier: GPL-3.0-only
"""Check the byte-for-byte Adaptive-LoRa vendor snapshot."""

import argparse
import hashlib
import json
import shutil
import sys
from pathlib import Path, PurePosixPath
from tempfile import TemporaryDirectory


VENDOR = Path(__file__).resolve().parents[1] / "firmware/lib/AdaptiveLoRa"
REPOSITORY = "https://github.com/gedxxe/Adaptive-LoRa.git"
COMMIT = "c95ee94bd9d8a8faf2d600e053f406cc01cbeabe"
LOCAL_FILES = {".gitattributes", "PROVENANCE.md", "provenance.json", "library.json"}
SOURCE_DIRS = {"include", "src"}


def verify(root):
    manifest = json.loads((root / "provenance.json").read_text(encoding="utf-8"))
    if manifest["repository"] != REPOSITORY or manifest["commit"] != COMMIT:
        raise ValueError("Upstream repository or pinned commit mismatch")
    files = manifest["files"]
    if not isinstance(files, dict) or "LICENSE" not in files:
        raise ValueError("Manifest must include the upstream LICENSE")

    for name, expected in sorted(files.items()):
        path = PurePosixPath(name)
        if name != "LICENSE" and (
            len(path.parts) < 2
            or path.parts[0] not in SOURCE_DIRS
            or ".." in path.parts
            or "\\" in name
            or path.as_posix() != name
        ):
            raise ValueError(f"Invalid upstream path: {name}")
        actual = hashlib.sha256((root / name).read_bytes()).hexdigest()
        if actual != expected:
            raise ValueError(f"SHA-256 mismatch: {name}")

    for path in sorted(root.rglob("*")):
        name = path.relative_to(root).as_posix()
        if path.is_symlink() or (path.is_file() and name not in files and name not in LOCAL_FILES):
            raise ValueError(f"Unexpected vendor file: {name}")
    return len(files)


def self_test(root):
    with TemporaryDirectory() as temporary:
        copy = Path(temporary) / root.name
        shutil.copytree(root, copy)
        verify(copy)
        name = "include/board_profile.h"
        modified = copy / name
        contents = bytearray(modified.read_bytes())
        contents[0] ^= 1
        modified.write_bytes(contents)
        try:
            verify(copy)
        except ValueError as error:
            if str(error) != f"SHA-256 mismatch: {name}":
                raise
        else:
            raise ValueError(f"Self-test failed to detect one changed byte: {name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    try:
        count = verify(VENDOR)
        if args.self_test:
            self_test(VENDOR)
            print("Adaptive-LoRa provenance self-test PASS (one changed byte rejected)")
        else:
            print(f"Adaptive-LoRa provenance PASS ({count} files, {COMMIT})")
    except (KeyError, OSError, TypeError, ValueError) as error:
        print(f"Adaptive-LoRa provenance FAIL: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
