"""Check GitHub links, generated SVGs, netlist and version consistency (stdlib)."""
from pathlib import Path
from urllib.parse import unquote,urlsplit
import csv
import hashlib
import json
import os
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

ROOT=Path(__file__).resolve().parent.parent
errors=[]
reference=ROOT/"docs/references/habuer-field-reference.ino.txt"
if not reference.exists() or hashlib.sha256(reference.read_bytes()).hexdigest()!="6ad372465827f8636a0dd2644bd205f86be4e954c68fb18da6454d642ee1447b":errors.append("Habuer field-reference bytes or provenance changed")
def need(ok,message):
    if not ok:errors.append(message)
def exact_case(path):
    current=ROOT
    for part in path.relative_to(ROOT).parts:
        if not current.is_dir() or part not in {p.name for p in current.iterdir()}:return False
        current=current/part
    return True
def slugs(text):
    found=set();counts={}
    for heading in re.findall(r'^#{1,6}\s+(.+?)\s*#*$',text,re.M):
        slug=re.sub(r'[^\w\- ]','',heading.lower()).replace(' ','-')
        i=counts.get(slug,0);counts[slug]=i+1;found.add(slug+('-'+str(i) if i else ''))
    found.update(re.findall(r'id="([^" ]+)"',text))
    return found

if (ROOT / '.git').exists():
    markdown = [
        ROOT / name.decode('utf-8')
        for name in subprocess.check_output(['git', 'ls-files', '-z', '*.md'], cwd=ROOT).split(b'\0')
        if name
    ]
else:
    markdown = [
        *ROOT.glob('*.md'), *sorted((ROOT / 'docs').rglob('*.md')),
        *sorted((ROOT / 'web/vendor').rglob('*.md')),
        *sorted((ROOT / 'firmware/lib/AdaptiveLoRa').rglob('*.md')),
        *(p for p in sorted((ROOT / 'examples').rglob('*.md')) if '.pio' not in p.parts),
    ]
link_count=0
for file in markdown:
    text=file.read_text(encoding='utf-8')
    # Fenced examples may contain syntax resembling relative links.
    prose=re.sub(r'^```.*?^```\s*$', '', text,flags=re.M|re.S)
    targets=re.findall(r'\[[^\]\n]*\]\(([^)]+)\)',prose)
    targets+=re.findall(r'(?:src|href)="([^"]+)"',prose)
    for target in targets:
        target=target.strip().strip('<>');parsed=urlsplit(target)
        if parsed.scheme or parsed.netloc:continue
        link_count+=1
        path=Path(os.path.abspath(file.parent/unquote(parsed.path))) if parsed.path else file
        if not path.is_relative_to(ROOT) or not path.resolve().is_relative_to(ROOT):
            errors.append(f'{file.relative_to(ROOT)}: link escapes repository: {target}')
            continue
        need(path.exists(),f'{file.relative_to(ROOT)}: missing link {target}')
        if path.exists():need(exact_case(path),f'{file.relative_to(ROOT)}: wrong filename case: {target}')
        if parsed.fragment and path.suffix=='.md' and path.exists():
            need(unquote(parsed.fragment) in slugs(path.read_text(encoding='utf-8')),f'{file.relative_to(ROOT)}: missing heading in {target}')

svgs=list((ROOT/'docs/assets').rglob('*.svg'))
for file in svgs:
    try:
        tree=ET.parse(file);root=tree.getroot()
        need(root.tag.endswith('svg') and bool(root.get('viewBox')),f'{file.relative_to(ROOT)}: no SVG/viewBox')
        for el in root.iter():
            tag=el.tag.rsplit('}',1)[-1]
            need(tag not in ['script','foreignObject'],f'{file.relative_to(ROOT)}: unsupported active SVG element {tag}')
            for key,value in el.attrib.items():
                need(not key.lower().startswith('on'),f'{file.relative_to(ROOT)}: SVG event handler')
                if key.endswith('href'):need(value.startswith('#'),f'{file.relative_to(ROOT)}: external SVG resource')
    except ET.ParseError as e:errors.append(f'{file.relative_to(ROOT)}: {e}')

