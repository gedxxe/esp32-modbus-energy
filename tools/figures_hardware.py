"""Figures of the wiring, the serial bus, the meters and the screen, and the wiring lists."""
import csv, html, io, json, re

from figures import INK, PAPER, ROOT, RULE, SOFT, Figure, write

MONO = "Consolas, 'Liberation Mono', 'DejaVu Sans Mono', 'Courier New', monospace"
# JP3 pin numbers from the Heltec V3.2 reference schematic.
JP3 = {5: 16, 6: 17, 7: 18, 40: 9, 41: 8, 42: 7}


def source(path):
    return (ROOT / path).read_text(encoding="utf-8")


def find(path, pattern):
    """First group of a pattern in a firmware file. A changed source stops the drawing."""
    match = re.search(pattern, source(path))
    if not match:
        raise ValueError(f"{path}: no match for {pattern}")
    return match[1]


def board_pins():
    return {k: int(v) for k, v in re.findall(r"\b((?:PIN|LORA)_[A-Z0-9_]+)\s*=\s*(\d+)", source("firmware/lib/FortMeter/src/HeltecBoardPins.h"))}


def transport(name):
    return int(find("firmware/lib/FortMeter/src/FortTransport.h", rf"\b{name}=(\d+)[,;]"))


# --- circuit symbols --------------------------------------------------------

def dot(f, x, y):
    f.parts.append(f'<circle cx="{x}" cy="{y}" r="3.6" fill="{INK}"/>')


def supply(f, x, y, stub, name="3V3"):
    """Supply symbol above the pin at x, y."""
    f.line([(x, y), (x, y - stub)], lw=1.2)
    f.line([(x - 11, y - stub), (x + 11, y - stub)], lw=1.8)
    f.text(x, y - stub - 6, name, 15, anchor="middle")


def ground(f, x, y, stub=18):
    f.line([(x, y), (x, y + stub)], lw=1.2)
    for n, half in enumerate((11, 7, 3)):
        f.line([(x - half, y + stub + 5 * n), (x + half, y + stub + 5 * n)], lw=1.6)


def resistor(f, x, y, h, label, dash=""):
    """Vertical resistor from y to y + h, value at its right."""
    f.rect(x - 6, y, 12, h, PAPER, INK, 1.2, dash)
    for n, line in enumerate(label):
        f.text(x + 13, y + h / 2 + 5 + 18 * (n - (len(label) - 1) / 2), line, 15)


def open_end(f, x, y):
    """Pin without a connection."""
    f.line([(x - 5, y - 5), (x + 5, y + 5)], lw=1.4)
    f.line([(x - 5, y + 5), (x + 5, y - 5)], lw=1.4)


def pin(f, x, y, side, name, number=""):
    """Pin at the edge x of a block: name inside, number of the header outside above the net."""
    inside, sign = ("start", 1) if side == "left" else ("end", -1)
    f.text(x + 7 * sign, y + 5, name, 15, anchor=inside)
    if number:
        f.text(x - 6 * sign, y - 5, number, 14, SOFT, anchor="end" if side == "left" else "start")


# --- wiring lists -----------------------------------------------------------

def save_list(name, rows):
    stream = io.StringIO(newline="")
    csv.writer(stream, lineterminator="\n").writerows(rows)
    write(ROOT / f"docs/{name}.csv", stream.getvalue())


def station_nets(a="FORT.58/A", b="FORT.59/B"):
    p = {k[4:]: f"ESP32.GPIO{v}" for k, v in board_pins().items() if k.startswith("PIN_")}
    rows = [("wire", "net", "from", "to"),
            ("P01", "3V3", "ESP32.3V3", "rail.3V3"), ("P02", "GND", "ESP32.GND", "rail.GND"),
            ("P03", "5V", "EXTERNAL.5V", "ESP32.5V"), ("P04", "GND", "EXTERNAL.GND", "rail.GND")]
    for part in ("DS3231", "RS485", "BUZZER"):
        rows += [(part + "-P", "3V3", "rail.3V3", part + ".VCC"), (part + "-G", "GND", "rail.GND", part + ".GND")]
    return rows + [
        ("RTC-SDA", "SDA", p["SDA"], "DS3231.SDA"), ("RTC-SCL", "SCL", p["SCL"], "DS3231.SCL"),
        ("OLED-SDA", "SDA", p["OLED_SDA"], "ONBOARD_OLED.SDA"), ("OLED-SCL", "SCL", p["OLED_SCL"], "ONBOARD_OLED.SCL"),
        ("OLED-RESET", "RESET", p["OLED_RESET"], "ONBOARD_OLED.RST"),
        ("R01", "UART_RX", "RS485.RO", p["RX"]), ("R02", "UART_TX", p["TX"], "RS485.DI"),
        ("R03", "RS485_DIR", p["RS485_DE"], "RS485.DE"), ("R04", "RS485_DIR", p["RS485_DE"], "RS485./RE"),
        ("R05", "RS485_A", "RS485.A", a), ("R06", "RS485_B", "RS485.B", b),
        ("BZ01", "BUZZER_PWM", p["BUZZER"], "BUZZER.I/O"), ("U01", "USER", p["USER"], "ONBOARD_USER.switch"),
        ("D01", "LED", p["LED"], "ONBOARD_LED.anode"), ("V01", "VEXT_CTRL", p["VEXT"], "ONBOARD_VEXT.control")]


