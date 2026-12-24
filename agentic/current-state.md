# Current state

Last updated: 24 December 2026. Only what is true now and what is open. Replace old facts, do not add a log. No key, password, address or reading here. The website side is in `agentic/current-state.md` of the website repository.

## Versions

- 4.2.0-rc.17 corrects the findings of the second audit of 24 December 2026, see [CHANGELOG.md](../CHANGELOG.md). rc.15, rc.16 and rc.17 have not run on a board. On the bench, first try the restart button near a full hour, a start with a busy file system, and the approval of a certificate with USER.
- The update rc.14 to rc.17 and the way back were checked on the computer: each version took over the simulated flash and settings of the other, 1,194 power cuts for each direction, no reading and no setting lost. This is no proof for a board. Going back to rc.14 brings back its defects, for example a trend point at a full hour that is not stored.
- `flow-02` (gas) runs rc.14 since 23 December 2026, 16:33 WIB. The arrival of its 17:00 record at the website is not confirmed.
- `flow-01` (gas) runs rc.14 since 24 December 2026, 18:21 WIB, and showed a value of the real meter on its display. A full hour with this version and the arrival of older hours at the website are not confirmed.
- Private images fit one station each. The owner keeps them.

## Next steps, in this order

1. `flow-02`: see on the website that the 17:00 record and the following hours arrived.
2. `flow-01`: see on the website that the 19:00 record of 24 December and the older hours arrived.
3. rc.17 on a bench board first, then on **one** station: not near a full hour or a checkpoint. Read the `[NVS]` and `[Capture]` lines of the start, then `nvsReadable` and `nvsFree` in `/api/system`, and one full hour on the website. Only then the second station.
4. Bench board: the [open checks](operations.md#open), first those with a meter and those over 24 hours.
5. LoRa: deliver meter records through a Gateway to the website on hardware. Only the exchange between two boards is proven.

## Open

- Live gas values reach the website only at times. [How to find the cause](operations.md#gas-live-values).
- One restart by panic on rc.10 after about 125 s. The cause is unknown and it was not seen again. Capture serial output if it returns.
- Every request opens a new TLS connection. Keeping it open needs a heap measurement first.
- No long run, no power cuts and no failing flash were tested on hardware. RS485 and clock battery are not fully checked at the stations.
- Owner decision: an access point password of its own for each station. Today all stations share the published one, so the approvals that matter need a press of USER.
- A power reading that comes back from flash behind the upload position stays on the station and is never sent. It needs three faults at once: a failed settings write, a power cut before the upload, and a day file that cannot be read for 30 minutes. A correction was left out, because it could hold back the readings of today.
- A power cut inside a settings write can lose the old value in the SDK. The value is then absent, never wrong. Settings with two banks and the readings are safe. `client4`, `floor4`, `ledger`, `iotsite`, the certificate pins, `ntp_server` and the small display settings are exposed. Two banks for them would change stored formats.
- Known and left as it is: the comparison of radio packets for the OLED uses about 52 KB flash.

## Check this file

```sh
git fetch origin && git log --oneline -5 origin/main
gh pr list --state open
gh run list --limit 5
git worktree list
```
