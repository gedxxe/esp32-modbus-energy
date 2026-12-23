// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <Arduino.h>
inline int64_t esp_timer_get_time() { return int64_t(testMicros); }