def radio_nets():
    signals = ("NSS", "SCK", "MOSI", "MISO", "RESET", "BUSY", "DIO1")
    pins = board_pins()
    return [("from", "to")] + [(f"ESP32.GPIO{pins['LORA_' + s]}", f"SX1262.{s}") for s in signals] + [
        ("SX1262.DIO2", "RF_SWITCH.control"), ("SX1262.DIO3", "TCXO.1V8"), ("SX1262.RF", "LORA_UFL.antenna")]


# --- wiring -----------------------------------------------------------------

def wiring_overview():
    p = board_pins()
    g = lambda name: f"GPIO{p['PIN_' + name]}"
    jp = lambda name: f"JP3.{JP3[p['PIN_' + name]]}"
    f = Figure("wiring-overview", 1200, 640, "Wiring of the station, Rev.5",
               "Wiring of the station, Rev.5. All 3V3 symbols are one net and all ground symbols are one net. The ESP32 is the only master on the bus. "
               "The blocks show the connections, not the positions of the pins on the parts. Dashed parts are optional.")
    hx, hr, my = 400, 700, 62                       # Heltec: left edge, right edge, top
    f.rect(hx, my, hr - hx, 530, lw=1.4)
    f.text(550, 116, "Heltec WiFi LoRa 32 V3.4", 17, bold=True, anchor="middle")
    supply(f, 460, my, 20)
    f.text(460, my + 18, "3V3", 15, anchor="middle")
    f.line([(640, my), (640, 40)], lw=1.2)
    f.parts.append(f'<circle cx="640" cy="36" r="4" fill="{PAPER}" stroke="{INK}" stroke-width="1.2"/>')
    f.text(640, my + 18, "5V", 15, anchor="middle")
    f.text(652, 41, "+ of an isolated 5 V supply, or use USB-C", 15)
    ground(f, 550, 592)
    f.text(550, 586, "GND", 15, anchor="middle")

    # Clock
    f.rect(40, 118, 200, 146, lw=1.4)
    f.text(120, 175, "DS3231", 17, bold=True, anchor="middle")
    for n, line in enumerate(("clock in UTC", "address 0x68")):
        f.text(108, 197 + 19 * n, line, 15, SOFT, anchor="middle")
    supply(f, 80, 118, 20)
    f.text(80, 135, "VCC", 15, anchor="middle")
    ground(f, 80, 264)
    f.text(80, 257, "GND", 15, anchor="middle")
    for y, name in ((160, "SDA"), (196, "SCL")):
        pin(f, 240, y, "right", name)
        pin(f, hx, y, "left", g(name), jp(name))
        f.line([(240, y), (hx, y)], lw=1.2)
        f.text(285, y - 5, name, 15, anchor="middle")
    pin(f, 240, 232, "right", "SQW, 32K")
    f.line([(240, 232), (268, 232)], lw=1.2)
    open_end(f, 268, 232)
    f.text(281, 237, "open", 15)

    # Buzzer
    f.rect(40, 346, 200, 110, lw=1.4)
    f.text(124, 397, "Passive buzzer", 17, bold=True, anchor="middle")
    f.text(124, 416, "module", 15, SOFT, anchor="middle")
    supply(f, 80, 346, 18)
    f.text(80, 363, "VCC", 15, anchor="middle")
    ground(f, 80, 456)
    f.text(80, 449, "GND", 15, anchor="middle")
    pin(f, 240, 392, "right", "I/O")
    pin(f, hx, 392, "left", g("BUZZER"), jp("BUZZER"))
    f.line([(240, 392), (hx, 392)], lw=1.2)
    f.text(310, 410, "BUZZER_PWM", 15, anchor="middle")
    f.line([(270, 392), (270, 372)], lw=1.2, dash="4 3")
    dot(f, 270, 392)
    resistor(f, 270, 332, 40, ("10 kΩ", "optional"), "4 3")
    supply(f, 270, 332, 14)

    # Transceiver
    f.rect(890, 118, 130, 210, lw=1.4)
    f.text(966, 217, "RS485", 17, bold=True, anchor="middle")
    f.text(966, 236, "module, 3.3 V", 14, SOFT, anchor="middle")
    supply(f, 955, 118, 20)
    f.text(955, 135, "VCC", 15, anchor="middle")
    ground(f, 955, 328)
    f.text(955, 321, "GND", 15, anchor="middle")
    for y, signal, there, net in ((160, "TX", "DI", "UART_TX"), (196, "RX", "RO", "UART_RX"), (244, "RS485_DE", "DE", "RS485_DIR")):
        pin(f, hr, y, "right", g(signal), jp(signal))
        pin(f, 890, y, "left", there)
        f.line([(hr, y), (890, y)], lw=1.2)
        f.text(802, y - 5, net, 15, anchor="middle")
    pin(f, 890, 284, "left", "/RE")
    f.line([(862, 244), (862, 284), (890, 284)], lw=1.2)
    dot(f, 862, 244)
    f.line([(770, 244), (770, 262)], lw=1.2)
    dot(f, 770, 244)
    resistor(f, 770, 262, 40, ("10 kΩ",))
    ground(f, 770, 302, 12)

    # Meter
    f.rect(1080, 118, 80, 210, lw=1.4)
    f.text(1120, 142, "Fort", 17, bold=True, anchor="middle")
    for y, a, b in ((178, "A", "58/A"), (214, "B", "59/B")):
        pin(f, 1020, y, "right", a)
        pin(f, 1080, y, "left", b)
        f.line([(1020, y), (1080, y)], lw=1.2)
    f.text(1087, 285, "70/COM", 15, SOFT)
    f.line([(1080, 280), (1058, 280)], lw=1.2)
    open_end(f, 1058, 280)
    f.text(1114, 348, "70/COM is not", 15, SOFT, anchor="middle")
    f.text(1114, 366, "a bus ground", 15, SOFT, anchor="middle")

    # Parts on the board
    f.rect(414, 424, 272, 140, "none", RULE, 1.1, "2 3")
    f.text(550, 443, "On the board, no wires (GPIO)", 15, bold=True, anchor="middle")
    radio = {k[5:]: v for k, v in p.items() if k.startswith("LORA_")}
    for n, (name, text) in enumerate((
            ("OLED", f"SDA {p['PIN_OLED_SDA']}, SCL {p['PIN_OLED_SCL']},"),
            ("", f"RST {p['PIN_OLED_RESET']}, Vext {p['PIN_VEXT']}"),
            ("SX1262", f"NSS {radio['NSS']}, SCK {radio['SCK']}, MOSI {radio['MOSI']},"),
            ("", f"MISO {radio['MISO']}, RST {radio['RESET']},"),
            ("", f"BUSY {radio['BUSY']}, DIO1 {radio['DIO1']}"),
            ("USER", f"{p['PIN_USER']}, status LED {p['PIN_LED']}"))):
        f.text(424, 464 + 18.5 * n, name, 15)
        f.text(490, 464 + 18.5 * n, text, 15)

    # Levels
    left, top = 760, 424
    f.text(left, top, "Meaning of the levels, 0 V and 3.3 V", 15, bold=True)
    rows = (("Pin", "LOW", "HIGH"),
            (g("RS485_DE"), "receive, also at reset", "transmit"),
            (g("BUZZER"), "sound", "silent"),
            (g("USER"), "button pressed", "released, pull-up"),
            (g("VEXT"), "OLED has power", "OLED off"),
            (g("LED"), "LED off", "LED on"))
    f.line([(left, top + 8), (1160, top + 8)], lw=1.2)
    for n, row in enumerate(rows):
        for x, cell in zip((left, left + 90, left + 260), row):
            f.text(x, top + 27 + 24 * n, cell, 15, bold=n == 0)
    f.line([(left, top + 35), (1160, top + 35)], lw=0.7)
    f.line([(left, top + 157), (1160, top + 157)], lw=1.2)
    f.save()
    save_list("wiring-netlist", station_nets())
    save_list("wiring-lora", radio_nets())


