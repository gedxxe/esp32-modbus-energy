"""Figures of the system: data path, tasks, storage, network, website and LoRa.

Times, sizes and limits come from the firmware sources when the figure is drawn, so a
changed constant changes the figure. Colour means the owner: orange is core 1, blue is
core 0, beige is flash and white is a part outside these.
"""
import re

from figures import GROUPS, INK, PAPER, ROOT, RULE, SOFT, Figure, width

INCLUDE, METER = "firmware/include/", "firmware/lib/FortMeter/src/"
ADAPTIVE = "firmware/lib/AdaptiveLoRa/"


def source(path):
    return (ROOT / path).read_text(encoding="utf-8")


def const(path, name):
    """Value of a C++ constant, also when it is a product of numbers and other constants of its file."""
    found = re.search(rf"\b{name}\s*=\s*([^,;]+)[,;]", source(path))
    if not found:
        raise SystemExit(f"{path}: no constant {name}")
    value = re.sub(r"(?<=\d)U?L*\b", "", found[1])
    value = re.sub(r"[A-Za-z_]\w*", lambda m: str(const(path, m[0])), value)
    if not re.fullmatch(r"[\d\s.xX+*/()<>-]+", value):
        raise SystemExit(f"{path}: {name} is not a number: {value}")
    return eval(value.replace("/", "//"), {"__builtins__": {}})


def seconds(path, name):
    return const(path, name) // 1000


class Sheet(Figure):
    """Figure that also stops when a line runs through a box or a label lies on one."""

    def __init__(self, *args):
        super().__init__(*args)
        self.shapes = []

    def box(self, x, y, w, h, *args, **kw):
        first = len(self.texts)
        super().box(x, y, w, h, *args, **kw)
        self.shapes.append((x, y, x + w, y + h, first, len(self.texts), False))

    def diamond(self, cx, cy, w, h, *args, **kw):
        first = len(self.texts)
        super().diamond(cx, cy, w, h, *args, **kw)
        self.shapes.append((cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2, first, len(self.texts), True))

    def check(self):
        super().check()
        for x0, y0, x1, y1, first, last, slanted in self.shapes:
            def inside(x, y):
                if slanted:
                    return abs(2 * x - x0 - x1) / (x1 - x0) + abs(2 * y - y0 - y1) / (y1 - y0) < 0.97
                return x0 + 2 < x < x1 - 2 and y0 + 2 < y < y1 - 2
            for (ax, ay), (bx, by) in self.segments:
                if any(inside(ax + (bx - ax) * t / 200, ay + (by - ay) * t / 200) for t in range(201)):
                    raise ValueError(f"{self.name}: the line {ax:.0f},{ay:.0f} to {bx:.0f},{by:.0f} runs through the box at {x0:.0f},{y0:.0f}")
            for n, (a, b, c, d, s, _) in enumerate(self.texts):
                if not first <= n < last and any(inside(a + (c - a) * t / 40, v) for t in range(41) for v in (b, (b + d) / 2, d)):
                    raise ValueError(f"{self.name}: '{s}' lies on the box at {x0:.0f},{y0:.0f}")

    def note(self, x, y, lines, size=15, color=SOFT, anchor="start"):
        """Several lines of small text, the first baseline at y."""
        for n, line in enumerate([lines] if isinstance(lines, str) else lines):
            self.text(x, y + n * (size + 4), line, size, color, anchor=anchor)

    def legend(self, x, y, *groups):
        names = {"core0": "Core 0", "core1": "Core 1", "both": "Copy between the cores", "code": "Flash",
                 None: "Other hardware", "operator": "Person"}
        for group in groups:
            fill, edge = GROUPS[group][:2] if group in GROUPS else (PAPER, INK)
            self.rect(x, y - 12, 22, 14, fill, edge, 1.1)
            self.text(x + 30, y, names[group], 15)
            x += 30 + width(names[group], 15) + 34

    def lifelines(self, top, bottom, *heads):
        """Heads of a sequence: (x, width, lines, group, spans of y without a line). The time runs down."""
        for x, w, lines, group, *gaps in heads:
            self.box(x - w / 2, top, w, 56, lines, group, bold=True)
            y = top + 56
            for a, b in (*gaps, (bottom, bottom)):
                self.line([(x, y), (x, a)], RULE, 1.0, "3 4")
                y = b

    def message(self, x0, x1, y, label, dash="", detail="", at=None):
        """Arrow of a sequence with its name above and the detail below the line."""
        self.arrow([(x0, y), (x1, y)], label, at=(at or (x0 + x1) / 2, y - 8), dash=dash, size=17)
        if detail:
            self.text(at or (x0 + x1) / 2, y + 18, detail, 15, SOFT, anchor="middle")


def system_overview():
    f = Figure("system-overview", 1200, 316, "From the meter to the website",
               "Path of a reading from the meter to the website. The Client sends over Wi-Fi or over LoRa, not over both at the same time. "
               "The Client stores a record in flash before it sends it.")
    f.zone(218, 20, 292, 274, "Client, Heltec V3.4")
    f.zone(660, 164, 200, 130, "Gateway, Heltec V3.4")
    f.box(40, 88, 108, 64, ["Meter", "power or gas"], bold=True)
    f.box(234, 88, 118, 64, ["Core 1", "reads, stores"], "core1", bold=True)
    f.box(380, 88, 106, 64, ["Core 0", "network, page"], "core0", bold=True, size=16)
    f.box(234, 216, 118, 56, ["Flash", "records"], "code", bold=True)
    f.box(684, 208, 152, 64, ["Outbox", "stores, forwards"], "code", bold=True)
    f.box(1010, 88, 150, 64, ["Website", "checks, stores once"], bold=True, size=16)
    f.arrow([(148, 120), (234, 120)], "RS485", at=(183, 113), both=True)
    f.arrow([(352, 120), (380, 120)], both=True)
    f.arrow([(293, 152), (293, 216)], both=True)
    f.arrow([(486, 108), (1010, 108)], "Wi-Fi, HTTPS")
    f.arrow([(433, 152), (433, 240), (684, 240)], "LoRa, encrypted", at=(585, 233), dash="7 4")
    f.arrow([(836, 240), (1085, 240), (1085, 152)], "Wi-Fi, HTTPS", at=(970, 233))
    f.save()