# All production API capabilities must be reachable and documented in the local app.
main_source='\n'.join(p.read_text(encoding='utf-8') for p in sorted((ROOT/'firmware/src').glob('*.cpp')))
device_routes=set(re.findall(r'server\.on\("(/api/[a-z0-9_/-]+)"',main_source))
web_source='\n'.join(p.read_text(encoding='utf-8') for p in (ROOT/'web').rglob('*') if p.suffix in ['.jsx','.js'] and 'vendor' not in p.parts)
# The headless storage recovery page is HTML embedded in firmware flash, not
# in the React app. It is a real browser UI consumer of /api/storage/retry.
recovery_page=ROOT/'firmware/include/storage_recovery_page.h'
if recovery_page.is_file():
    web_source+='\n'+recovery_page.read_text(encoding='utf-8')
web_routes=set(re.findall(r'/api/[a-z0-9_/-]+',web_source))
need(device_routes==web_routes,f'Web/firmware API integration differs: {device_routes ^ web_routes}')
for language_guide in ['docs/MANUAL.md', 'docs/id/MANUAL.md']:
    manual = (ROOT / language_guide).read_text(encoding='utf-8')
    documented = set()
    for anchor in ('integration-map', 'discovery-and-named-device-api'):
        section = re.search(rf'<a id="{anchor}"></a>(.*?)(?=\n<a id=|\Z)', manual, re.S)
        need(section is not None, f'{language_guide}: missing #{anchor}')
        if section:
            documented.update(re.findall(r'/api/[a-z0-9_/-]+', section.group(1)))
    need(documented == device_routes,
         f'{language_guide}: API integration map differs: {documented ^ device_routes}')

capture_header=(ROOT/'firmware/include/checkpoint_log.h').read_text(encoding='utf-8')
capture_minutes=[int(value) for value in re.search(r'CAPTURE_MINUTES\[CAPTURE_COUNT\]=\{([^}]+)\}',capture_header).group(1).split(',')]
web_minutes=[int(value) for value in re.search(r'CHECKPOINT_MINUTES=\[([^]]+)\]',(ROOT/'web/validation.js').read_text(encoding='utf-8')).group(1).split(',')]
need(capture_minutes==web_minutes==[360,390,420,450,480,1020,1050,1080,1110,1140],'Primary checkpoint schedule differs between firmware and browser')

version=re.search(r'FIRMWARE_VERSION\[\] = "([^"]+)"',(ROOT/'firmware/include/version.h').read_text(encoding='utf-8')).group(1)
package=json.loads((ROOT/'package.json').read_text(encoding='utf-8'))
need(package['version']==version,'package.json and firmware versions differ')
need(package.get('license')=='GPL-3.0-only','package.json license must be GPL-3.0-only')
need((ROOT/'.node-version').read_text(encoding='utf-8').strip()==package['engines']['node'],'Node build runtime differs from package.json')
need('README.id.md' in (ROOT/'README.md').read_text(encoding='utf-8'),'English README must link to Indonesian edition')
license_text=(ROOT/'LICENSE').read_text(encoding='utf-8')
need('Version 3, 29 June 2007' in license_text and 'END OF TERMS AND CONDITIONS' in license_text and len(license_text)>30000,'LICENSE is not the full GPLv3 text')
need((ROOT/'NOTICE').exists(),'Project license scope NOTICE missing')
if (ROOT/'package-lock.json').exists():
    lock=json.loads((ROOT/'package-lock.json').read_text(encoding='utf-8'));need(lock['version']==version,'package-lock version differs')
else:errors.append('package-lock.json missing')
need(version in (ROOT/'docs/assets/badges/firmware.svg').read_text(encoding='utf-8'),'Firmware badge version differs')
readme=(ROOT/'README.md').read_text(encoding='utf-8')
need('Firmware '+version in readme,'README firmware version differs')
for library,ver in re.findall(r'^\s+([^\n]+)@([\d.]+)\s*$',(ROOT/'firmware/platformio.ini').read_text(encoding='utf-8'),re.M):
    need(ver in readme,f'README missing pinned version {library}@{ver}')
board_pins=(ROOT/'firmware/lib/FortMeter/src/HeltecBoardPins.h').read_text(encoding='utf-8')
pins={k:int(v) for k,v in re.findall(r'(PIN_[A-Z0-9_]+)\s*=\s*(\d+)',board_pins)}
expected={'PIN_SDA':6,'PIN_SCL':7,'PIN_RX':40,'PIN_TX':42,'PIN_RS485_DE':41,'PIN_BUZZER':5,
          'PIN_USER':0,'PIN_OLED_SDA':17,'PIN_OLED_SCL':18,'PIN_OLED_RESET':21,'PIN_VEXT':36,'PIN_LED':35}