def terminals(f, x, y, cells, other=False):
    """Row of screw terminals: number in the box, function below. Dashed: not for the bus."""
    for number, name, w in cells:
        f.rect(x, y, w, 32, PAPER, RULE if other else INK, 1.1 if other else 1.8, "4 3" if other else "")
        f.text(x + w / 2, y + 22, number, 17, SOFT if other else INK, not other, "middle")
        f.text(x + w / 2, y + 50, name, 15, SOFT if other else INK, anchor="middle")
        x += w
    return x


def wiring_meters():
    f = Figure("wiring-meters", 1200, 398, "Communication terminals of each meter",
               "Communication terminals of each meter. Connect A of the station to A of the meter and B to B. Thick boxes belong to the RS485 bus, dashed boxes do not. "
               "Where the box holds a letter or a sign, no supplied document gives a terminal number: follow the label on the meter.")
    cells = (
        ("Station, RS485 module", (("A", "", 44), ("B", "", 44)), (), ("Two wires go to the meter.",)),
        ("Fort", (("58", "A", 44), ("59", "B", 44)), (("70", "COM", 44), ("71–74", "inputs", 58)),
         ("70/COM is the common of the switch", "inputs, not a bus ground.", "Shielded twisted pair.")),
        ("Acrel ADL400", (("21", "A1", 44), ("22", "B1", 44)), (("17", "Ep+", 44), ("18", "Ep−", 44)),
         ("17 and 18 are the pulse output.", "The manual names no bus ground.", "Shielded twisted pair.")),
        ("Acrel APM800, 801, 810", (("21", "A1", 44), ("22", "B1", 44)), (("39", "COM", 44), ("17–20", "pulse", 58)),
         ("39/COM is the common of the switch", "inputs, not a bus ground.", "Cable shield to earth.")),
        ("Acrel ACR10R", (("A", "", 44), ("B", "", 44), ("COM2", "", 60)), (),
         ("COM2 is the third wire of the bus.", "Never connect it to earth.", "Cable shield to earth.")),
        ("Habuer", (("A", "", 44), ("B", "", 44)), (), ("Shield: not documented.",)),
        ("Schneider PM5100", (("+", "", 44), ("−", "", 44)), (),
         ("The project documents do not say", "which one is A.", "Shield: not documented.")),
        ("Gas flow meter", (("A", "", 44), ("B", "", 44)), (), ("Shield: not documented.",)))
    for n, (name, bus, other, notes) in enumerate(cells):
        x, y = 40 + n % 4 * 286, 34 + n // 4 * 208
        f.text(x, y, name, 17, bold=True)
        f.line([(x, y + 9), (x + 262, y + 9)], RULE, 0.8)
        end = terminals(f, x, y + 24, bus)
        terminals(f, end + 24, y + 24, other, True)
        for k, note in enumerate(notes):
            f.text(x, y + (102 if n in (1, 2, 3) else 82) + 19 * k, note, 15, SOFT)
    f.save()
    save_list("wiring-acrel-adl400", station_nets("ACREL.21/A1", "ACREL.22/B1"))
    save_list("wiring-habuer", station_nets("HABUER.A_label", "HABUER.B_label"))


