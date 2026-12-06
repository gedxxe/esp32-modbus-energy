# Firmware worker spec template

Extends the shared template in the website repository (`agentic/prompts/worker-spec-template.md`). Fill every field.

```markdown
ROLE: <worker>, firmware task <id>: <one sentence>.

READ FIRST: agentic/README.md, agentic/policies/guardrails.md, AGENTS.md sections <names>, docs/MANUAL.md or docs/REFERENCE.md sections <names>, source files <list>.

BASE AND TARGET: branch `<fix/...>` from origin/main; PR into main. Version bump to 4.2.0-rc.<N> only if this is a release (file set in agentic/skills/release.md).

HARDWARE: <none | needs board on COM8>. If needed: check the port ONCE with `"$USERPROFILE/.platformio/penv/Scripts/python.exe" -m serial.tools.list_ports -v`; if absent, skip hardware steps and report them PENDING. Never erase flash. Passive serial only (dtr/rts False before open).

SECRETS: if a provisioned build is needed, copy firmware/include/iot_credentials.local.h from the owner's checkout only after `git check-ignore` confirms it is ignored; delete the copy at the end; never print it.

EXCLUSIVE FILES: <list>. Do NOT touch: TLS/Wi-Fi settings, upload priorities, pins, LoRa, OLED, platformio.ini <unless the task says so>.

REQUIREMENTS (numbered, testable): ...

EVIDENCE: tools/test.ps1 exit 0; check_docs PASS; check_web PASS (if web/ changed, rebuild with Node 24.22.1); security_audit --current PASS; provisioned build RAM/Flash lines; serial evidence for hardware steps.

RULES: one PlatformIO build at a time; never interrupt package installs; do not poll CI; no force push.
DELIVERABLE: worker_done with PR URL, head SHA, evidence, hardware status (done/PENDING), git status of worktree and owner checkout.
```
