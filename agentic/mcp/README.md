# Tools

No custom MCP server is used. Agents use these through the shell:

| Tool | Use | Notes |
| --- | --- | --- |
| PlatformIO Core (pioarduino `55.03.311`) | Build, upload | Shared core `%USERPROFILE%\.platformio`; SDK cache `midea-sdk-cache/<key>`. One build at a time. |
| esptool 5 (bundled) | Upload, image info | Set `PYTHONIOENCODING=utf-8` when redirecting output on Windows. |
| pyserial | Passive serial capture, port listing | Set `dtr`/`rts` False before `open()`. |
| xtensa `addr2line` (toolchain-xtensa-esp-elf) | Crash decoding | Only with the ELF whose SHA matches the dump. |
| Node 24.22.1 | `tools/build-web.cjs` reproducible web assets | Other Node versions are refused by the build script. |
| Python 3 tools in `tools/` | Docs, web, security, schema checks | See [../hooks/README.md](../hooks/README.md). |
| GitHub CLI `gh` | PRs, checks, merge | `gedxxe/esp32-modbus-energy`; merge with `--match-head-commit`. |
| Orca CLI | Worker orchestration | Recipe in the website repository `agentic/skills/orca-orchestration.md`. |
