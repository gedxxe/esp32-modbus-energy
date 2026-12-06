# Agentic workspace (firmware)

Operating manual for AI agents working on the Energy Station firmware. The team model (Claude as auditor/coordinator, Codex workers through Orca), the owner profile, approval gates and prompt templates are shared with the website repository and live there: `gedxxe/Midea-JRE-UNILAND-Waste-Calculator`, folder `agentic/` (start with its `README.md` and `workflows/current-state.md`).

`AGENTS.md` in this repository remains the binding firmware decision record and hardware rules. This folder covers how to build, flash, observe and release safely, and where the firmware work stands.

## Read in this order

1. [policies/guardrails.md](policies/guardrails.md): firmware-specific never/always rules.
2. [workflows/current-state.md](workflows/current-state.md): release on `main`, what the installed station runs, open issues.
3. [skills/build-and-flash.md](skills/build-and-flash.md): PlatformIO, SDK cache, upload, recovery.
4. [skills/serial-and-status.md](skills/serial-and-status.md): passive serial capture, `/api/status`, crash decoding.
5. [skills/release.md](skills/release.md): versioning, docs checks, CI and merge.
6. `AGENTS.md`, `docs/MANUAL.md` (wiring, building and flashing, commissioning, operation), `docs/REFERENCE.md` (registers, protocols, design) and `docs/VALIDATION.md`, each with an Indonesian edition in `docs/id/`.

## Layout

| Folder | Contents |
| --- | --- |
| [agents/](agents/README.md) | Pointer to the shared role definitions. |
| [skills/](skills/) | Build and flash, serial and status, release. |
| [policies/](policies/guardrails.md) | Firmware guardrails. |
| [workflows/](workflows/current-state.md) | Current state and open hardware work. |