need(pins==expected,'GPIO assignment changed: update schematic routes and expected pin map together')
lora_pins={k:int(v) for k,v in re.findall(r'LORA_([A-Z0-9_]+)\s*=\s*(\d+)\b(?!\.)',board_pins)}
need(lora_pins=={'NSS':8,'SCK':9,'MOSI':10,'MISO':11,'RESET':12,'BUSY':13,'DIO1':14},'Radio GPIO assignment differs from the documented netlist')
with (ROOT/'docs/wiring-lora.csv').open(encoding='utf-8') as f:lora_nets=list(csv.DictReader(f))
for pin in lora_pins.values():need(any('ESP32.GPIO'+str(pin)==r['from'] for r in lora_nets),'Radio GPIO absent from netlist: '+str(pin))
need(not set(lora_pins.values())&set(pins.values()),'Radio pin overlaps an installed peripheral')

with (ROOT/'docs/wiring-netlist.csv').open(newline='',encoding='utf-8') as f:rows=list(csv.DictReader(f))
all_endpoints={r[k] for r in rows for k in ['from','to']}
for pin in pins.values():need('ESP32.GPIO'+str(pin) in all_endpoints,f'GPIO{pin} absent from netlist')
need('FORT.58/A' in all_endpoints and 'FORT.59/B' in all_endpoints,'Fort terminal mapping missing')
need(not any('FORT.70' in x for x in all_endpoints),'Switch-input COM must not be wired as RS485 ground')
need((ROOT/'AGENTS.md').exists(),'Root AGENTS.md missing')
debug_source=(ROOT/'firmware/lib/FortMeter/src/FortDiagnostics.h').read_text(encoding='utf-8')
debug_version=re.search(r'Meter diagnostics ([0-9a-z.-]+) \|',debug_source).group(1)
library_version=re.search(r'^version=(.+)$',(ROOT/'firmware/lib/FortMeter/library.properties').read_text(),re.M).group(1)
need(debug_version==library_version==version,'Firmware, FortMeter and diagnostic version differ')
for name, manual_path in [('README.md', 'docs/MANUAL.md'), ('README.id.md', 'docs/id/MANUAL.md')]:
    sketch_guide = (ROOT / 'examples/FortSerialDebug' / name).read_text(encoding='utf-8')
    need('FortSerialDebug ' + debug_version in sketch_guide, f'{name}: diagnostic version mismatch')
    for token in ('Serial Monitor', 'INPUT', 'OUTPUT', 'Newline'):
        need(token in sketch_guide, f'{name}: missing explicit diagnostic workflow {token}')
    manual = (ROOT / manual_path).read_text(encoding='utf-8')
    for token in ('REPORT_END', 'rxcheck', 'check connected', 'check isolated'):
        need(token in manual, f'{manual_path}: missing diagnostic workflow {token}')
for recipe in (ROOT/'examples/FortSerialDebug/cases').glob('*.txt'):
    text=recipe.read_text(encoding='utf-8')
    need(text.startswith('# INPUT: Arduino IDE Serial Monitor'),f'{recipe.name}: command destination missing')
    need('OUTPUT to support chat' in text,f'{recipe.name}: output destination missing')
diagnostic_result=subprocess.run([sys.executable,str(ROOT/"tools/build-diagnostic.py"),"--check"],capture_output=True,text=True)
need(diagnostic_result.returncode==0,diagnostic_result.stderr.strip() or diagnostic_result.stdout.strip())
oled_result=subprocess.run([sys.executable,str(ROOT/'tools/build-oled.py'),'--check'],capture_output=True,text=True)
need(oled_result.returncode==0,oled_result.stderr.strip() or oled_result.stdout.strip())
web_result=subprocess.run([sys.executable,str(ROOT/'tools/check_web.py')],capture_output=True,text=True)
need(web_result.returncode==0,web_result.stderr.strip() or web_result.stdout.strip())
result=subprocess.run([sys.executable,str(ROOT/'tools/generate_docs.py'),'--check'],capture_output=True,text=True)
need(result.returncode==0,result.stderr.strip() or result.stdout.strip())
if errors:
    print('\n'.join('FAIL: '+e for e in errors));raise SystemExit(1)
print(f'PASS: {len(markdown)} Markdown files, {link_count} local links/anchors, {len(svgs)} SVGs, {len(rows)} wires, pin map and version {version}')
