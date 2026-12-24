"""Check documents, figures, wiring lists and versions against the source (standard library only).

python tools/check_docs.py    prints every fault as FAIL and stops with 1, or prints PASS
"""
from pathlib import Path
from urllib.parse import unquote, urlsplit
import csv
import hashlib
import json
import os
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parent.parent
MANUALS = ("docs/MANUAL.md", "docs/MANUAL.id.md")
# People get few documents. A new file needs a decision of the owner (agentic/decisions.md, N1).
DOCUMENTS = {"README.md", "CHANGELOG.md", "AGENTS.md", *MANUALS, "docs/REFERENCE.md",
             "docs/engineering/WEBSITE_CONTRACT_V0_2_0.md", "agentic/current-state.md",
             "agentic/decisions.md", "agentic/figure-style.md", "agentic/guardrails.md", "agentic/operations.md"}
VENDORED_DOCUMENTS = {"web/vendor/react-bits/LICENSE.md", "web/vendor/react-bits/README.md",
                      "firmware/lib/AdaptiveLoRa/PROVENANCE.md"}
# Vendored code names documents of its own repository. The two tools name removed documents on purpose.
NO_REFERENCES = ("firmware/lib/AdaptiveLoRa/", "web/vendor/", "tools/security_audit.py", "tools/check_docs.py")
SKIP = {".git", ".pio", ".dummy", "node_modules", "output", "tmp", "__pycache__", "managed_components"}

errors = []


def need(ok, message):
    if not ok:
        errors.append(message)


def read(name):
    path = ROOT / name
    if not path.is_file():
        need(False, f"{name}: file missing")
        return ""
    return path.read_text(encoding="utf-8")


def find(pattern, name, flags=0):
    match = re.search(pattern, read(name), flags)
    need(match, f"{name}: pattern not found: {pattern}")
    return match.group(1) if match else ""


def git_files(*options):
    out = subprocess.check_output(["git", "ls-files", "-z", *options], cwd=ROOT)
    return [name for name in out.decode("utf-8").split("\0") if name]


def list_files():
    """All files of the repository, also new ones that are not ignored. Works in an unpacked release too."""
    if (ROOT / ".git").exists():
        names = set(git_files("--cached", "--others", "--exclude-standard"))
        return sorted(name for name in names if (ROOT / name).is_file())
    found = []
    for folder, folders, names in os.walk(ROOT):
        folders[:] = [name for name in folders if name not in SKIP]
        found += [(Path(folder) / name).relative_to(ROOT).as_posix() for name in names]
    return sorted(found)


def exact_case(path):
    current = ROOT
    for part in path.relative_to(ROOT).parts:
        if not current.is_dir() or part not in {p.name for p in current.iterdir()}:
            return False
        current = current / part
    return True


def anchors(text):
    found, counts = set(), {}
    for heading in re.findall(r"^#{1,6}\s+(.+?)\s*#*$", text, re.M):
        slug = re.sub(r"[^\w\- ]", "", heading.lower()).replace(" ", "-")
        i = counts.get(slug, 0)
        counts[slug] = i + 1
        found.add(slug + (f"-{i}" if i else ""))
    found.update(re.findall(r'id="([^" ]+)"', text))
    return found


def check_document_list(files):
    documents = [name for name in files if name.lower().endswith((".md", ".markdown", ".rst"))]
    for name in documents:
        need(name in DOCUMENTS | VENDORED_DOCUMENTS,
             f"{name}: not in the list of documents; put the text into an existing one")
    for name in sorted(DOCUMENTS):
        need((ROOT / name).is_file(), f"{name}: file missing")
    return documents


def check_links(documents):
    count = 0
    for name in documents:
        file = ROOT / name
        # Fenced examples may contain syntax resembling relative links.
        prose = re.sub(r"^```.*?^```\s*$", "", file.read_text(encoding="utf-8"), flags=re.M | re.S)
        targets = re.findall(r"\[[^\]\n]*\]\(([^)]+)\)", prose) + re.findall(r'(?:src|href)="([^"]+)"', prose)
        for target in targets:
            target = target.strip().strip("<>")
            parsed = urlsplit(target)
            if parsed.scheme or parsed.netloc:
                continue
            count += 1
            path = Path(os.path.abspath(file.parent / unquote(parsed.path))) if parsed.path else file
            if not path.is_relative_to(ROOT) or not path.resolve().is_relative_to(ROOT):
                errors.append(f"{name}: link escapes repository: {target}")
                continue
            need(path.exists(), f"{name}: missing link {target}")
            if path.exists():
                need(exact_case(path), f"{name}: wrong filename case: {target}")
                if parsed.fragment and path.suffix == ".md":
                    need(unquote(parsed.fragment) in anchors(path.read_text(encoding="utf-8")),
                         f"{name}: missing heading in {target}")
    return count


