# Lessons from the field incident of 2026-12-22

A gas station showed Connected on the website but delivered no new hourly records. Four images were flashed on site in one evening. The following audit found 53 defects in the Client and the Gateway, 17 of them serious. These rules come from that work. The figures are in the [memory map](../../docs/MEMORY.md), the rules of the code in [REFERENCE](../../docs/REFERENCE.md#heap-admission).

## What went wrong

- The heap limit for an upload was a fixed number from an older build. The free heap was often below it, so readings waited and the serial console did not say why.
- The limit was lowered on site from four samples. A larger certificate chain or an open dashboard page can need more than those samples showed.
- Two counters were mixed up. `accepted` counts stored readings, not trend points (`trendSent`). This led to a wrong statement about which records were waiting.
- Several causes had the same effect. A refused record, a failed open of a file and a short heap could each stop a stream until the next restart.

## Memory

1. Do not write a heap limit as a bare number. Build it from named parts, each with its source: measured on a board, measured on a computer, taken from the source code, or estimated.
2. Check the free heap and the largest free block. The heap has four separate areas, and one allocation cannot span two of them.
3. The lowest free heap reported by the SDK adds the lowest values of all areas, even from different moments. It is a lower bound, not a measurement of the worst case.
4. Do not open the dashboard or `/api/status` while you measure the idle heap. The page needs heap itself.
5. Count a Wi-Fi login from the level before the first login. About 10 KB of its peak stay in use, so do not add them again.
6. A refusal for low memory is not a network failure. Count it separately, keep the record and always set a next attempt.
7. Opening a file allocates memory. `LittleFS.exists()` opens the file. A failed open therefore does not prove that a record is absent or damaged.
8. After a change of static data, stacks or queues, update the [memory map](../../docs/MEMORY.md#keeping-this-page-correct). CI compares it with the build.

## Delivery

1. No upload state may exist without a next attempt. A restart is not a recovery plan.
2. One record, one card or one node must never stop the others.
3. Give up a record only when the server has refused exactly this record while it accepts others. Name every condition under which a record is given up, and log it.
4. "Connected" means a heartbeat. It says nothing about records. Check the time of the newest stored record.

## Working method

1. Collect evidence before you change a limit: the serial lines of several minutes, the image version and the state of the dashboard.
2. Mark a cause as a hypothesis until a test or a measurement shows it. Correct a wrong statement as soon as you notice it.
3. Write the failing host test first. Run the host tests with a current GCC as well. The old local compiler accepts code that CI rejects.
4. Do not leave an image unattended when its new limits have run for only a few minutes. Use a bench unit first.
5. When several agents work in one worktree, commit by path and read the state of others from git.
