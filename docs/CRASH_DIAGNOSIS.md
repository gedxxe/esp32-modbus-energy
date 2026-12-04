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
| `task_watchdog`, `interrupt_watchdog`, `other_watchdog` | A watched task missed its deadline or interrupts stopped running | Check the serial panic output and use the core dump to inspect task stacks. |
| `brownout` | Supply voltage dropped, usually during Wi-Fi or LoRa transmit bursts | Measure the 5 V supply under load and shorten or thicken the USB cable. No core dump is written. |
| `external_pin` | The RST button or the USB serial adapter reset the board | Normal while flashing or when a serial monitor opens. |

The boot history keeps the last eight reasons, newest first, together with a total boot counter. It is stored in NVS under `boot_hist` with its own CRC. A damaged record restarts the history rather than blocking startup.

## Heap evidence from the previous run

Once per second, the dashboard task saves a CRC-protected sample in retained RTC memory. It includes uptime in seconds, free heap, the minimum free heap since boot, the largest free block in bytes, the number of clients joined to the station AP, and the ID of the last API path dispatched. On a restart with valid retained data, the Device tab shows the last sample and the station prints one `[Boot] Previous run` line. The full sample appears as `previousRun` in `/api/crash` and as `recovery.previousRun` in `/api/status`. The numeric `lastApiId` is accompanied by a fixed `lastApiPath` without query parameters. A power-on reset discards the RTC sample, and a restart during startup or an interrupted sample write can leave this field absent.

The station also prints `[Heap] free=... min=... largest=... ap_clients=... uptime=...` every 60 seconds. Open **Arduino IDE Serial Monitor** at **115200 baud** and copy the resulting OUTPUT lines into the support chat along with any reset and watchdog lines. The last sample describes heap state before the restart. The largest block matters because an allocation can fail even when the total free space is larger than the requested block.

## Reading the crash summary

`crash.elfMatch` compares the stored ELF prefix with the running build and reports `match`, `different` or `unknown`. A different prefix identifies a dump from another build. A matching prefix identifies the build, and the dump may still come from an earlier boot. The latest reset reason is reported separately.

When a valid core dump exists, the dashboard shows a **Stored crash record** panel with the task name, the faulting program counter, the panic reason and the backtrace as one line of hexadecimal addresses. The same fields are available as `recovery.crash` in `/api/status` and as `crash` in `/api/crash`.

To decode the backtrace you need the `firmware.elf` of exactly the build that crashed. The panel shows the first 16 hex digits of that ELF's SHA-256 so you can match it against `firmware/.pio/build/heltec_v3/firmware.elf` or the release package. On a computer terminal in the repository, run:

```text
~/.platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-addr2line -pfiaC -e firmware/.pio/build/heltec_v3/firmware.elf <backtrace addresses from the panel>
```

The result lists the function and source line for each address. The first lines usually show the SDK abort path, and the first line from `firmware/src` or `firmware/lib` is where the firmware fault started.

After a task watchdog reset, the dump usually names an `IDLE` task as the running task. In the serial panic output, look for the task listed under **did not reset the watchdog** when identifying which task missed its deadline. Use its stack from the full dump to investigate where it was blocked.

## Downloading and erasing the core dump

The raw core dump contains task stacks and other RAM contents, which can include fragments of credentials that were in use at the moment of the crash. The station therefore only sends it to a client joined to its own access point, and only with the current dashboard session token.

1. Join the station access point from a phone or laptop and open the dashboard at the AP address.
2. In **Device → Stored crash record**, select **Download core dump**. The file is named `coredump-<elf prefix>.bin`.
3. Keep the file private. Share it only with the person who maintains the firmware.
4. Select **Erase crash record** and confirm. The stored dump and its summary disappear. A valid previous-run sample remains visible.

The download and erase routes answer `403 ap_required` when the request arrives through the station's client Wi-Fi interface. In dual mode, use the AP address even if your device has already joined the AP network. The summary remains readable from either interface. If the download reports low memory, wait a few seconds and try again. If it reports that the session expired after a reboot, reload the dashboard.

To decode the whole dump on a computer terminal, install the ESP-IDF core dump tool (`pip install esp-coredump`) and run:

```text
esp-coredump info_corefile --core-format raw --core coredump-<elf prefix>.bin firmware/.pio/build/heltec_v3/firmware.elf
```

The report shows every task, its stack and the registers at the time of the fault.

## Known limitations

A brownout or a hard power loss can stop the CPU before the SDK writes a core dump. The core dump partition holds one record, and a later crash replaces it. Download the record soon after an unexpected restart, then erase it so the panel only reports new faults. The SDK panic handler writes the dump. The application keeps the one-second heap sample separately, so the sample can predate the request that triggered a crash. If the server cannot reserve enough heap to parse the request, or the connection drops partway through the transfer, the dashboard reports an incomplete download.
