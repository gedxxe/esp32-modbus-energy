# Guardrails

What an agent must not do near hardware and data, and the lessons behind it. The binding rules and the approvals are in [AGENTS.md](../AGENTS.md#binding-rules).

## Near hardware

- Touch a board only when the task says so. A connected board can be an installed station with records.
- Know unit, version, wires and image before you flash. If one is unknown, stop.
- No second serial reader, no second build, no polling for a port. A hardware step that cannot run is reported as pending.
- Do not flash or restart near a full hour (gas) or a checkpoint (power). That reading cannot be taken later.
- Do not leave a unit alone when its new limits have run for only a few minutes.
- Keep a copy of the old flash content before an update. It holds the device key and passwords: never in Git or chat.

## Near data

- Copy records out before any recovery step. Never format because something looks empty or damaged.
- Do not delete `.bad`, `.bak` or staging files on a station. They can be the only good copy.
- Say what a value is: measured on a board, measured on a computer, calculated or estimated.
- Say what a statement rests on. "Works" means that you read the result.

## Lessons

On 22 December 2026 a gas station showed Connected and delivered no new hourly records. Four images were flashed on site in one evening. The later audit found 53 defects in Client and Gateway.

- **Fixed heap limit.** The limit of an older build was above the usual free heap, so uploads waited, and no serial line said why. Rule: build a limit from named parts with their source, and log every refusal.
- **Limit lowered from four samples.** A longer certificate chain or an open page needs more. Rule: collect several minutes of serial lines, the version and the state of the page before you change a limit.
- **Total heap looked sufficient.** The heap has four separate areas, and one allocation cannot span two. Rule: look at free heap and largest block. About 10 KB of a Wi-Fi login stay in use: do not count them twice.
- **A failed open looked like a missing file.** Opening a file needs memory. Rule: `R6` and `R7`.
- **One refused record stopped a stream until the next restart.** Rule: every state has a next attempt. Give up a record only when the server refused exactly this one while it accepts others, and log it.
- **Two counters were mixed up**, and a wrong statement about waiting records followed. Rule: read in the code what a counter counts. Correct a wrong statement at once.
- **Connected was read as delivered.** Rule: look at the time of the newest stored record.
- **An assumption was treated as the cause.** Rule: it stays a hypothesis until a test or a measurement shows it. Write the failing host test first.
- **An old core dump explained a new restart.** Rule: compare the ELF first.
- **Several agents in one worktree.** Rule: commit by path and read the state of others from Git.