# --- serial bus -------------------------------------------------------------

def span(f, x0, x1, y, label):
    """Dimension line with a bar at each end."""
    f.line([(x0, y), (x1, y)], lw=1.0)
    for x in (x0, x1):
        f.line([(x, y - 6), (x, y + 6)], lw=1.0)
    f.text((x0 + x1) / 2, y - 9, label, 15, anchor="middle")


def rs485_timing():
    p, settle, gap, limit = board_pins(), transport("settleUs"), transport("gapMs"), transport("responseMs")
    hold = int(find("firmware/lib/FortMeter/src/FortTransport.h", r"delayMicroseconds\((\d+)\); // Field-tested guard"))
    gas = int(find("firmware/include/flow_meter.h", r"RESPONSE_MS = (\d+)"))
    ms = lambda size: f"{size * 10 / 9.6:.1f} ms"      # 8N1: ten bits for a byte at 9600 baud
    f = Figure("rs485-timing", 1200, 510, "Direction control and timing of one exchange",
               "Direction control and timing of one exchange. The meter must answer after the station has released the bus and before the limit ends. "
               "The time axis is not to scale. The byte times are for 9600 baud, 8N1, and a reading of two registers.")
    start, rise, tx, end, low, rx, done, again, right = 270, 318, 418, 590, 690, 800, 950, 1076, 1160
    hold_x = end + (low - end) * hold / settle
    for x in (rise, tx, end, low, rx, done, again):
        f.line([(x, 46), (x, 462)], RULE, 0.7, "2 4")
    for a, b, label in ((rise, tx, f"{settle} µs"), (tx, end, "request"), (end, low, f"{settle} µs"), (low, rx, "meter works"),
                        (rx, done, "response"), (done, again, f"{gap} ms or more")):
        span(f, a, b, 40, label)

    def row(y, name, more):
        f.text(40, y - 14, name, 17, bold=True)
        f.text(40, y + 5, more, 15, SOFT)

    def level(y, high):
        """Digital level, HIGH during the given pairs of x."""
        points = [(start, y)]
        for a, b in high:
            points += [(a, y), (a, y - 32), (b, y - 32)] + ([(b, y)] if b < right else [])
        f.line(points + ([(right, y)] if high[-1][1] < right else []), lw=1.8)

    note = lambda a, b, y, s: f.text((a + b) / 2, y, s, 15, anchor="middle", halo=True)
    de = f"DE and /RE, GPIO{p['PIN_RS485_DE']}"
    row(116, de, "Fort, Habuer, ACR, APM, gas")
    level(116, ((rise, end), (again, right)))
    note(rise, end, 105, "HIGH: the station drives the bus")
    note(low, done, 107, "LOW: the station listens")
    row(188, de, "ADL400, Schneider")
    level(188, ((rise, hold_x), (again, right)))
    span(f, end, hold_x, 180, "")
    note(end, hold_x, 208, f"{hold} µs")

    row(260, f"DI, GPIO{p['PIN_TX']}", "idle is HIGH")
    f.line([(start, 228), (again + 34, 228)], lw=1.8)
    f.box(tx, 228, end - tx, 32, f"8 bytes, {ms(8)}", size=15)
    f.parts.append(f'<path d="M{right} 228H{again + 34}V260H{right}" fill="{PAPER}" stroke="{INK}" stroke-width="1.1"/>')

    row(332, f"RO, GPIO{p['PIN_RX']}", "module output, off if /RE is HIGH")
    f.line([(start, 300), (rise, 300)], lw=1.8)
    f.line([(rise, 300), (end, 300)], RULE, 1.4, "5 4")
    f.line([(end, 300), (again, 300)], lw=1.8)
    f.line([(again, 300), (right, 300)], RULE, 1.4, "5 4")
    f.box(rx, 300, done - rx, 32, f"9 bytes, {ms(9)}", size=15)

    f.text(40, 382, "Limit for the response", 17, bold=True)
    f.arrow([(low, 370), (right, 370)])
    f.line([(low, 363), (low, 377)], lw=1.2)
    f.text(low + 10, 391, f"{limit} ms for a power meter, {gas} ms for the gas flow meter", 15, halo=True)

    row(446, "Automatic direction", f"other module, GPIO{p['PIN_RS485_DE']} open")
    level(446, ((tx, end), (again + 34, right)))
    note(tx, end, 435, "module drives the bus")
    f.arrow([(start, 480), (right, 480)])
    f.text(right, 500, "time", 15, anchor="end")
    f.save()


