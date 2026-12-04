// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>

namespace fort { namespace iot {

enum class LiveDecision : uint8_t {
  NoLease, NoSample, Stale, SameSample, Backoff, Clock, Blocked, Interval, Selected, Payload,
  Offline, Profile, Count
};

struct GasLiveStatus {
  uint32_t liveUntilUTC=0,liveLeaseSeenUTC=0,liveIntervalSeconds=0;
  uint32_t liveAttempts=0,liveAccepted=0,liveFailures=0;
  uint32_t stale=0,noLease=0,noSample=0,sameSample=0;
  int32_t liveLastHttp=0;
  char liveLastError[40]={};
  uint32_t lastLiveSentUTC=0,lastLiveCapturedUTC=0,lastLiveSampleAgeMs=0;
  uint32_t lastGasSampleQueuedUTC=0,lastGasSampleReceivedMs=0;
};

// One decision per reason transition or distinct Modbus sample, rather than
// charging the same skipped work on every pass of the HTTPS worker.
struct LiveDecisionObservation {
  LiveDecision reason=LiveDecision::Count;
  uint32_t sampleMs=0;

  bool observe(GasLiveStatus &status,LiveDecision next,uint32_t receivedMs) {
    const bool changed=reason!=next;
    if(!changed&&sampleMs==receivedMs)return false;
    reason=next;
    sampleMs=receivedMs;
    switch(next){
      case LiveDecision::Stale: ++status.stale;break;
      case LiveDecision::NoLease: ++status.noLease;break;
      case LiveDecision::NoSample: ++status.noSample;break;
      case LiveDecision::SameSample: ++status.sameSample;break;
      default: break;
    }
    return changed;
  }
};

}} // namespace fort::iot
