// SPDX-License-Identifier: GPL-3.0-only
// Bench wiring of the standalone gas flow monitor, selected only by tools/pio_pinmap.py.
// RS485 transceiver DI=GPIO4, RO=GPIO5, DE and /RE tied to GPIO6. These pins are the
// Rev.3 buzzer and DS3231 pins, so the optional DS3231 moves to GPIO47/GPIO48 and the
// optional buzzer to GPIO7. Without a DS3231 the clock comes from SNTP.
constexpr int PIN_RX = 5, PIN_TX = 4, PIN_RS485_DE = 6;
constexpr int PIN_SDA = 47, PIN_SCL = 48;
constexpr int PIN_BUZZER = 7, PIN_USER = 0;