def crc16(frame):
    crc = 0xFFFF
    for byte in frame:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ (0xA001 if crc & 1 else 0)
    return crc.to_bytes(2, "little")


def modbus_frame():
    fort = profiles()[0]
    start, scale = fort["address"], fort["scale"]
    f = Figure("modbus-frame", 700, 412, "Modbus request and response, function 03",
               f"Modbus request and response, function 03. The station asks slave 1 for two registers from 0x{start:04X}, the energy of a Fort meter. "
               "The CRC covers all bytes before it, and its low byte goes first. The value is an example.")

    def row(y, title, fields):
        f.text(40, y, title, 17, bold=True)
        x, w = 40, 68
        for name, data in fields + [("CRC", crc16(b"".join(data for _, data in fields)))]:
            wide = w * len(data)
            f.text(x + wide / 2, y + 27, name, 15, anchor="middle")
            for n, byte in enumerate(data):
                f.rect(x + n * w, y + 35, w, 32, lw=0.8)
                f.text(x + (n + 0.5) * w, y + 57, f"{byte:02X}", 17, anchor="middle")
            f.rect(x, y + 35, wide, 32, "none", INK, 1.8)
            f.text(x + wide / 2, y + 84, f"{len(data)} byte" + "s" * (len(data) > 1), 14, SOFT, anchor="middle")
            x += wide

    raw = 123456
    row(28, "Request, station to meter", [("Slave", b"\x01"), ("Function", b"\x03"), ("First register", start.to_bytes(2, "big")), ("Number of registers", b"\x00\x02")])
    row(146, "Response, meter to station", [("Slave", b"\x01"), ("Function", b"\x03"), ("Data size", b"\x04"), ("Two registers, high word first", raw.to_bytes(4, "big"))])
    f.text(40, 258, f"0x{raw:08X} = {raw}. Fort: {raw} × {scale:g} kWh = {raw * scale:g} kWh, before PT and CT.", 15)
    row(302, "Refusal, meter to station", [("Slave", b"\x01"), ("Function", b"\x83"), ("Reason", b"\x02")])
    f.text(400, 350, "83 is 03 with the high bit set.", 15)
    f.text(400, 369, "Reason 02: no such register.", 15)
    f.save()


