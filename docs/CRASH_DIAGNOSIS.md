# Crash diagnosis

**English** · [Bahasa Indonesia](id/CRASH_DIAGNOSIS.md) · [Power interruption](POWER_LOSS.md) · [Web dashboard](WEB.md)

This guide explains how to find out why a station restarted without a serial cable attached. From 4.2.0-rc.4 the firmware keeps three pieces of evidence across a restart: the ESP-IDF reset reason of the current boot, a short boot history in NVS, and the ESP-IDF core dump that the SDK writes to the `coredump` flash partition (`0x7F0000`, 64 KiB) when the CPU panics.

## What each reset reason means

The dashboard shows the reason under **Device → Restart and checkpoint recovery**, and `GET /api/crash` returns it as `resetReason`.

| Reason | Typical cause | What to check |
| --- | --- | --- |
| `power_on` | Supply was switched on or interrupted | Normal after a power cut. Repeated entries without anyone switching power point to a loose connector. |
| `software_restart` | Dashboard restart, a settings change that requires a restart, or a recovery path | Normal when an operator asked for it. |
| `panic` | Firmware fault: failed allocation, invalid pointer, assertion | A core dump is normally stored. Download it and decode the backtrace. |
| `task_watchdog`, `interrupt_watchdog`, `other_watchdog` | A task stopped yielding for more than eight seconds | A core dump is normally stored. The task name identifies the stuck task. |
| `brownout` | Supply voltage dropped, usually during Wi-Fi or LoRa transmit bursts | Measure the 5 V supply under load and shorten or thicken the USB cable. No core dump is written. |
| `external_pin` | The RST button or the USB serial adapter reset the board | Normal while flashing or when a serial monitor opens. |

The boot history keeps the last eight reasons, newest first, together with a total boot counter. It is stored in NVS under `boot_hist` with its own CRC. A damaged record restarts the history rather than blocking startup.

## Reading the crash summary

When a valid core dump exists, the dashboard shows a **Stored crash record** panel with the task name, the faulting program counter, the panic reason and the backtrace as one line of hexadecimal addresses. The same fields are available as `recovery.crash` in `/api/status` and as `crash` in `/api/crash`.

To decode the backtrace you need the `firmware.elf` of exactly the build that crashed. The panel shows the first 16 hex digits of that ELF's SHA-256 so you can match it against `firmware/.pio/build/heltec_v3/firmware.elf` or the release package. On a computer terminal in the repository, run:

```text
~/.platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-addr2line -pfiaC -e firmware/.pio/build/heltec_v3/firmware.elf <backtrace addresses from the panel>
```

The result lists the function and source line for each address. The first lines usually show the SDK abort path, and the first line from `firmware/src` or `firmware/lib` is where the firmware fault started.

## Downloading and erasing the core dump

The raw core dump contains task stacks and other RAM contents, which can include fragments of credentials that were in use at the moment of the crash. The station therefore only sends it to a client joined to its own access point, and only with the current dashboard session token.

1. Join the station access point from a phone or laptop and open the dashboard at the AP address.
2. In **Device → Stored crash record**, select **Download core dump**. The file is named `coredump-<elf prefix>.bin`.
3. Keep the file private. Share it only with the person who maintains the firmware.
4. Select **Erase crash record** and confirm. The panel then disappears until a new fault is recorded.

The download and erase routes answer `403 ap_required` when the request arrives through the station's client Wi-Fi interface. The summary itself contains no secrets and remains readable from either interface.

To decode the whole dump on a computer terminal, install the ESP-IDF core dump tool (`pip install esp-coredump`) and run:

```text
esp-coredump info_corefile --core-format raw --core coredump-<elf prefix>.bin firmware/.pio/build/heltec_v3/firmware.elf
```

The report shows every task, its stack and the registers at the time of the fault.

## Known limitations

A brownout or a hard power loss stops the CPU before the SDK can write a core dump, so only the reset reason remains. The core dump partition holds one record, and a later crash replaces it. Download the record soon after an unexpected restart, then erase it so the panel only reports new faults. The core dump is written by the SDK panic handler and not by application code, which means the firmware cannot add sensor values or the last HTTP request to it.