def check_references(files):
    """Comments and texts of the source name documents and anchors that exist."""
    for name in files:
        if name.startswith(NO_REFERENCES) or name.lower().endswith((".md", ".svg", ".pdf", ".rle", ".woff2")):
            continue
        text = (ROOT / name).read_text(encoding="utf-8", errors="replace")
        for document, anchor in set(re.findall(r"\b(docs/[\w./-]*?\.md)\b(?:#([\w-]+))?", text)):
            if not (ROOT / document).is_file():
                errors.append(f"{name}: names the missing document {document}")
            elif anchor:
                need(anchor in anchors(read(document)), f"{name}: missing heading in {document}#{anchor}")


def check_svgs():
    svgs = sorted((ROOT / "docs/assets").rglob("*.svg"))
    tracked = set(git_files("docs/assets")) if (ROOT / ".git").exists() else None
    for file in svgs:
        name = file.relative_to(ROOT).as_posix()
        # generate_docs.py draws a forgotten figure again, so git diff does not show it.
        need(tracked is None or name in tracked, f"{name}: not in Git, add it")
        try:
            root = ET.parse(file).getroot()
        except ET.ParseError as error:
            errors.append(f"{name}: {error}")
            continue
        need(root.tag.endswith("svg") and root.get("viewBox"), f"{name}: no SVG/viewBox")
        for element in root.iter():
            tag = element.tag.rsplit("}", 1)[-1]
            need(tag not in ("script", "foreignObject"), f"{name}: unsupported active SVG element {tag}")
            for key, value in element.attrib.items():
                need(not key.lower().startswith("on"), f"{name}: SVG event handler")
                if key.endswith("href"):
                    need(value.startswith("#"), f"{name}: external SVG resource")
    return len(svgs)


def check_api():
    """Every route of the firmware is used by the page and documented in both manuals."""
    source = "\n".join(p.read_text(encoding="utf-8") for p in sorted((ROOT / "firmware/src").glob("*.cpp")))
    device = set(re.findall(r'server\.on\("(/api/[a-z0-9_/-]+)"', source))
    need(device, "No API route found in firmware/src")
    # A website can point its own name to the station, so every route checks the Host header first.
    for route, start in re.findall(r'server\.on\("(/api/[a-z0-9_/-]+)",HTTP_\w+,\[[^\]]*\](?:\(\))?\{\s*(?://.*\s*)*(.{0,60})', source):
        need(re.match(r"if\(!(?:authorizePost|admitRead|requestedByAddress|hooks\.(?:admit|authorize|authorized\|\|!hooks\.authorized)|authorized)\b", start),
             f"{route}: the handler does not check the Host header first")
    # A page of another site must not show the dashboard in a frame and lead a click to it.
    for start in (r"void serveAsset\(.*\{", r'server\.on\("/storage-recovery",HTTP_GET,\[\]\{'):
        need(re.search(start + r'\s*server\.sendHeader\("X-Frame-Options","DENY"\);', source),
             f"X-Frame-Options is missing after {start}")
    page = "\n".join(p.read_text(encoding="utf-8") for p in (ROOT / "web").rglob("*")
                     if p.suffix in (".jsx", ".js") and "vendor" not in p.parts)
    # The storage recovery page is HTML inside the firmware, a real user of /api/storage/retry.
    recovery = ROOT / "firmware/include/storage_recovery_page.h"
    if recovery.is_file():
        page += "\n" + recovery.read_text(encoding="utf-8")
    used = set(re.findall(r"/api/[a-z0-9_/-]+", page))
    need(device == used, f"Web/firmware API integration differs: {sorted(device ^ used)}")
    for name in MANUALS:
        documented, text = set(), read(name)
        for anchor in ("integration-map", "discovery-and-named-device-api"):
            section = re.search(rf'<a id="{anchor}"></a>(.*?)(?=\n<a id=|\Z)', text, re.S)
            need(section, f"{name}: missing #{anchor}")
            if section:
                documented.update(re.findall(r"/api/[a-z0-9_/-]+", section.group(1)))
        need(documented == device, f"{name}: API integration map differs: {sorted(documented ^ device)}")