# --- meters -----------------------------------------------------------------

def profiles():
    """The profile table of MeterProfiles.h, in the order of the IDs."""
    text = source("firmware/lib/FortMeter/src/MeterProfiles.h")
    ids = {k: int(v) for k, v in re.findall(r"([A-Z][A-Z0-9_]+)=(\d+)", re.search(r"enum Id : uint8_t \{(.*?)\}", text)[1])}
    table = text[text.index("table[]={"):text.index("static_assert(sizeof(table)")]
    found = []
    for name, key, body in re.findall(r'\{([A-Z][A-Z0-9_]+),"([\w-]+)",(.*?),(?:true|false)\}', table, re.S):
        registers = re.findall(r"\{(\w+),(\d),(\w+),([\d.]+)\}", body)
        address, words, encoding, scale = registers[4]          # current, voltage, power, frequency, energy
        found.append(dict(id=ids[name], key=key, address=int(address, 0), words=int(words), encoding=encoding, scale=float(scale),
                          ratio=re.search(r"PT_FRACTION_CT|PT_CT|NO_RATIO", body)[0], snapshot="FIELD_PF|" in body))
    if [q["id"] for q in found] != list(range(ids["COUNT"])) or any(q["words"] != 2 for q in found):
        raise ValueError("MeterProfiles.h: the profile table has another form")
    return found