def architecture():
    pins = source(METER + "HeltecBoardPins.h")
    pin = lambda name: re.search(rf"\b{name} = (\d+)", pins)[1]
    commands = const("firmware/src/main.cpp", "COMMAND_QUEUE_DEPTH")
    f = Sheet("architecture", 1200, 500, "Tasks, queues and hardware",
              "Tasks and hardware of the station. Core 1 alone uses the meter bus and the clock chip. Core 0 alone uses the network, the display and the radio. "
              "The cores exchange copies, so a slow network does not stop a reading.")
    f.zone(236, 16, 250, 336, "Core 1, one task")
    f.zone(724, 16, 256, 336, "Core 0, three tasks")
    left = ((56, ["Clock chip DS3231", f"I²C, GPIO {pin('PIN_SDA')}, {pin('PIN_SCL')}"], ["Clock", "chooses the time"]),
            (152, ["RS485 port, meter", f"GPIO {pin('PIN_TX')}, {pin('PIN_RX')}, {pin('PIN_RS485_DE')}"], ["Meter", "function 03 only"]),
            (248, None, ["Records, settings", "archives and NVS"]))
    for y, part, work in left:
        if part:
            f.box(40, y, 150, 72, part, bold=True, size=16)
            f.arrow([(190, y + 36), (256, y + 36)], both=True)
        f.box(256, y, 210, 72, work, "core1", bold=True)
    for y, part, work in ((56, None, ["Main loop", "web server, Wi-Fi, display"]),
                          (152, ["Wi-Fi radio", "2.4 GHz"], ["Upload task", "HTTPS to the website"]),
                          (248, ["Radio SX1262", f"SPI, GPIO {pin('LORA_NSS')} to {pin('LORA_DIO1')}"], ["LoRa task", "v1 or Adaptive-LoRa"])):
        if part:
            f.box(1020, y, 140, 72, part, bold=True, size=16)
            f.arrow([(956, y + 36), (1020, y + 36)], both=True)
        f.box(746, y, 210, 72, work, "core0", bold=True)
    f.box(1020, 48, 140, 88, ["OLED", f"I²C, GPIO {pin('PIN_OLED_SDA')}, {pin('PIN_OLED_SCL')}", "Buzzer, LED, USER", f"GPIO {pin('PIN_BUZZER')}, {pin('PIN_LED')}, {pin('PIN_USER')}"], bold=True, size=16)
    f.arrow([(956, 92), (1020, 92)], both=True)
    for n, (name, detail, ways) in enumerate((("Commands", f"queue of {commands}", "l"), ("Network time", "latest value", "l"),
                                              ("Station state", "latest copy", "r"), ("UART history", "locked copy", "r"), ("LoRa records", "offer and result", "lr"))):
        y = 44 + n * 62
        f.box(530, y, 150, 48, [name, detail], "both", bold=True, size=16)
        if ways == "l":
            f.arrow([(724, y + 24), (680, y + 24)])
            f.arrow([(530, y + 24), (486, y + 24)])
        else:
            f.arrow([(486, y + 24), (530, y + 24)], both=ways == "lr")
            f.arrow([(680, y + 24), (724, y + 24)], both=ways == "lr")
    f.box(40, 400, 300, 60, ["NVS", "settings, checkpoints of the day"], "code", bold=True)
    f.box(400, 400, 580, 60, ["LittleFS, one lock for every access", "archives, gas trend, upload positions, certificates"], "code", bold=True)
    f.arrow([(300, 352), (300, 400)], both=True)
    f.arrow([(440, 352), (440, 400)], both=True)
    f.arrow([(851, 352), (851, 400)], both=True)
    f.legend(40, 486, "core1", "core0", "both", "code", None)
    f.save()


def boot_flow():
    watchdog = int(re.search(r"wdt\.timeout_ms=(\d+)", source("firmware/src/main.cpp"))[1]) // 1000
    contact = 3
    f = Sheet("boot-flow", 1200, 492, "Start of the station",
              "Start of the station. The dashed boxes show what happens when a part is absent or damaged. The access point and the dashboard do not wait for the meter, the clock, the website or a computer on the USB port.")
    w, step = 164, 191
    f.text(40, 30, "Core 0, setup()", 17, bold=True)
    first = ((["Safe outputs", "buzzer silent, RS485", "on receive"], None),
             (["Display", "start picture"], ["No OLED:", "start goes on"]),
             (["Queues, locks", "memory for both cores"], ["No memory:", "restart"]),
             (["LittleFS", "mounted, not formatted"], ["Blank flash: format.", "Damage: keep, report"]),
             (["Access point", "and web server"], ["Not started:", "try again"]),
             (["Tasks", f"watchdog {watchdog} s, LoRa,", "upload, meter"], None))
    second = ((["Settings", "from NVS"], ["No meter settings:", "ask for them, no reading"]),
              (["Checkpoints", "newest valid copy"], ["Damaged copy:", "use the next copy"]),
              (["Clock", "DS3231, then network"], ["No clock:", "live values, no records"]),
              (["Meter", "first valid answer"], ["No answer:", f"ask again after {contact} s"]))
    for row, (y, items, group) in enumerate(((44, first, "core0"), (298, second, "core1"))):
        for n, (work, absent) in enumerate(items):
            x = 40 + n * step
            f.box(x, y, w, 72, work, group, bold=True)
            if absent:
                f.box(x, y + 96, w, 52, absent, size=15, dash="5 4")
                f.line([(x + w / 2, y + 72), (x + w / 2, y + 96)], INK, 1.1, "5 4")
            if n:
                f.arrow([(x - step + w, y + 36), (x, y + 36)])
    f.text(40, 284, "Core 1", 17, bold=True)
    f.arrow([(1077, 116), (1077, 236), (122, 236), (122, 298)], "starts core 1", at=(560, 229))
    f.box(995, 298, w, 72, ["Main loop", "dashboard, display,", "saved Wi-Fi mode"], "core0", bold=True)
    f.arrow([(613 + w, 334), (995, 334)], "copy of each reading")
    f.line([(1077, 236), (1077, 298)], INK, 1.2, arrow=True)
    f.legend(40, 478, "core0", "core1")
    f.save()