def check_manuals(version):
    texts = [read(name) for name in MANUALS]
    for what, pattern in (("anchors", r'<a id="([^"]+)"'), ("figures", r"!\[[^\]]*\]\(([^)]+)\)")):
        first, second = (re.findall(pattern, text) for text in texts)
        if first != second:
            at = next((i for i, (a, b) in enumerate(zip(first, second)) if a != b), min(len(first), len(second)))
            errors.append(f"The manuals have different {what}, first at number {at + 1}: "
                          f"{first[at:at + 1]} and {second[at:at + 1]}")
    for name, text in zip(MANUALS, texts):
        # The manual is also the guide of the standalone sketch.
        for token in ("REPORT_END", "rxcheck", "check connected", "check isolated",
                      "Serial Monitor", "INPUT", "OUTPUT", "Newline"):
            need(token in text, f"{name}: missing diagnostic workflow {token}")
        for found in re.findall(r"(?:FortSerialDebug |FortMeter-library-v)(\d+\.\d+\.\d+(?:-rc\.\d+)?)", text):
            need(found == version, f"{name}: names the sketch or library version {found}")
    # tools/package.py cuts FLASHING.md out of chapter 3.
    need(re.search(r"^## 3\. .*?^## 4\. ", texts[0], re.M | re.S), "docs/MANUAL.md: chapter 3 or 4 missing")


def check_schedule():
    firmware = find(r"CAPTURE_MINUTES\[CAPTURE_COUNT\]=\{([^}]+)\}", "firmware/include/checkpoint_log.h")
    page = find(r"CHECKPOINT_MINUTES=\[([^]]+)\]", "web/validation.js")
    need(re.findall(r"\d+", firmware) == re.findall(r"\d+", page)
         == "360 390 420 450 480 1020 1050 1080 1110 1140".split(),
         "Primary checkpoint schedule differs between firmware and browser")


def check_versions():
    version = find(r'FIRMWARE_VERSION\[\] = "([^"]+)"', "firmware/include/version.h")
    package = json.loads(read("package.json"))
    need(package["version"] == version, "package.json and firmware versions differ")
    need(package.get("license") == "GPL-3.0-only", "package.json license must be GPL-3.0-only")
    need(read(".node-version").strip() == package["engines"]["node"], "Node build runtime differs from package.json")
    lock = read("package-lock.json")
    need(lock and json.loads(lock)["version"] == version, "package-lock version differs")
    console = find(r"Meter diagnostics ([0-9a-z.-]+) \|", "firmware/lib/FortMeter/src/FortDiagnostics.h")
    library = find(r"^version=(.+)$", "firmware/lib/FortMeter/library.properties", re.M).strip()
    sketch = find(r"FortMeter ([0-9a-z.-]+) library ZIP", "examples/FortSerialDebug/FortSerialDebug.ino")
    need(console == library == sketch == version, "Firmware, FortMeter, sketch and diagnostic version differ")

    readme = read("README.md")
    need(re.search(re.escape("Firmware " + version) + r"(?![\w-])", readme), "README firmware version differs")
    for name in (*MANUALS, "docs/REFERENCE.md"):
        need(re.search(re.escape("firmware " + version) + r"(?![\w-])", read(name)), f"{name}: firmware version differs")
    for name, pinned in re.findall(r"^\s+([^\n]+)@([\d.]+)\s*$", read("firmware/platformio.ini"), re.M):
        need(pinned in readme, f"README missing pinned version {name}@{pinned}")
    need("## Bahasa Indonesia" in readme and "docs/MANUAL.id.md" in readme,
         "README needs the section Bahasa Indonesia and a link to the Indonesian manual")
    return version