def energy_decode():
    names = {"fort": "Fort", "adl400-legacy": "Acrel ADL400, forward energy", "habuer": "Habuer", "acrel-acr": "Acrel ACR10R",
             "acrel-apm": "Acrel APM800, 801, 810", "acrel-adl400": "Acrel ADL400, total energy",
             "schneider-pm5100": "Schneider PM5100, delivered", "schneider-pm5100-dr": "Schneider PM5110, delivered + received"}
    ratios = {"PT_FRACTION_CT": "PT / divisor × CT", "PT_CT": "PT × CT", "NO_RATIO": "none, meter total"}
    f = Figure("energy-decode", 1200, 540, "From registers to an accepted reading",
               "From registers to an accepted reading, and the energy register of each profile. Core 1 does all the steps. A failed step rejects the whole reading, "
               "and the last accepted value stays. Every profile reads two registers, high word first.")
    steps = (("Read", "function 03,", "one request", "for each value"), ("Frame", "CRC, slave,", "function,", "length"), ("Words", "high word first,", "32 bits"),
             ("Type", "UInt32", "or Float32"), ("Factor", "from the", "profile, kWh"), ("Checks", "finite and", "not negative,", "none missing"),
             ("Ratios", "PT and CT,", "1 to 9999,", "once or none"), ("Increase", "not above", "100 MW"), ("Accepted", "value, time,", "raw counter"))
    w, gap = 108, 18.5
    left = lambda n: 40 + n * (w + gap)
    for n, step in enumerate(steps):
        f.box(left(n), 24, w, 88, step, "core1", 17, True)
        if n:
            f.arrow([(left(n) - gap, 68), (left(n), 68)])
    f.box(left(1), 146, left(8) - gap - left(1), 32, "Rejected: the last accepted value stays and becomes older", "core1", 16)
    for n in (1, 5, 6, 7):
        f.arrow([(left(n) + w / 2, 112), (left(n) + w / 2, 146)])
        f.text(left(n) + w / 2 + 8, 133, "failed", 15)

    columns = ((40, "ID"), (76, "Profile"), (384, "First register"), (520, "Type"), (610, "Factor"), (690, "PT and CT"), (860, "Read together with"), (1030, "Use"))
    top = 228
    f.line([(40, top - 20), (1160, top - 20)], lw=1.4)
    for x, name in columns:
        f.text(x, top, name, 15, bold=True)
    f.line([(40, top + 9), (1160, top + 9)], lw=0.8)
    for n, q in enumerate(profiles()):
        use = "old records only" if q["key"] in ("adl400-legacy", "schneider-pm5100") else "after comparison" if q["key"] in ("acrel-acr", "acrel-apm") else "yes"
        cells = (str(q["id"]), names[q["key"]], f"0x{q['address']:04X} ({q['address']})", {"U32": "UInt32", "F32": "Float32"}[q["encoding"]],
                 f"{q['scale']:g}", ratios[q["ratio"]], "PF, Hz, kvarh" if q["snapshot"] else "nothing", use)
        for (x, _), cell in zip(columns, cells):
            f.text(x, top + 32 + 26 * n, cell, 16, SOFT if use == "old records only" else INK)
    end = top + 32 + 26 * 8 - 12
    f.line([(40, end), (1160, end)], lw=1.4)
    f.text(40, end + 23, "After comparison: the profile records only when a saved device was compared with the meter display. Register numbers start at 0.", 15, SOFT)
    f.text(40, end + 43, "Never multiply a meter total by PT or CT again. A counter that became smaller is accepted, but it breaks the interval.", 15, SOFT)
    f.save()


# --- screen -----------------------------------------------------------------

def pixels(lit):
    """SVG path of the lit points of the 128 x 64 screen."""
    path = []
    for y in range(64):
        x = 0
        while x < 128:
            first = x
            while x < 128 and lit(x, y):
                x += 1
            if x > first:
                path.append(f"M{first} {y}h{x - first}v1h-{x - first}z")
            x += 1
    return f'<path d="{"".join(path)}" fill="#fff" shape-rendering="crispEdges"/>'


def glyphs(x, y, text, size=1):
    """Text at a cursor position of the OLED: every character is 6 points wide and 8 high."""
    return (f'<text x="{x}" y="{y + 7 * size}" font-size="{10 * size}" textLength="{6 * size * len(text) - size}" lengthAdjust="spacingAndGlyphs" '
            f'xml:space="preserve" fill="#fff">{html.escape(text)}</text>')