def checkpoint_schedule():
    log = INCLUDE + "checkpoint_log.h"
    minutes = [int(m) for m in re.search(r"CAPTURE_MINUTES\[[^\]]*\]=\{([\d,]+)\}", source(log))[1].split(",")]
    window, size, days = const(log, "CAPTURE_WINDOW"), 24 + 10 * 42 + 2, const(INCLUDE + "archive_retention.h", "ARCHIVE_HISTORY_DAYS")
    fill, edge = GROUPS["core1"][:2]
    f = Sheet("checkpoint-schedule", 1200, 446, "Ten checkpoints of a day",
              f"Ten checkpoints of a day and the time window of each one. The station stores the first valid reading that starts at or after the planned time and ends within {window} s. "
              "Nothing is estimated later: a checkpoint without such a reading stays empty and has the state missed.")
    axis = 96
    place = lambda m: (90 + (m - 330) * 2.6) if m < 720 else (690 + (m - 990) * 2.6)
    for a, b in ((330, 510), (990, 1170)):
        f.line([(place(a), axis), (place(b), axis)], INK, 1.2)
    f.line([(place(510), axis), (place(990), axis)], RULE, 1.2, "3 5")
    f.text(place(405) + 39, 30, "Morning", 17, bold=True, anchor="middle")
    f.text(place(1065) + 39, 30, "Evening", 17, bold=True, anchor="middle")
    f.text(1160, axis - 12, "WIB", 15, SOFT, anchor="end")
    for m in minutes:
        f.rect(place(m) - 5, axis - 24, 10, 24, fill, edge, 1.1)
        f.text(place(m), axis + 24, f"{m // 60:02d}:{m % 60:02d}", 17, anchor="middle")
    # One window, larger.
    f.line([(place(420), axis + 34), (place(420), 152)], RULE, 1.0, "3 4")
    f.line([(60, 152), (760, 152)], RULE, 1.0, "3 4")
    f.line([(60, 152), (60, 176)], RULE, 1.0, "3 4")
    f.line([(760, 152), (760, 176)], RULE, 1.0, "3 4")
    f.text(60, 200, "One checkpoint, planned for 07:00:00", 17, bold=True)
    at = lambda s: 160 + (s + 1) * 80
    base = 336
    f.rect(at(0), base - 92, at(window) - at(0), 92, fill, edge, 1.1)
    f.text((at(0) + at(window)) / 2, base - 70, "window", 15, SOFT, anchor="middle")
    f.line([(60, base), (760, base)], INK, 1.2, arrow=True)
    for s in range(-2, 7):
        f.line([(at(s), base), (at(s), base + 6)], INK, 1.0)
        f.text(at(s), base + 24, "0" if not s else f"{s:+d}".replace("-", "−"), 15, anchor="middle")
    f.text(760, base + 24, "s", 15, anchor="end")
    f.rect(at(0.7), base - 44, at(1.6) - at(0.7), 28, PAPER, edge, 1.4)
    f.text(at(1.75), base - 25, "stored reading: request to answer", 15)
    f.arrow([(at(-2), base + 62), (at(-2), base + 34)])
    f.note(60, base + 80, "Other requests wait, the energy goes first")
    f.arrow([(at(window), base + 62), (at(window), base + 34)])
    f.note(at(window), base + 80, "No reading: missed", anchor="middle")
    f.rect(820, 196, 340, 210, PAPER, INK, 1.2)
    f.text(838, 222, "Stored for each checkpoint", 17, bold=True)
    f.note(838, 250, ["Time of the request and of the answer", "Counter as the meter sent it, and kWh", "PT, CT and profile", "Meter, slave ID and serial settings", "State: waiting, recorded or missed"], color=INK)
    f.line([(838, 340), (1142, 340)], RULE, 0.8)
    f.note(838, 364, [f"One record of {size} bytes for each day,", f"kept for {days} days with the current day"], color=INK)
    f.save()


