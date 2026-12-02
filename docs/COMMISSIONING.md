# Commissioning and acceptance

**English** · [Bahasa Indonesia](id/COMMISSIONING.md)

Start with the actual model and serial settings. For Fort, the standalone ModbusMaster sketch read the meter successfully with a manual transceiver and GPIO4 direction. Use those wiring settings for the installed station and record its own results. [Power meter profiles](METER_PROFILES.md) · [Gas flow setup](FLOW_METER.md)

## Checkpoint acceptance

Before field acceptance, verify the RTC date and WIB time against the meter/operator reference. Keep the logger powered through a real scheduled checkpoint with the phone disconnected and router unavailable, then reconnect later and compare the saved cumulative reading, actual timestamp and CSV with the meter observation. Verify all ten configured schedule entries through the native clock-injection tests rather than changing an installed production clock to fabricate earlier records.

After exporting a test day's records, perform a planned power-cycle test and verify that the saved row remains unchanged. An unavailable meter through the complete five-second admission window must yield Missed, not a value taken later. Confirm that a new-day archive and an older-day download remain readable, that both OLED capture pages show the record date, and that storage failure is visible without overwriting an unarchived earlier day. These physical checks complement the native CRC/fault tests and browser mock checks.

## Bench checks

Boot the Heltec without a serial monitor, join its AP and confirm the firmware and target in the dashboard footer. Test the onboard OLED, USER button and passive buzzer. A failed archive mount requires the physical procedure in [storage recovery](POWER_LOSS.md).

With A/B disconnected, run a bounded diagnostic and retain its output. RX with the meter disconnected is local activity. For a UART-only loopback on Rev.3, remove the module TTL leads and temporarily join TX GPIO47 to RX GPIO48. The expected result is an exact TX echo, which the validator rejects. Remove the jumper and reconnect the module before testing the meter.

## Fort connection and scaling

Follow [Rev.3 wiring](WIRING.md), then match ID, baud and parity with CONi. Use the web **Command input + Run command** for each command in the table. Keep the resulting **OUTPUT**, including raw TX/RX and the 0x00 result from the 0x0058 probe. Copy that output to the support chat if needed.

| Command | What to compare |
| --- | --- |
| `status`, then `intermediate` | Saved format, direction, and the intermediate probe output |
| `reg 0042 2`, `reg 006A 2`, `reg 0080 1` | Voltage, power, and frequency on the corresponding display pages |
| `reg 0082 2` | Secondary import counter, with PT numerator, PT denominator and CT checked separately |
| `primary` | Candidate float orders against the physical reading |

A CRC-valid exception confirms protocol contact. Data and scaling acceptance require a valid register response and comparison with the meter.

## Scan checks

Test a known ID at the saved format before expanding the range. A result should require two valid transactions, remain unapplied until selected and preserve direction when saved. Cancellation must interrupt a receive wait and restore the saved connection. Keep the output for invalid ID/CRC/timeout cases without interpreting those counters as component-presence sensors.

## Scheduled intervals and recovery

Set phone time after verifying its date/timezone, then compare the displayed WIB clock with the RTC and a restart. Check a complete morning/evening boundary, a deliberately interrupted interval and preserved completed rows. Invalid time, changed CT/PT, gaps and counter reset must not create complete consumption. Verify CSV exports and backup-preserving recovery after a deliberate, recorded power-cut test.

## Acceptance record

Retain firmware version/commit, physical module and wiring mode, meter menu values, raw words, display comparisons, RTC checks, interval/CSV samples and observed heap/stack headroom. The core monitor is a tick-sampling aid rather than an instruction profiler, and multi-client AP latency still needs an on-target run. [VALIDATION](VALIDATION.md) distinguishes these checks from local compiler/native/browser results.

From the web Wi-Fi panel, verify AP-only, client and combined modes with a known 2.4 GHz network. Record the DHCP address, the 15-second client-mode AP grace and fallback when the router is removed. Check password retention, a rejected invalid credential, recovery after reboot and a router subnet that overlaps 192.168.4.0/24. Confirm UART polling continues during reconnect attempts, then return to the intended deployment mode.

In combined mode, repeat the test with a router on a different channel from the station's initial AP channel 6. Note whether phones follow the channel change or need to rejoin. Connect four AP clients, then try joining from a fifth before freeing a slot. Check that a phone can reach the local dashboard after accepting the no-internet prompt. If a reset occurs during Wi-Fi traffic, record the boot reset reason and check the station's supply at the board during the test. The firmware uses the SDK's default Wi-Fi transmit power. [Dashboard connection and recovery](WEB.md#reach-the-application)

Set the OLED screensaver to ten seconds and wait for the animation. Hold USER beyond 900 ms to wake it and verify that mute and navigation stay unchanged. Release USER and press again to check normal control. Check orientation, timeout persistence after reboot and disabled playback. Check dashboard access and acquisition during a full animation loop.