def idle_frame(index):
    info, packed = json.loads(source("firmware/assets/oled/idle.json")), (ROOT / "firmware/assets/oled/idle.rle").read_bytes()
    data, raw, at = packed[info["offsets"][index]:info["offsets"][index + 1]], bytearray(), 0
    while at < len(data):
        token = data[at]
        if token < 128:
            raw += data[at + 1:at + token + 2]
            at += token + 2
        else:
            raw += bytes([data[at + 1]]) * (token - 127)
            at += 2
    return pixels(lambda x, y: raw[y * 16 + x // 8] & (128 >> x % 8))


def splash():
    header = "firmware/include/oled_frames.h"
    w, h, x0, y0 = (int(find(header, rf"OLED_BOOT_{k}=(-?\d+)")) for k in ("WIDTH", "HEIGHT", "X", "Y"))
    bits = bytes(int(v, 16) for v in re.findall(r"0x([0-9a-fA-F]{2})", source("firmware/assets/oled/boot-logo.xbm")))
    return pixels(lambda x, y: 0 <= x - x0 < w and 0 <= y - y0 < h and bits[(y - y0) * ((w + 7) // 8) + (x - x0) // 8] & (1 << (x - x0) % 8))


def oled_screens():
    titles = re.findall(r'"([^"]+)"', find("firmware/src/main.cpp", r"const char \*titles\[\]=\{([^}]+)\}"))
    hold = int(find("firmware/include/board.h", r"OLED_BOOT_SPLASH_MS = (\d+)")) // 1000
    idle = int(find("firmware/include/screen_saver.h", r"idleSeconds=(\d+)"))
    f = Figure("oled-screens", 1200, 566, "Pages of the OLED",
               "Pages of the OLED, 128 × 64 points, with example values. A short press of USER shows the next page. A long press on a capture page of a power meter shows the next time, "
               "and on every other page it switches the alarm sound off or on. The first press during the idle animation only wakes the screen. While the station asks a question, before a new certificate or the download of a core dump, a short press says yes and a long one no.")
    title = lambda text: glyphs(0, 0, text) + '<path d="M0 11h128v1h-128z" fill="#fff"/>'
    rows = lambda *lines: "".join(glyphs(*line) for line in lines)
    foot = rows((0, 45, "08:42:16 WIB"), (98, 45, "OK"), (0, 56, "192.168.4.1"))
    capture = lambda day, value, saved: rows((0, 16, day), (0, 29, value, 2), (0, 49, saved), (0, 57, "Fort"))
    network = lambda sta, ap, lora: title(titles[3]) + rows((0, 16, "STA " + sta), (0, 24, "AP  " + ap), (0, 32, "LoRa " + lora), (0, 56, "Setup via dashboard"))
    bars = (9, 7, 6, 5, 5, 8, 14, 21, 26, 28, 27, 24, 20, 25, 29, 31, 27, 22, 16, 12, 10, 9, 8, 7)
    hours = '<path d="M3 49h122v1h-122z' + "".join(f"M{4 + 5 * n} {49 - h}h3v{h}h-3z" for n, h in enumerate(bars)) + '" fill="#fff"/>'
    loading = (rows((15, 7, "MIDEA ENGINEERING"), (18, 24, "ENERGY", 2)) + '<path d="M105.5 19.5L95.5 33.5H106.5L96.5 46.5M10.5 53.5h107v5h-107z" '
               'fill="none" stroke="#fff"/><path d="M12 55h70v2h-70z" fill="#fff"/>')
    screens = (
        (f"Start: picture for {hold} s", splash()), ("Start: loading", loading),
        ("Page 1, power meter", title(titles[0]) + rows((0, 16, "128432.73", 2), (0, 32, "kWh | Fort")) + foot),
        ("Page 1, gas flow meter", title("GAS TURBINE FLOW") + rows((0, 16, "36.42", 2), (0, 32, "Nm3/h")) + foot),
        ("Page 2, power meter", title(titles[1]) + capture("2026-10-28 07:00", "128400.000", "07:00:01 saved")),
        ("Page 3, power meter", title(titles[2]) + capture("2026-10-28 18:00", "128480.000", "18:00:01 saved")),
        ("Page 2, gas flow meter (no page 3)", title("HOURLY CONSUMPTION") + hours + glyphs(3, 54, "Last 24 h WIB / Nm3")),
        ("Page 4, access point only", network("--", "192.168.4.1", "OFF")),
        ("Page 4, in a Wi-Fi network", network("192.0.2.42", "--", "PAIRED")),
        ("Page 5, diagnostics", title(titles[4]) + rows((0, 16, "CRC:0 T/O:2"), (0, 24, "Time:RTC FS:OK"), (0, 32, "ID:1 9600N"), (0, 40, "ALARM ENABLED"), (0, 48, "Fort"))),
        (f"Idle, {idle} s after the last press", idle_frame(0)), 
        ("Question before a new certificate", rows((0, 0, "APPROVE LOGIN SERVER?"), (10, 13, "3f9a 07c4", 2), (10, 30, "d15e 82b6", 2), (0, 48, "Tap USER:   yes"), (0, 56, "Hold USER:  no   57s"))))
    for n, (label, body) in enumerate(screens):
        x, y = 40 + n % 4 * 288, 20 + n // 4 * 182
        f.parts.append(f'<rect x="{x}" y="{y}" width="256" height="136" fill="#000"/><svg x="{x + 4}" y="{y + 5}" width="248" height="126" '
                       f'viewBox="-1 -1 130 66" font-family="{MONO}">{body}</svg>')
        f.text(x + 128, y + 157, label, 16, anchor="middle")
    f.save()


DRAWINGS = {"wiring-overview": wiring_overview, "wiring-meters": wiring_meters, "rs485-timing": rs485_timing,
            "modbus-frame": modbus_frame, "energy-decode": energy_decode, "oled-screens": oled_screens}