def clock_source():
    clock = INCLUDE + "clock_source.h"
    hours = lambda name: const(clock, name) // 3600000
    f = Sheet("clock-source", 1200, 452, "Choice of the clock",
              f"Choice of the clock for records. Core 1 repeats it in every cycle. The DS3231 always goes first. Network time replaces it for less than {hours('NTP_MAX_AGE_MS')} h after the last answer. "
              "Without a clock the station shows live values and records nothing.")
    rows = (76, 212)
    f.diamond(500, rows[0], 230, 108, ["DS3231", "usable?"], 17)
    f.diamond(500, rows[1], 230, 108, ["Network time", "usable?"], 17)
    f.note(40, rows[0] - 28, ["The chip answers and has not stopped.", "Its date is valid and is not before", "the last recorded day."])
    f.note(40, rows[1] - 28, [f"The last SNTP answer is younger than {hours('NTP_MAX_AGE_MS')} h.", "The time since then comes from the ESP32.", "It is not before the last recorded day."])
    f.line([(330, rows[0]), (385, rows[0])], RULE, 1.0, "3 4")
    f.line([(330, rows[1]), (385, rows[1])], RULE, 1.0, "3 4")
    f.box(700, rows[0] - 32, 190, 64, ["Use the DS3231", "UTC, shown as WIB"], "core1", bold=True)
    f.box(700, rows[1] - 32, 190, 64, ["Use network time", "until the DS3231 is back"], "core1", bold=True)
    f.box(385, 328, 230, 64, ["No clock", "live values, no records"], "core1", bold=True)
    for y in rows:
        f.arrow([(615, y), (700, y)], "yes")
    f.arrow([(500, 130), (500, 158)], "no", at=(518, 149), anchor="start")
    f.arrow([(500, 266), (500, 328)], "no", at=(518, 302), anchor="start")
    f.box(960, 44, 200, 64, ["Write the DS3231", "once for each start"], "core1", bold=True)
    f.arrow([(890, rows[1]), (1060, rows[1]), (1060, 108)], dash="7 4")
    f.note(700, 282, ["The station repairs the DS3231 only when all is true:", "it answers, but its date is not valid,",
                      f"the network answer is younger than {hours('NTP_REPAIR_MAX_AGE_MS')} h and came in this run,", "the new date is not before the last recorded day."])
    f.note(700, 378, "In every other case a person sets the clock.")
    f.legend(40, 438, "core1")
    f.save()


def gas_records():
    iot, hourly = INCLUDE + "iot_gas_contract.h", INCLUDE + "flow_hourly.h"
    trend_days, hour_days = const(INCLUDE + "gas_trend_store.h", "TREND_RING_DAYS"), const(hourly, "RETENTION_DAYS")
    poll = seconds(INCLUDE + "flow_settings.h", "DEFAULT_POLL_MS")
    f = Sheet("gas-records", 1200, 456, "Gas samples and records",
              "Use of one gas sample. Only the hourly record is the basis of the consumption. "
              "The live value is never stored. The five-minute trend needs a website registration for gas and goes over HTTPS only.")
    columns = ((214, 236, "Sample that is taken"), (486, 196, "Kept in"), (718, 206, "Sent"), (960, 200, "Confirmed by"))
    for x, w, title in columns:
        f.text(x + w / 2, 30, title, 17, bold=True, anchor="middle")
    f.box(40, 188, 126, 88, ["Gas meter", "one block of", f"{const(INCLUDE + 'flow_meter.h', 'WORD_COUNT')} registers,", f"every {poll} s (default)"], bold=True, size=16)
    lanes = ((50, "core0", ["Live value", "the newest sample,", f"younger than {const(INCLUDE + 'flow_settings.h', 'FRESH_MS') / 1000:g} s"], None, ["RAM", "until the next sample"],
              ["While somebody looks", f"to the website every {const(iot, 'GAS_LIVE_DEFAULT')} s,", "to the local dashboard"], None, ["Nothing", "a lost value is not", "sent again"]),
             (186, "core0", ["Five-minute trend", "first sample in the first", f"{const(iot, 'GAS_TREND_CAPTURE_WINDOW_SECONDS')} s of {const(iot, 'GAS_TREND_SECONDS') // 60} minutes"], "code", ["Day file /gt", f"{trend_days} days"],
              ["HTTPS", "newest first, then", "the oldest open one"], "code", ["Answer of the website", "then a mark in the file"]),
             (322, "core1", ["Hourly record", "starts at or after the hour,", f"ends within {const(hourly, 'CAPTURE_WINDOW_SECONDS')} s"], "code", ["Day file /gh", f"{hour_days} days, CRC"],
              ["HTTPS or LoRa", "oldest first"], "code", ["Answer or LoRa ACK", "then the saved position", "moves on"]))
    for y, owner, sample, store, kept, sent, end, confirmed in lanes:
        for (x, w, _), lines, group in zip(columns, (sample, kept, sent, confirmed), (owner, store, "core0", end)):
            f.box(x, y, w, 92, lines, group, bold=True, size=16)
        for (x, w, _), (x2, _, _) in zip(columns, columns[1:]):
            f.arrow([(x + w, y + 46), (x2, y + 46)])
    f.arrow([(166, 232), (214, 232)])
    f.arrow([(190, 232), (190, 96), (214, 96)])
    f.arrow([(190, 232), (190, 368), (214, 368)])
    f.legend(40, 442, "core1", "core0", "code")
    f.save()


