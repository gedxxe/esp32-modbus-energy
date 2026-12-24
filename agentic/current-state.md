# Current state

Last updated: 24 December 2026. Only what is true now and what is open. Replace old facts, do not add a log. No key, password, address or reading here. The website side is in `agentic/current-state.md` of the website repository.

## Versions

- 4.2.0-rc.16 corrects the findings of the audit of 24 December 2026, see [CHANGELOG.md](../CHANGELOG.md). rc.15 and rc.16 have not run on a board. On the bench, first try the restart button near a full hour and a start with a busy file system.
- `flow-02` (gas) runs rc.14 since 23 December 2026, 16:33 WIB. The arrival of its 17:00 record at the website is not confirmed.
- `flow-01` (gas) waits for its update. Its version and wires are not known for certain. An image before rc.9 cannot read a meter on Rev.5 wiring.
- Private images fit one station each. The owner keeps them.

## Next steps, in this order

1. `flow-02`: see on the website that the 17:00 record and the following hours arrived.
2. `flow-01`: read version and wires, update it with its own image, and stay for one full hour.
3. Bench board: the [open checks](operations.md#open), first those with a meter and those over 24 hours.
4. LoRa: deliver meter records through a Gateway to the website on hardware. Only the exchange between two boards is proven.

## Open

- Live gas values reach the website only at times. [How to find the cause](operations.md#gas-live-values).
- One restart by panic on rc.10 after about 125 s. The cause is unknown and it was not seen again. Capture serial output if it returns.
- Every request opens a new TLS connection. Keeping it open needs a heap measurement first.
- No long run, no power cuts and no failing flash were tested on hardware. RS485 and clock battery are not fully checked at the stations.
- Owner decision: how a changed certificate of the login server is approved. Proposal: also ask for a press of USER at the unit.
- Owner decision: whether the station needs IP forwarding between its access point and the Wi-Fi network. Proposal: switch it off with the next change of SDK options (`B2`).
- The page bundle is 17 bytes below its limit (`I6`). The next change of the page must also save space.
- Leftover checkpoint files of days without recording are not deleted. A day change retires one exact day (`R11`).
- Known and left as it is: the comparison of radio packets for the OLED uses about 52 KB flash.

## Check this file

```sh
git fetch origin && git log --oneline -5 origin/main
gh pr list --state open
gh run list --limit 5
git worktree list
```
