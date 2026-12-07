// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// LittleFS adapter for the gas trend store-and-forward ring. Only the HTTPS
// worker on core 0 calls these functions; each call takes the shared
// filesystem lock with a bounded wait, like the hourly archive and ACK cursor.
#include "gas_trend_store.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace fort { namespace iot {

enum class TrendIo : uint8_t { Done, Exists, Empty, Busy, Failed };

// Counts the stored records. Busy and Failed can be retried later.
TrendIo trendArchiveBegin(SemaphoreHandle_t lock, uint32_t fingerprint);
// Done (stored), Exists (slot already stored), Empty (refused), Busy, Failed.
TrendIo trendArchiveCapture(const TrendPoint &point);
// Done (retire record written), Exists (already retired), Empty (no longer stored), Busy, Failed.
TrendIo trendArchiveRetire(uint32_t slot, bool accepted);
// Done with the oldest sendable record before `before`, Empty, Busy or Failed.
TrendIo trendArchiveNext(uint32_t now, uint32_t before, TrendPoint &out);
void trendArchiveAnswered(uint32_t slot);
TrendCounters trendArchiveCounters();

}} // namespace fort::iot
