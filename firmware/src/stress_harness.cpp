// SPDX-License-Identifier: GPL-3.0-only
// Bench-only self-stress. Compiled only with -D STATION_STRESS=1, which the
// default env takes from the shell so the SDK cache is reused:
//   PLATFORMIO_BUILD_FLAGS="-D STATION_STRESS=1" pio run -t upload
// Every value below can be overridden the same way, e.g. -D STRESS_STALL_MS=20000.
#if defined(STATION_STRESS)
#include <Arduino.h>
#include "self_http_stress.h"

#ifndef STRESS_MASK
#define STRESS_MASK 0x3F            // all scenarios (see self_stress::Scenario)
#endif
#ifndef STRESS_GAP_MS
#define STRESS_GAP_MS 1500
#endif
#ifndef STRESS_STALL_MS
#define STRESS_STALL_MS 12000       // longer than the 8 s task watchdog
#endif
#ifndef STRESS_BURST
#define STRESS_BURST 6
#endif
#ifndef STRESS_FLOOD
#define STRESS_FLOOD 6
#endif
#ifndef STRESS_SQUEEZE_BYTES
#define STRESS_SQUEEZE_BYTES 20000
#endif
#ifndef STRESS_START_DELAY_MS
#define STRESS_START_DELAY_MS 20000  // let Wi-Fi, storage and the radio settle
#endif

namespace fort {
// Heavy GET endpoints of the station dashboard: the ~22 KB streamed status,
// the gzip page and bundle, and the LittleFS-backed history.
const char *const kPaths[] = {"/api/status", "/", "/assets/app.js", "/api/history"};

void task(void *) {
  vTaskDelay(pdMS_TO_TICKS(STRESS_START_DELAY_MS));
  self_stress::Config c;
  c.paths = kPaths;
  c.pathCount = sizeof(kPaths) / sizeof(kPaths[0]);
  c.enabledMask = STRESS_MASK;
  c.gapMs = STRESS_GAP_MS;
  c.stallMs = STRESS_STALL_MS;
  c.burstCount = STRESS_BURST;
  c.floodSockets = STRESS_FLOOD;
  c.squeezeBytes = STRESS_SQUEEZE_BYTES;
  static self_stress::Engine engine(c);
  Serial.println("[Stress] self HTTP stress running (bench build, not for installation)");
  engine.run();
}
} // namespace fort

// Declared in main.cpp, which calls it after webSetup().
void startStressHarness() {
  // Core 1 like a remote client's traffic: loopTask serves HTTP on core 0.
  xTaskCreatePinnedToCore(fort::task, "stress", 6144, nullptr, 1, nullptr, 1);
}
#endif
