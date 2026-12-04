#pragma once
#include <stdint.h>
#include <HeltecBoardPins.h>
using namespace heltec_board;
constexpr char AP_SSID[] = "Midea Engineering AP";
// Fleet firmware uses the factory MAC suffix so identical images have distinct APs.
// Set false only for a deliberately retained single-unit legacy SSID.
constexpr bool AP_UNIQUE_NAME = true;
constexpr char AP_FLEET_PREFIX[] = "Midea Engineering";
static_assert(sizeof(AP_FLEET_PREFIX)-1<=19&&sizeof(AP_SSID)-1<=32,"AP names must fit the 32-byte Wi-Fi limit");
constexpr char AP_PASSWORD[] = "betahdijre12345";
constexpr uint8_t OLED_ADDRESS = 0x3C;
constexpr uint32_t LOCAL_OFFSET = 7 * 3600; // WIB. DS3231 stores UTC.

// One setting rotates every OLED screen, including startup and storage recovery.
constexpr bool OLED_ROTATE_180 = false;
// Stage 0 artwork is held before the existing loading animation.
constexpr uint32_t OLED_BOOT_SPLASH_MS = 3000;
static_assert(OLED_BOOT_SPLASH_MS<=10000,"Keep boot artwork hold within 10 seconds");
// Defaults for reading the legacy LED record and retaining its API shape.
constexpr uint8_t RGB_LED_DEFAULT_BRIGHTNESS = 128; // 0..255; web can override.
constexpr uint32_t RGB_LED_DEFAULT_PERIOD_MS = 8000;
static_assert(RGB_LED_DEFAULT_PERIOD_MS>=500&&RGB_LED_DEFAULT_PERIOD_MS<=30000,"LED cycle must be 500..30000 ms");

// Rev.5: GPIO41 drives tied DE and /RE.
// Connection settings can explicitly select the automatic-module alternative.
constexpr bool RS485_AUTO_DIRECTION = false;
