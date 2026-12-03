// SPDX-License-Identifier: GPL-3.0-only
#pragma once

namespace heltec_board {
#if defined(MIDEA_BENCH_RS485_PINS)
// Opt-in bench wiring (tools/pio_pinmap.py). Never the default for the Rev.3 board.
#include "HeltecBenchPins.inc"
#else
// WiFi LoRa 32 V3.4 with the Rev.3 perfboard peripheral wiring.
constexpr int PIN_RX = 48, PIN_TX = 47, PIN_RS485_DE = 4;
constexpr int PIN_SDA = 6, PIN_SCL = 7; // External DS3231 only.
constexpr int PIN_BUZZER = 5, PIN_USER = 0;
#endif
constexpr int PIN_OLED_SDA = 17, PIN_OLED_SCL = 18, PIN_OLED_RESET = 21;
constexpr int PIN_VEXT = 36, PIN_LED = 35;
constexpr int LORA_NSS = 8, LORA_SCK = 9, LORA_MOSI = 10, LORA_MISO = 11;
constexpr int LORA_RESET = 12, LORA_BUSY = 13, LORA_DIO1 = 14;
constexpr float LORA_TCXO_VOLTS = 1.8f;

// Keep UART experiments off the installed peripherals, USB console and boot pins.
inline bool diagnosticPinReserved(unsigned pin) {
    return pin != PIN_RX && pin != PIN_TX && pin != 19 && pin != 20;
}
}