def check_licence():
    text = read("LICENSE")
    need("Version 3, 29 June 2007" in text and "END OF TERMS AND CONDITIONS" in text and len(text) > 30000,
         "LICENSE is not the full GPLv3 text")
    need((ROOT / "NOTICE").exists(), "Project license scope NOTICE missing")


def netlist(name):
    with (ROOT / name).open(newline="", encoding="utf-8") as stream:
        return list(csv.DictReader(stream))


def check_pins():
    board = read("firmware/lib/FortMeter/src/HeltecBoardPins.h")
    pins = {k: int(v) for k, v in re.findall(r"(PIN_[A-Z0-9_]+)\s*=\s*(\d+)", board)}
    need(pins == {"PIN_SDA": 6, "PIN_SCL": 7, "PIN_RX": 40, "PIN_TX": 42, "PIN_RS485_DE": 41, "PIN_BUZZER": 5,
                  "PIN_USER": 0, "PIN_OLED_SDA": 17, "PIN_OLED_SCL": 18, "PIN_OLED_RESET": 21,
                  "PIN_VEXT": 36, "PIN_LED": 35},
         "GPIO assignment changed: update schematic routes and expected pin map together")
    radio = {k: int(v) for k, v in re.findall(r"LORA_([A-Z0-9_]+)\s*=\s*(\d+)\b(?!\.)", board)}
    need(radio == {"NSS": 8, "SCK": 9, "MOSI": 10, "MISO": 11, "RESET": 12, "BUSY": 13, "DIO1": 14},
         "Radio GPIO assignment differs from the documented netlist")
    need(not set(radio.values()) & set(pins.values()), "Radio pin overlaps an installed peripheral")

    radio_ends = {row["from"] for row in netlist("docs/wiring-lora.csv")}
    for pin in radio.values():
        need(f"ESP32.GPIO{pin}" in radio_ends, f"Radio GPIO absent from netlist: {pin}")
    rows = netlist("docs/wiring-netlist.csv")
    ends = {row[side] for row in rows for side in ("from", "to")}
    for pin in pins.values():
        need(f"ESP32.GPIO{pin}" in ends, f"GPIO{pin} absent from netlist")
    need("FORT.58/A" in ends and "FORT.59/B" in ends, "Fort terminal mapping missing")
    need(not any("FORT.70" in end for end in ends), "Switch-input COM must not be wired as RS485 ground")
    return len(rows)


def check_recipes():
    recipes = sorted((ROOT / "examples/FortSerialDebug/cases").glob("*.txt"))
    need(recipes, "examples/FortSerialDebug/cases: no recipe found")
    for recipe in recipes:
        text = recipe.read_text(encoding="utf-8")
        need(text.startswith("# INPUT: Arduino IDE Serial Monitor"), f"{recipe.name}: command destination missing")
        need("OUTPUT to support chat" in text, f"{recipe.name}: output destination missing")


def check_field_reference():
    path = ROOT / "docs/references/habuer-field-reference.ino.txt"
    need(path.exists() and hashlib.sha256(path.read_bytes()).hexdigest()
         == "6ad372465827f8636a0dd2644bd205f86be4e954c68fb18da6454d642ee1447b",
         "Habuer field-reference bytes or provenance changed")


def check_generated():
    for command in (("build-diagnostic.py", "--check"), ("build-oled.py", "--check"),
                    ("check_web.py",), ("generate_docs.py", "--check")):
        result = subprocess.run([sys.executable, str(ROOT / "tools" / command[0]), *command[1:]],
                                capture_output=True, text=True)
        if result.returncode:
            output = (result.stderr.strip() or result.stdout.strip() or "no message").splitlines()
            errors.append(f"tools/{command[0]}: {output[-1]}")


def main():
    files = list_files()
    documents = check_document_list(files)
    links = check_links(documents)
    check_references(files)
    svgs = check_svgs()
    check_api()
    check_schedule()
    version = check_versions()
    check_manuals(version)
    check_licence()
    wires = check_pins()
    check_recipes()
    check_field_reference()
    check_generated()
    if errors:
        print("\n".join(f"FAIL: {error}" for error in dict.fromkeys(errors)))
        raise SystemExit(1)
    print(f"PASS: {len(documents)} documents, {links} local links/anchors, {svgs} SVGs, {wires} wires, "
          f"pin map and version {version}")


if __name__ == "__main__":
    main()
