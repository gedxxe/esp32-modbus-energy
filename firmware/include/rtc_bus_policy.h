// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <stdint.h>

namespace fort {
enum class RtcBusOutcome : uint8_t { Ok, Nack, ReadFailed, BusUnavailable };

inline const char *rtcBusOutcomeName(RtcBusOutcome outcome) {
  switch (outcome) {
    case RtcBusOutcome::Nack: return "nack";
    case RtcBusOutcome::ReadFailed: return "read_failed";
    case RtcBusOutcome::BusUnavailable: return "bus_unavailable";
    case RtcBusOutcome::Ok: return "ok";
  }
  return "not_checked";
}

struct RtcBusPolicy {
  RtcBusOutcome lastOutcome = RtcBusOutcome::Ok;
  uint32_t consecutiveFailures = 0;
  uint32_t probes = 0;
  uint32_t nextProbeMs = 0;

  uint32_t nextProbeInMs(uint32_t nowMs) const {
    // The deadline is always within half a millis cycle of the last probe.
    const uint32_t remaining = nextProbeMs - nowMs;
    return consecutiveFailures && remaining < (UINT32_C(1) << 31) ? remaining : 0;
  }

  bool probeDue(uint32_t nowMs) const { return nextProbeInMs(nowMs) == 0; }

  bool record(uint32_t nowMs, RtcBusOutcome outcome) {
    const bool logTransition = outcome != lastOutcome;
    lastOutcome = outcome;
    ++probes;
    if (outcome == RtcBusOutcome::Ok) {
      consecutiveFailures = 0;
      nextProbeMs = nowMs;
    } else {
      if (consecutiveFailures < UINT32_MAX) ++consecutiveFailures;
      const uint32_t delayMs = consecutiveFailures <= 6
          ? UINT32_C(5000) << (consecutiveFailures - 1) : UINT32_C(300000);
      nextProbeMs = nowMs + delayMs;
    }
    return logTransition;
  }
};
} // namespace fort
