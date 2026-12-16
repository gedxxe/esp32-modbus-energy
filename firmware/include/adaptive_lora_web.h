// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Queue-only HTTP adapter for the Adaptive-LoRa stack selection and client
// credential. Handlers validate input and hand copies to core 1; they never
// open NVS and never echo credential bytes.
#include <ArduinoJson.h>
#include <WebServer.h>
#include "adaptive_lora_link.h"

namespace fort {
struct AdaptiveLoRaHooks {
  bool (*authorized)() = nullptr;
  void (*reply)(int, const char *) = nullptr;
  // Each hook queues one core-1 command and sends the HTTP reply itself.
  void (*stack)(const adaptive::StackSettings &) = nullptr;
  void (*credential)(const adaptive::Credential &) = nullptr;
  void (*erase)() = nullptr;
};
constexpr size_t ADAPTIVE_CREDENTIAL_BODY_LIMIT = 6144; // a gateway file reaches the parser and is refused by role
void setupAdaptiveLoRaWeb(WebServer &, const AdaptiveLoRaHooks &);
void addAdaptiveLoRaJSON(JsonObject, const adaptive::AdaptiveStatus &, uint64_t lastHttpsSuccessMs);
} // namespace fort
