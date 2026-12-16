# SPDX-License-Identifier: GPL-3.0-only
"""Run the station against the pinned upstream secure Gateway and Client in a disposable tree."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from check_adaptive_lora import COMMIT, VENDOR, verify


def main(upstream):
    verify(VENDOR)
    firmware = VENDOR.parents[1]
    # Only tracked upstream files at the approved revision. No .pio, local
    # credentials or unsaved edits from either checkout enter the test.
    with tempfile.TemporaryDirectory(prefix="station-link-") as directory:
        root = Path(directory)
        archive = root / "upstream.tar"
        subprocess.run(["git", "-C", upstream, "archive", COMMIT, "-o", archive], check=True)
        shutil.unpack_archive(archive, root, filter="data")
        tests = root / "test/test_station"
        tests.mkdir()
        shutil.copyfile(firmware / "test/test_adaptive_profile.cpp", tests / "test_main.cpp")
        for path in ("include", "lib/FortMeter/src"):
            dest = root / "station" / path
            dest.mkdir(parents=True)
            for header in (firmware / path).glob("*.h"):
                if not header.name.endswith(".local.h"):
                    shutil.copyfile(header, dest / header.name)
        for rule in (0, 1):
            flags = ("-Istation/include -DADAPTIVE_LORA_SECURE_APP_ONLY=1 "
                     f"-DADAPTIVE_LORA_SCHEDULER={rule}")
            subprocess.run(["pio", "test", "-e", "native", "-f", "test_station"], cwd=root,
                           env=dict(os.environ, PLATFORMIO_BUILD_DIR=f".pio/station{rule}",
                                    PLATFORMIO_BUILD_FLAGS=flags), check=True)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("Usage: python tools/test_adaptive_profile.py PATH_TO_ADAPTIVE_LORA")
    main(Path(sys.argv[1]).resolve())
