// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "flow_hourly.h"
#include "pending_hours.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace fort { namespace flow_meter {

enum class HourlyRead : uint8_t { Absent, Ready, Busy, Corrupt };

// The archive owns no mutable state. All access shares the main LittleFS lock.
HourlyRead readHourlyDay(SemaphoreHandle_t lock, uint32_t day, HourlyDay &out);
bool recoverHourlyArchive(SemaphoreHandle_t lock, uint32_t *latestHour = nullptr);
HourlySave saveHourlyRecord(SemaphoreHandle_t lock, uint32_t hour, const HourlyRecord &record);

struct HourlyHistory {
    uint32_t end = 0;
    double consumption[HISTORY_HOURS]{};
    uint64_t present = 0;
};

bool loadHourlyHistory(SemaphoreHandle_t lock, uint32_t end, double modulus, HourlyHistory &out);

}} // namespace fort::flow_meter
