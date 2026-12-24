"""Package the clean Heltec build and verify every released file."""
from datetime import datetime, timedelta, timezone
from pathlib import Path
import csv
import hashlib
import json
import re
import shutil
import struct
import subprocess
import sys
import zipfile

from package_guard import private_content, private_name

root = Path(__file__).resolve().parent.parent
if (root / "firmware/include/iot_credentials.local.h").exists():
    raise SystemExit("Build and package from a clean checkout without the private IoT credentials header.")
subprocess.run([sys.executable, str(root / "tools/check_docs.py")], check=True)
version_header = (root / "firmware/include/version.h").read_text()
version = re.search(r'FIRMWARE_VERSION\[\] = "([^"]+)"', version_header).group(1)
target = re.search(r'HARDWARE_TARGET\[\] = "([^"]+)"', version_header).group(1)
stem = f"midea-energy-station-{version}-{target}"
build = root / "firmware/.pio/build/heltec_v3"
release = root / "output/releases" / stem
release_firmware = release / "firmware"

root_files = [".editorconfig", ".gitattributes", ".gitignore", ".node-version",
              "README.md", "AGENTS.md", "CHANGELOG.md", "LICENSE", "NOTICE",
              "requirements-dev.txt", "package.json", "package-lock.json"]
folders = ["docs", "agentic", "web", "tools", ".github", "firmware/src", "firmware/include",
           "firmware/lib", "firmware/assets", "firmware/test", "examples/FortSerialDebug"]
skip = {".pio", ".dummy", "node_modules", "__pycache__", "managed_components"}
files = [root / name for name in root_files]
for folder in folders:
    for path in sorted((root / folder).rglob("*")):
        relative = path.relative_to(root)
        if not path.is_file() or skip.intersection(relative.parts):
            continue
        if path.suffix in {".orig", ".pyc", ".log", ".tmp"} or private_name(path.name):
            continue
        if relative.parts[:2] == ("docs", "assets") and path.match("ui-*.png"):
            continue
        if relative.as_posix() == "firmware/src/idf_component.yml":
            continue
        if folder.startswith("examples/") and (path.name in {"CMakeLists.txt", "dependencies.lock", "FortSerialDebug.ino.cpp"} or path.name.startswith("sdkconfig.")):
            continue
        files.append(path)
partitions_path = root / "firmware/heltec_8mb.csv"
dependencies = [root / name for name in ("firmware/.gitignore", "firmware/platformio.ini", "firmware/sdk-dependencies.lock")] + [partitions_path]
files.extend(dependencies)
files.extend(root / name for name in ("Fort Power Meter_User Manual_compressed.pdf",
                                      "Acrel ADL400 Manual.pdf", "Acrel ACR Modbus.pdf", "Acrel APM Modbus.pdf"))

app_path = build / "firmware.bin"
factory_path = build / "firmware.factory.bin"
if not app_path.is_file() or not factory_path.is_file():
    raise SystemExit("Build firmware with PlatformIO before packaging.")
build_inputs = dependencies + [p for p in files if p.relative_to(root).parts[:2] in
                               {("firmware", "src"), ("firmware", "include"), ("firmware", "lib")}]
if any(p.stat().st_mtime > app_path.stat().st_mtime for p in build_inputs):
    raise SystemExit("Firmware sources are newer than the app image. Rebuild before packaging.")

with partitions_path.open(encoding="utf-8") as stream:
    layout = [tuple(part.strip() for part in row) for row in csv.reader(line for line in stream if not line.startswith("#"))]
expected_types = [("data", "nvs", 1, 2), ("data", "ota", 1, 0), ("app", "ota_0", 0, 16),
                  ("app", "ota_1", 0, 17), ("data", "spiffs", 1, 130), ("data", "coredump", 1, 3)]
if len(layout) != len(expected_types):
    raise SystemExit("Unexpected Heltec partition count.")
partition_data = (build / "partitions.bin").read_bytes()
last_end = 0x9000
for index, ((name, kind, subtype, offset, size, _), expected) in enumerate(zip(layout, expected_types)):
    start, length = int(offset, 16), int(size, 16)
    entry = struct.unpack_from("<HBBII16sI", partition_data, index * 32)
    if ((kind, subtype) != expected[:2] or entry[:5] != (0x50AA, *expected[2:], start, length)
            or entry[5].rstrip(b"\0").decode("ascii") != name or start < last_end):
        raise SystemExit(f"Unexpected partition entry {name}.")
    last_end = start + length
