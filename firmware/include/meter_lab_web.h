// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <ArduinoJson.h>
#include <WebServer.h>
#include "meter_lab.h"
namespace fort {
struct MeterLabHooks {
  bool (*authorize)()=nullptr;
  // The view stays locked until unlock(). Never send while holding it.
  const MeterLabSnapshot &(*lock)()=nullptr;
  void (*unlock)()=nullptr;
  bool (*admit)()=nullptr; // answers 503 itself when the heap is too low
  void (*send)(const JsonDocument &)=nullptr;
  void (*submit)(const MeterLabRequest &)=nullptr;
  void (*stop)(uint32_t)=nullptr;
};
void registerMeterLabWeb(WebServer &server,const MeterLabHooks &hooks);
}