def network_states():
    attempt = source(INCLUDE + "network_attempt.h")
    limit = lambda stage: int(re.search(rf"stage=={stage}&&uint32_t\(now-changed\)>=(\d+)", attempt)[1]) // 1000
    enterprise, personal = (int(v) // 1000 for v in re.search(r"budget=enterprise\?(\d+):(\d+)", attempt).groups())
    settings = INCLUDE + "network_settings.h"
    retry, grace = seconds(settings, "NETWORK_RETRY_MS"), seconds(settings, "NETWORK_AP_GRACE_MS")
    f = Sheet("network-states", 1200, 510, "States of the Wi-Fi connection",
              "Connection to the site network (top) and the station's own access point in the three modes (bottom). "
              "In mode Client the access point is there until the connection works, and it returns when the connection is lost.")
    states = ((190, ["Prepare", "end the old link", f"at most {limit('PREPARING')} s"]), (440, ["Join", "network name and login"]),
              (690, ["Address", "DHCP", f"at most {limit('ADDRESSING')} s"]), (940, ["Online", "address confirmed"]))
    for x, lines in states:
        f.box(x, 56, 180, 78, lines, "core0", bold=True)
    for (x, _), (x2, _) in zip(states, states[1:]):
        f.arrow([(x + 180, 95), (x2, 95)])
    f.line([(440, 40), (870, 40)], RULE, 1.0)
    f.line([(440, 34), (440, 46)], RULE, 1.0)
    f.line([(870, 34), (870, 46)], RULE, 1.0)
    f.text(655, 28, f"together at most {personal} s, enterprise login {enterprise} s", 15, SOFT, anchor="middle")
    f.box(440, 204, 430, 60, ["Failed", "the reason stays visible on the dashboard"], "core0", bold=True)
    f.arrow([(530, 134), (530, 204)])
    f.arrow([(780, 134), (780, 204)])
    f.arrow([(1030, 134), (1030, 234), (870, 234)], "link lost", at=(950, 227))
    f.arrow([(440, 234), (280, 234), (280, 134)])
    f.note(40, 224, [f"Next attempt after {retry} s, then", "after twice the time each time,", "at most 5 minutes. An enterprise", f"login starts with {enterprise} s."])
    f.note(890, 262, ["A refused enterprise login", "waits for a person."])
    f.line([(40, 318), (1160, 318)], RULE, 0.8)
    f.text(40, 346, "Own access point", 17, bold=True)
    fill, edge = GROUPS["core0"][:2]
    for n, (mode, note) in enumerate((("AP only", "always on, no site network"), ("Client", ""), ("AP and client", "always on"))):
        y = 362 + n * 42
        f.text(40, y + 21, mode, 17)
        end = 1120 if n != 1 else 1000
        f.rect(190, y, end - 190, 30, fill, edge, 1.1)
        f.text((190 + end) / 2, y + 20, note or "on", 15, anchor="middle")
        if n == 1:
            f.text(1010, y + 20, f"off {grace} s after Online", 15, SOFT)
    f.legend(1079, 346, "core0")
    f.save()


def enterprise_wifi():
    f = Sheet("enterprise-wifi", 1200, 680, "Enterprise login",
              "Login to a network with 802.1X and PEAP. The station checks the certificate of the login server before it sends the password. "
              "A server with a wrong certificate therefore never receives it. The boxes on the left show what stops the login.")
    station, point, server = 520, 800, 1080
    f.lifelines(16, 664, (station, 190, ["Station", "core 0"], "core0", (92, 154), (296, 400), (514, 576)), (point, 190, ["Access point", "passes the login on"], None), (server, 160, ["Login server", "RADIUS"], None))
    def stop(y, h, lines):
        f.box(40, y, 300, h, lines, size=16, bold=True)
        f.arrow([(station - 95, y + h / 2), (340, y + h / 2)], dash="7 4")
    main = "firmware/src/main.cpp"
    free, block = const(main, "PEAP_MIN_FREE_HEAP") // 1024, const(main, "PEAP_MIN_LARGEST_BLOCK") // 1024
    f.box(station - 95, 92, 190, 62, ["Memory and CA file", "no clock: build date is used"], "core0", bold=True, size=15)
    stop(92, 62, ["Not enough memory or no CA file", f"needs {free} KB free, {block} KB in one piece"])
    f.message(station, point, 190, "Join, start 802.1X")
    f.message(station, server, 232, "Outer name, start of TLS", at=660)
    f.message(server, station, 274, "Certificate of the server", at=660)
    f.box(station - 95, 296, 190, 104, ["Check the certificate", "dates and use", "server name if set", "CA list, own CA or", "saved fingerprint"], "core0", bold=True, size=16)
    stop(296, 104, ["Certificate not accepted", "the password is not sent", "changed fingerprint: a person", "must approve the new one"])
    f.message(station, server, 436, "User name and password", detail="inside the TLS tunnel, MSCHAPv2", at=660)
    f.message(server, station, 492, "Accepted or refused", at=660)
    f.box(station - 95, 514, 190, 62, ["Save the fingerprint", "only at the first login"], "core0", bold=True, size=16)
    f.box(40, 461, 300, 62, ["Login refused", "no new attempt until a person acts"], size=16, bold=True)
    f.arrow([(station, 492), (340, 492)], dash="7 4")
    f.message(station, point, 612, "Address by DHCP", detail="then the station is online")
    f.save()


def iot_uplink():
    policy, refused = INCLUDE + "uplink_policy.h", INCLUDE + "refused_records.h"
    limit, offer = const(refused, "REFUSED_LIMIT"), const(refused, "REFUSED_OFFER_MS") // 3600000
    hold, local = const(policy, "REFUSED_RETRY_MS") // 60000, seconds(policy, "LOCAL_DEFER_MS")
    f = Sheet("iot-uplink", 1200, 494, "Path of a record to the website",
              "Path of a checkpoint or an hourly gas record to the website. The saved position moves only after an answer of the website about this record. "
              "The record itself stays in the archive in every case.")
    top = ((40, 200, "code", ["Archive", "oldest record after", "the saved position"]), (280, 190, "core0", ["Free memory?", "one large user at a time"]),
           (510, 190, "core0", ["HTTPS request", "certificate checked,", "one record"]), (960, 200, None, ["Website", "stores each event once"]))
    for x, w, group, lines in top:
        f.box(x, 36, w, 80, lines, group, bold=True)
    f.arrow([(240, 76), (280, 76)])
    f.arrow([(470, 76), (510, 76)], "yes", at=(490, 69))
    f.arrow([(700, 76), (960, 76)], "event ID, card and key")
    f.line([(1060, 116), (1060, 168)], INK, 1.2)
    f.line([(154, 168), (1060, 168)], INK, 1.2)
    f.text(752, 160, "answer", 15, anchor="middle")
    w, gap = 262, 24
    columns = ((["Accepted", "200 or 201 with the", "same event ID"], "code", ["Save the position", "two files in turn, read back"], ["Next record"]),
               (["Record refused", "400, 409, 413, 415 with", "the text of the website"], "code", ["List, then position", f"{limit} places for each kind of record"], ["Next record.", f"Listed ones again after {offer} h.", f"List full: wait {hold} minutes"]),
               (["Card refused", "401 or 403 with the", "text of the website"], "core0", ["Position stays", "readings pause"], ["Same record again after", "the website accepts", "the next heartbeat"]),
               (["No valid answer", "network, 429, 5xx,", "other text or no event ID"], "core0", ["Position stays", "nothing is lost"], ["Same record again after 5 s,", "then after twice the time,", "at most 5 minutes"]))
    for n, (answer, group, action, after) in enumerate(columns):
        x = 40 + n * (w + gap)
        middle = x + w / 2
        f.box(x, 206, w, 76, answer, bold=True)
        f.arrow([(middle, 168), (middle, 206)])
        f.arrow([(middle, 282), (middle, 312)])
        f.box(x, 312, w, 56, action, group, bold=True)
        f.arrow([(middle, 368), (middle, 398)])
        f.note(middle, 416, after, color=INK, anchor="middle")
    f.legend(40, 484, "core0", "code")
    f.note(280, 134, f"no: ask again after {local} s, nothing was sent")
    f.save()


def adaptive_lora_sequence():
    link, radio = ADAPTIVE + "src/common/protocol/multiclient_protocol.h", ADAPTIVE + "include/radio_config.h"
    period, attempts = const(link, "kAdaptivePeriodUs") // 1000000, const(link, "kAttempts")
    clients, control = const(link, "kMaxClients"), const(radio, "controlSf")
    again = seconds(INCLUDE + "adaptive_lora_sender.h", "RETRY_MS")
    f = Sheet("adaptive-lora-sequence", 1200, 650, "One Adaptive-LoRa turn",
              "One turn of the Adaptive-LoRa protocol. Time runs down, dashed arrows are radio frames. "
              "The position in the record list moves only after the signed ACK of the Gateway names this Client and the new position is in flash.")
    client, gateway = 420, 860
    f.lifelines(16, 624, (client, 200, ["Client", "one station"], None), (gateway, 200, ["Gateway", "one for all stations"], None))
    f.box(40, 100, 250, 58, ["Core 1 offers a record", "oldest one after the position"], "core1", bold=True)
    f.arrow([(290, 129), (client, 129)])
    radio_line = lambda a, b, y, label, detail="": f.message(a, b, y, label, "7 4", detail)
    radio_line(gateway, client, 178, "Beacon", f"signed, every {period} s, names up to {clients} Clients")
    radio_line(client, gateway, 244, "Request", "size of the record")
    radio_line(gateway, client, 310, "Grant", "signed, slot and data rate of each Client")
    radio_line(client, gateway, 376, "DATA", "encrypted record")
    radio_line(gateway, client, 442, "ACK", "signed, one bit for each Client")
    f.box(980, 347, 180, 58, ["Take the record", "or refuse it"], bold=True)
    f.arrow([(gateway, 376), (980, 376)])
    f.line([(client + 14, 494), (gateway - 14, 494)], RULE, 1.0, "2 3")
    f.text((client + gateway) / 2, 514, f"Not received: DATA and ACK again, at most {attempts} times in one turn", 15, anchor="middle")
    f.box(40, 413, 250, 58, ["Accepted", "save the position, read it back"], "code", bold=True)
    f.arrow([(client, 442), (290, 442)])
    f.box(40, 546, 250, 58, ["Missing or no ACK", "the position stays"], "core1", bold=True)
    f.arrow([(client, 575), (290, 575)])
    f.note(client + 20, 570, ["The same bytes go out again in a later", f"turn, {again} s or more after the result.", "The website keeps one copy of each event."])
    f.note(980, 172, ["Beacon, Request, Grant", f"and ACK use SF{control}. DATA", f"uses SF{const(radio, 'dataSf')} to SF{const(radio, 'maxDataSf')}, as", "the Grant says."])
    f.legend(40, 632, "core1", "code")
    f.save()


def storage_pipeline():
    days = const(INCLUDE + "archive_retention.h", "ARCHIVE_HISTORY_DAYS")
    hours, gas_days = const(INCLUDE + "pending_hours.h", "CAPACITY"), const(INCLUDE + "flow_hourly.h", "RETENTION_DAYS")
    f = Sheet("storage-pipeline", 1200, 440, "Path of a reading into flash",
              "Path of an accepted reading into flash. Each step is read back before the next one starts, so a complete older copy exists at every moment. "
              "A checkpoint is stored twice, in NVS and in LittleFS. An hourly gas record is stored in LittleFS only.")
    f.box(40, 40, 170, 64, ["Checkpoint", "power meter"], "core1", bold=True)
    f.box(40, 226, 170, 64, ["Gas hour", f"up to {hours} wait in RAM"], "core1", bold=True)
    f.box(260, 40, 170, 64, ["Day record", "446 bytes, CRC"], "core1", bold=True)
    f.box(260, 226, 170, 64, ["Day record", "24 hours, CRC"], "core1", bold=True)
    f.box(480, 40, 200, 64, ["NVS, key captures", "write, read back, compare"], "code", bold=True)
    f.arrow([(210, 72), (260, 72)])
    f.arrow([(210, 258), (260, 258)])
    f.arrow([(430, 72), (480, 72)])
    f.zone(460, 134, 700, 212, "LittleFS, under one lock")
    steps = ((480, 200, ["Temporary file", "write, read back, compare"]), (710, 200, ["Keep the old file", "rename it to .bak"]), (940, 200, ["Put the new file in place", "read it, then delete .bak"]))
    for x, w, lines in steps:
        f.box(x, 170, w, 64, lines, "code", bold=True)
    f.arrow([(680, 202), (710, 202)])
    f.arrow([(910, 202), (940, 202)])
    f.arrow([(345, 104), (345, 190), (480, 190)])
    f.line([(430, 258), (445, 258), (445, 214), (480, 214)], INK, 1.2, arrow=True)
    f.box(940, 266, 200, 60, ["Archive", f"power {days} days, gas {gas_days}"], "code", bold=True)
    f.arrow([(1040, 234), (1040, 266)])
    f.box(710, 266, 200, 60, ["A damaged file", "is renamed to .bad"], "code", bold=True)
    f.line([(810, 234), (810, 266)], INK, 1.2, "7 4", arrow=True)
    f.note(710, 60, ["If LittleFS fails at the end of a day, this day stays in", "NVS until the file is written. A second finished day", "must wait until then."])
    f.legend(40, 422, "core1", "code")
    f.note(460, 376, "A failed step changes nothing. The station tries again after some seconds.")
    f.save()


def power_recovery():
    f = Sheet("power-recovery", 1200, 500, "Start after a power cut",
              "Start after a power cut. The station judges each copy of a record by size, CRC and content. "
              "It uses the newest complete copy, keeps a damaged one for inspection and never fills a missing value.")
    f.box(40, 40, 230, 84, ["Read every copy", "NVS: today, waiting day", "LittleFS: file, .bak, temporary"], "core1", bold=True, size=16)
    f.diamond(430, 82, 220, 116, ["What is", "in the copy?"], 17)
    f.arrow([(270, 82), (320, 82)])
    lanes = ((62, "Complete", "size, CRC and values fit", ["Newest valid copy wins", "a complete temporary file is", "moved to its place"]),
             (184, "Partial or damaged", "read twice, wrong both times", ["Use the next valid copy", "the damaged file is renamed", "to .bad, not deleted"]),
             (306, "Not readable now", "lock, memory or flash error", ["Change nothing", "read the same file again later,", "no point is called missed"]))
    f.line([(540, 82), (572, 82)], INK, 1.2)
    f.line([(572, 82), (572, 326)], INK, 1.2)
    for y, name, reason, action in lanes:
        f.arrow([(572, y + 20), (600, y + 20)])
        f.box(600, y - 14, 220, 68, [name, reason], bold=True, size=16)
        f.arrow([(820, y + 20), (880, y + 20)])
        f.box(880, y - 26, 280, 92, action, "code" if y == 184 else "core1", bold=True)
    f.text(40, 176, "Other faults at the start", 17, bold=True)
    f.box(40, 190, 230, 76, ["LittleFS does not start", "blank flash: format. Other", "content: keep, a person decides"], "core0", bold=True, size=16)
    f.box(40, 300, 230, 76, ["Meter settings damaged", "both copies: no reading until", "a person saves them again"], "core1", bold=True, size=16)
    f.line([(40, 408), (1160, 408)], RULE, 0.8)
    f.text(40, 436, "After the start", 17, bold=True)
    f.note(180, 436, ["Recorded checkpoints stay as they are. A checkpoint whose window passed without power is missed.", "The station does not divide the consumption during the gap into intervals. The meter still counts it."], color=INK)
    f.legend(40, 486, "core1", "core0", "code")
    f.save()


def meter_discovery():
    lab = METER + "MeterDiscovery.h"
    probes, results = const(lab, "DISCOVERY_PROBES"), const(lab, "DISCOVERY_RESULTS")
    saved = const(INCLUDE + "meter_registry.h", "SAVED_METER_LIMIT")
    f = Sheet("meter-discovery", 1200, 452, "Search for an unknown meter",
              "Search for an unknown meter. Two valid answers prove only that a device answers at this address. "
              "Compare the value with the display of the meter before you use it for the measurement. The normal recording pauses during the search.")
    f.box(40, 48, 200, 84, ["Scan plan", "slave IDs 1 to 247, serial", f"formats, up to {probes} requests"], None, bold=True, size=16)
    f.box(300, 48, 200, 84, ["Request", "function 03, one to", "three registers"], "core1", bold=True, size=16)
    f.diamond(650, 90, 200, 112, ["Valid", "answer?"], 17)
    f.box(810, 48, 150, 84, ["Same request", "again"], "core1", bold=True, size=16)
    f.diamond(1070, 90, 180, 112, ["Valid", "again?"], 17)
    f.arrow([(240, 90), (300, 90)])
    f.arrow([(500, 90), (550, 90)])
    f.arrow([(750, 90), (810, 90)], "yes")
    f.arrow([(960, 90), (980, 90)])
    f.line([(1070, 34), (1070, 18), (400, 18)], INK, 1.2)
    f.line([(650, 34), (650, 18)], INK, 1.2)
    f.arrow([(650, 18), (400, 18), (400, 48)])
    f.text(735, 34, "no: next request", 15)
    f.box(960, 214, 200, 84, ["Finding in RAM", "frames, times and errors,", f"up to {results} devices"], "core1", bold=True, size=16)
    f.arrow([(1070, 146), (1070, 214)], "yes", at=(1080, 184), anchor="start")
    f.box(660, 214, 240, 84, ["A person compares", "address, unit and value with", "manual and meter display"], None, bold=True, size=16)
    f.box(400, 214, 200, 84, ["Saved meter", "name and ID in NVS,", f"up to {saved} meters"], "code", bold=True, size=16)
    f.box(40, 214, 300, 84, ["Use for the measurement", "only with a verified profile", "whose requests gave valid data"], "core1", bold=True, size=16)
    f.arrow([(960, 256), (900, 256)])
    f.arrow([(660, 256), (600, 256)])
    f.arrow([(400, 256), (340, 256)])
    f.line([(40, 336), (1160, 336)], RULE, 0.8)
    f.text(40, 364, "Valid answer", 17, bold=True)
    f.note(180, 364, ["The CRC, the slave ID, the function and the length are right. An error reply of the device counts too,", "because it also proves a device. The two values may differ, because a meter goes on counting."], color=INK)
    f.legend(40, 430, "core1", "code", "operator")
    f.save()


def troubleshooting():
    f = Sheet("troubleshooting", 1200, 512, "From the symptom to the cause",
              "From the symptom to the cause. Start with the symptom, compare the observation in bold and read the chapter at the end of the column. "
              "Silence on the meter bus does not prove that the RS485 module is damaged.")
    w, gap = 208, 20
    columns = (("No page", ["Wrong network", "join the network of", "the station"], ["Station AP is off", "mode Client: use the address", "on the OLED"], ["Fifth phone cannot join", "four phones are the limit"], "Chapter 7, Network"),
               ("No meter data", ["No answer", "slave ID, baud rate, parity,", "wires A and B"], ["CRC errors", "parity, stop bits, noise on", "the cable"], ["Wrong value", "profile, PT and CT"], "Chapter 11, Diagnostics"),
               ("No clock", ["DS3231 does not answer", "3.3 V, GND, GPIO 6 and 7"], ["Date not valid", "cell empty: set the time", "or connect the network"], ["Date before the records", "set the right date, records", "stay"], "Chapter 5, Daily operation"),
               ("No upload", ["Station not online", "first the network, chapter 7"], ["Certificate or TLS error", "clock of the station, CA,", "address of the website"], ["Card or record refused", "registration, meter mode", "and profile"], "Chapter 8, Website"),
               ("Restart", ["Brownout", "supply voltage and cable"], ["Panic or watchdog", "download the core dump"], ["Software restart", "wanted by a person, or", "after a change of the path"], "Chapter 11, Diagnostics"))
    f.box(40, 16, 1120, 40, "What do you see on the OLED, the dashboard or the website?", size=17)
    for n, (symptom, *causes, chapter) in enumerate(columns):
        x = 40 + n * (w + gap)
        f.arrow([(x + w / 2, 56), (x + w / 2, 84)])
        f.box(x, 84, w, 44, symptom, "sdk", bold=True)
        trunk = x + 10
        f.line([(trunk, 128), (trunk, 378)], INK, 1.1)
        for k, cause in enumerate(causes):
            y = 150 + k * 96
            f.line([(trunk, y + 36), (x + 26, y + 36)], INK, 1.1, arrow=True)
            f.box(x + 26, y, w - 26, 72, cause, bold=True, size=16)
        f.box(x, 450, w, 40, chapter, size=16, dash="5 4")
    f.save()


def lora_topology():
    radio = source(INCLUDE + "lora_protocol.h")
    value = lambda name: int(re.search(rf"\b{name}=(\d+)", radio)[1])
    f = Sheet("lora-topology", 1200, 560, "Stations, Gateway and shared channel",
              "Several Clients share one Gateway and one radio channel (left) and the exchange of wire v1 (right). "
              "A radio cannot receive while it sends. A Client therefore listens before it sends, and it sends again when no ACK comes.")
    f.text(262, 30, "One channel for all", 17, bold=True, anchor="middle")
    for n in range(3):
        y = 56 + n * 118
        f.box(40, y, 170, 76, [f"Client, node {n + 2}", "own key, own meter,", "own records"], "core0", bold=True, size=16)
        f.arrow([(210, y + 38), (264, y + 38)], dash="7 4", both=True)
    f.box(264, 56, 44, 312, [], None)
    f.text(292, 212, "shared channel, one sender at a time", 15, anchor="middle", rotate=-90)
    f.box(362, 156, 130, 112, ["Gateway", "address 1,", "one key for each", "Client"], bold=True, size=16)
    f.arrow([(308, 212), (362, 212)], dash="7 4", both=True)
    f.arrow([(427, 268), (427, 322)])
    f.box(362, 322, 130, 46, "Website", size=17)
    f.note(40, 410, [f"Default: {value('frequencyHz') / 1e6:g} MHz, {value('bandwidthKHz')} kHz, SF{value('sf')}, CR4/{value('cr')}, {value('powerDbm')} dBm.", "All radios of a network use the same radio settings.",
                     "Wire v1: after a frame of time T a Client is silent for 100 T.", "Adaptive-LoRa: the Gateway gives every Client its slot."], color=INK)
    client, gateway = 660, 1040
    f.lifelines(16, 544, (client, 150, ["Client", "wire v1"], "core0"), (gateway, 150, ["Gateway", "separate device"], None))
    up = lambda y, label, detail="": f.message(client, gateway, y, label, "7 4", detail)
    down = lambda y, label, detail="": f.message(gateway, client, y, label, "7 4", detail)
    up(108, "HELLO", "new session after each start")
    down(156, "ACK", "the Client is paired")
    up(214, "TELEMETRY", f"kWh every {value('intervalMs') // 1000} s")
    down(262, "ACK")
    down(316, "POLL", "asks for a live value or for one day")
    up(374, "TELEMETRY or CHECKPOINT", "a day needs five frames, each with its ACK")
    down(424, "ACK")
    f.line([(client + 14, 446), (gateway - 14, 446)], RULE, 1.0, "2 3")
    f.note(client + 20, 470, [f"No ACK in {value('ackMs') // 1000} s: the same frame again, {value('retries')} times.", "Then the Client starts with HELLO again.", "The records stay in the Client."], color=INK)
    f.save()


DRAWINGS = {
    "system-overview": system_overview, "architecture": architecture, "boot-flow": boot_flow,
    "checkpoint-schedule": checkpoint_schedule, "clock-source": clock_source, "gas-records": gas_records,
    "network-states": network_states, "enterprise-wifi": enterprise_wifi, "iot-uplink": iot_uplink,
    "adaptive-lora-sequence": adaptive_lora_sequence, "storage-pipeline": storage_pipeline,
    "power-recovery": power_recovery, "meter-discovery": meter_discovery, "troubleshooting": troubleshooting,
    "lora-topology": lora_topology,
}
