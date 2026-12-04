// SPDX-License-Identifier: GPL-3.0-only
#pragma once

namespace heltec_board {
// WiFi LoRa 32 V3.4 with the owner's Rev.5 perfboard wiring. VDD_SPI-domain
// GPIO47/48 failed both level and UART loopback on the V3.4 station; keep them
// unused. GPIO40-42 are the pad-JTAG pins, free while JTAG uses native USB.
constexpr int PIN_TX = 42, PIN_RX = 40, PIN_RS485_DE = 41;
constexpr int PIN_SDA = 6, PIN_SCL = 7; // External DS3231 only.
constexpr int PIN_BUZZER = 5, PIN_USER = 0;
constexpr int PIN_OLED_SDA = 17, PIN_OLED_SCL = 18, PIN_OLED_RESET = 21;
constexpr int PIN_VEXT = 36, PIN_LED = 35;
constexpr int LORA_NSS = 8, LORA_SCK = 9, LORA_MOSI = 10, LORA_MISO = 11;
constexpr int LORA_RESET = 12, LORA_BUSY = 13, LORA_DIO1 = 14;
constexpr float LORA_TCXO_VOLTS = 1.8f;

constexpr bool externalPinAvailable(int pin) {
    return pin != 47 && pin != 48 &&
           pin != 0 && pin != 3 && pin != 45 && pin != 46 && // Strapping pins.
           pin != 19 && pin != 20 && // Native USB.
           pin != PIN_USER && pin != PIN_OLED_SDA && pin != PIN_OLED_SCL &&
           pin != PIN_OLED_RESET && pin != PIN_VEXT && pin != PIN_LED &&
           pin != LORA_NSS && pin != LORA_SCK && pin != LORA_MOSI &&
           pin != LORA_MISO && pin != LORA_RESET && pin != LORA_BUSY && pin != LORA_DIO1;
}
static_assert(externalPinAvailable(PIN_TX) && externalPinAvailable(PIN_RX) &&
              externalPinAvailable(PIN_RS485_DE) && externalPinAvailable(PIN_SDA) &&
              externalPinAvailable(PIN_SCL) && externalPinAvailable(PIN_BUZZER),
              "Heltec peripheral wiring conflicts with a reserved GPIO");

// UART trials may use the installed UART pair or the native USB pads.
inline bool diagnosticPinReserved(unsigned pin) {
    return pin != PIN_RX && pin != PIN_TX && pin != 19 && pin != 20;
}
}
