# Agentic workspace (firmware)

Operating manual for AI agents working on the Energy Station firmware. The team model (Claude as auditor/coordinator, Codex workers through Orca), the owner profile, approval gates, prompt templates (including `agentic/prompts/new-auditor-session.md`) and the cross-repository backlog (`agentic/workflows/backlog.md`) are shared with the website repository and live there: `gedxxe/Midea-JRE-UNILAND-Waste-Calculator`, folder `agentic/` (start with its `README.md` and `workflows/current-state.md`).

`AGENTS.md` in this repository remains the binding firmware decision record and hardware rules. This folder covers how to build, flash, observe and release safely, and where the firmware work stands.

## Read in this order

1. [policies/guardrails.md](policies/guardrails.md): firmware-specific never/always rules, and [policies/lessons.md](policies/lessons.md): rules from the upload incident of 2026-12-22.
2. [workflows/current-state.md](workflows/current-state.md): release on `main`, what the installed station runs, open issues.
3. [skills/build-and-flash.md](skills/build-and-flash.md): PlatformIO, SDK cache, upload, recovery.
4. [skills/serial-and-status.md](skills/serial-and-status.md): passive serial capture, `/api/status`, crash decoding.
5. [skills/release.md](skills/release.md): versioning, docs checks, CI and merge.
6. `AGENTS.md`, `docs/MANUAL.md` (wiring, building and flashing, commissioning, operation), `docs/REFERENCE.md` (registers, protocols, design) and `docs/VALIDATION.md`, each with an Indonesian edition in `docs/id/`.

## Layout

| Folder | Contents |
| --- | --- |
| [agents/](agents/README.md) | Pointer to the shared role definitions and firmware-specific worker expectations. |
| [skills/](skills/build-and-flash.md) | [Build and flash](skills/build-and-flash.md), [serial and status](skills/serial-and-status.md), [release](skills/release.md). |
| [prompts/](prompts/worker-spec-firmware.md) | [Firmware worker spec](prompts/worker-spec-firmware.md) and [hardware session](prompts/hardware-session.md) templates. |
| [policies/](policies/guardrails.md) | [Firmware guardrails](policies/guardrails.md) and [lessons from the field](policies/lessons.md). |
| [workflows/](workflows/current-state.md) | [Current state](workflows/current-state.md) and the [gas live upload investigation](workflows/iot-gas-live.md). |
| [mcp/](mcp/README.md) | Tools agents use (PlatformIO, esptool, pyserial, addr2line, Node, gh, Orca). No plugins; a new library, package or extension needs a concrete reason, a pinned version and the owner's approval. |
| [hooks/](hooks/README.md) | Local checks and the CI jobs. |

## Keep this folder current

Update [workflows/current-state.md](workflows/current-state.md) after every release, flash or field observation: what `main` contains, what the installed station runs, and the next hardware step. Never record device keys, Wi-Fi passwords or operational readings here.