digest_offset = len(layout) * 32
if (last_end != 8 * 1024 * 1024 or partition_data[digest_offset:digest_offset+16] != b"\xeb\xeb" + b"\xff"*14
        or hashlib.md5(partition_data[:digest_offset]).digest() != partition_data[digest_offset+16:digest_offset+32]):
    raise SystemExit("Invalid Heltec flash limit or partition MD5 record.")

app = app_path.read_bytes()
factory = factory_path.read_bytes()
for image_path, image in ((app_path, app), (factory_path, factory)):
    if found := private_content(image):
        raise SystemExit(f"{image_path.name} holds a compiled {' and '.join(found)}. Rebuild without the private header.")
bootloader = (build / "bootloader.bin").read_bytes()
if len(app) > int(layout[2][4], 16) or not factory.startswith(bootloader):
    raise SystemExit("App exceeds app0 or merged bootloader differs from the built image.")
if factory[0x8000:0x8000 + len(partition_data)] != partition_data or factory[0x10000:] != app:
    raise SystemExit("Merged image does not contain the expected partition table and app.")
boot_app0 = factory[0xe000:0x10000]
if struct.unpack_from("<I", boot_app0)[0] != 1:
    raise SystemExit("Merged image does not select app0.")
if bootloader[0] != 0xe9 or bootloader[3] >> 4 != 3:
    raise SystemExit("Bootloader header is not configured for 8 MB flash.")

release_firmware.mkdir(parents=True, exist_ok=True)
images = {
    "bootloader.bin": bootloader, "partitions.bin": partition_data, "boot_app0.bin": boot_app0,
    "energy-station-app.bin": app, "energy-station-factory.bin": factory,
}
for name, image in images.items():
    (release_firmware / name).write_bytes(image)
manual = (root / "docs/MANUAL.md").read_text(encoding="utf-8")
chapter = re.search(r"^## 3\. .*?(?=^## 4\. )", manual, re.M | re.S)
if not chapter:
    raise SystemExit("docs/MANUAL.md has no chapter 3 followed by chapter 4 for FLASHING.md.")
# Figures and anchors have no use in a single file next to the images.
guide = re.sub(r"^(?:<a id=.*</a>|!\[.*\]\(.*\))\n+", "", chapter.group(0), flags=re.M)
guide = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", guide)
(release_firmware / "FLASHING.md").write_text(
    guide.strip() + "\n\nSection numbers refer to docs/MANUAL.md of this release.\n", encoding="utf-8")
subprocess.run([sys.executable, str(root / "tools/package-library.py")], check=True)
library = root / f"output/FortMeter-library-v{version}.zip"
shutil.copy2(library, release / library.name)

entries = {path.relative_to(root).as_posix(): path for path in files}
entries.update({f"output/firmware/{name}": release_firmware / name for name in [*images, "FLASHING.md"]})
entries[f"output/{library.name}"] = release / library.name
manifest = {
    "version": version, "target": target,
    "build_date_local": datetime.now(timezone(timedelta(hours=7))).date().isoformat(),
    "timezone": "Asia/Jakarta", "flash_bytes": 8 * 1024 * 1024, "psram_bytes": 0,
    "platform": "pioarduino 55.03.311", "arduino": "3.3.11", "esp_idf": "5.5.5",
    "license": "GPL-3.0-only", "hardware_tested": False, "iot_provisioned": False,
    "lora": {"radio": "onboard SX1262", "default_frequency_hz": 915000000,
             "enabled_by_default": False, "protocol": "Energy Station v1",
             "selectable_protocols": ["Energy Station v1", "Adaptive-LoRa v7"]},
    "web_gzip_bytes": json.loads((root / "web/bundle.json").read_text())["compressed_total"],
    "sha256": {name: hashlib.sha256(path.read_bytes()).hexdigest() for name, path in entries.items()},
}
manifest_path = release / "manifest.json"
manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
entries["output/manifest.json"] = manifest_path
archive = release.parent / f"{stem}.zip"
with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as package:
    for name, path in entries.items():
        package.write(path, f"{stem}/{name}")
with zipfile.ZipFile(archive) as package:
    if package.testzip() is not None:
        raise SystemExit("Release ZIP integrity check failed.")
    for name, digest in manifest["sha256"].items():
        if hashlib.sha256(package.read(f"{stem}/{name}")).hexdigest() != digest:
            raise SystemExit(f"ZIP hash mismatch: {name}")
print(f"Verified {archive.name}: {len(entries)} files, {archive.stat().st_size:,} bytes")
