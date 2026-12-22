// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "FreeRTOS.h"
extern bool testLockBusy;
inline BaseType_t xSemaphoreTake(SemaphoreHandle_t, uint32_t) { return testLockBusy ? 0 : pdTRUE; }
inline BaseType_t xSemaphoreGive(SemaphoreHandle_t) { return pdTRUE; }
