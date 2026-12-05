# Contributing

**English** · [Bahasa Indonesia](CONTRIBUTING.id.md)

Read [AGENTS.md](AGENTS.md) for confirmed hardware and ownership rules. Keep changes focused on the supported meters and retain the FC03-only acquisition boundary. Register changes need the relevant manual image and a physical comparison, while diagnosis must follow observed evidence.

## Development tools

- pioarduino Core 6.1.19 (`python tools/setup-core.py` from the repository root).
- g++ with C++11 support for native tests.
- Python 3.10+ for SVG generation, source checks and packaging.
- Node 24.22.1 and `npm ci` when editing/testing the browser app.

The device build uses a committed generated browser header. `pio run` checks it using Python without installing Node. For browser changes, edit `web/Application.jsx`, the views in `web/views/`, `web/i18n.js` or `web/styles.css`, then run `npm run build:web`. Do not hand-edit the generated header. `npm run check:web` rebuilds in memory and compares generated output. The PlatformIO guard checks source/header hashes.

## Checks

```powershell
.\tools\test.ps1
python tools/generate_docs.py
python tools/check_docs.py
npm run check:web
npm run test:ui
cd firmware
pio run -e heltec_v3
```

On Linux/macOS, replace the native-test command with:

```sh
mkdir -p tmp
g++ -std=c++11 -Wall -Wextra -Werror -Ifirmware/include firmware/test/test_energy.cpp firmware/src/oled_frames.cpp -o tmp/fort-test
./tmp/fort-test
```

Install Chromium using `npx playwright install chromium`, or use an installed Edge with `node tools/preview-test.cjs playwright msedge`. The browser test serves the exact gzip arrays from `web_ui.h` with a simulated API. It checks EN/ID behavior, scan controls, exports, request failures, responsive widths, reduced motion and external requests. It also verifies vendored React Bits blob hashes and renders the SVG diagrams. Screenshots are simulated data, not hardware acceptance evidence.

## Documentation

English is the primary language. Add operator procedures to the [manual](docs/MANUAL.md) and technical specifications to the [reference](docs/REFERENCE.md). Update the English and Indonesian editions together. Write connected paragraphs that explain the flow and the reasons behind it, using concrete steps or tables where the reader needs to act or compare. Use complete sentences and connect details that explain the same engineering decision. Explain limits where they affect an engineering decision. SVG text/layout belongs in `tools/generate_docs.py`. Generated files must be reproducible and readable at the intended size. Preserve pin labels, Fort 58/59 and the distinction from switch-input 70/COM.

Changes to frame parsing, interval quality, recovery or debounce need meaningful native regression coverage. Changes to visible actions or language behavior need browser coverage. Update [VALIDATION](docs/VALIDATION.md) with results actually obtained, including the difference between software tests and physical commissioning.

## Version and package

Keep `version.h`, `package.json`, lockfile, badges and changelog aligned. Package the Heltec V3.4 build from `heltec_v3`.

1. Compile after the last web/firmware edit.
2. Run `python tools/package.py` from the repository-root computer terminal. The script takes the current component images and the merged image from the build directory, verifies the [documented offsets](docs/MANUAL.md#release-images) and stages the release.
3. Check the manifest SHA-256 entries and ZIP integrity. Include web source, dependency notices, guides and diagrams. Exclude build caches and installed dependencies.

`output/`, `.pio/`, `node_modules/` and temporary files are ignored by Git. Local build caches and installed dependencies may be removed after verification. PlatformIO restores its libraries/build output, and `npm ci` restores web development dependencies. Keep the committed browser header/manifest and documentation assets. Source publication and release-asset publication are separate operations. Do not substitute a binary-only ZIP for source.

## Shared meter library

Edit FortTransport.h and FortDiagnostics.h under firmware/lib/FortMeter for protocol and diagnostic behavior, then run the native suites against the actual ModbusMaster source. The old diagnostic header/generator paths remain compatibility checks. Changes to vendored ModbusMaster must update its provenance hashes and patch rather than being hidden as application code. The standalone sketch and Arduino library ZIP must continue using the same source as production.

## Third-party code

Original project code is GPL-3.0-only. `web/vendor/react-bits/` retains its own MIT + Commons Clause terms. Do not describe it as GPL or as plain MIT. Upstream files are pinned in `upstream.json` and included only as dependencies of this monitor application. React/React DOM and GSAP retain their own notices. Update [NOTICE](NOTICE) and offline `/assets/third-party.txt` whenever shipped dependencies change. The Fort PDF is a third-party reference and is not relicensed.
