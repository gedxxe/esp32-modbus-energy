// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "checkpoint_log.h"
#include "flow_meter.h"
#include "gas_live_status.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <cstdint>
namespace fort { namespace iot {
struct Status {
  bool configured=false,enabled=false,archiveReady=false,localHeaderPresent=false;
  bool cursorVerified=false; // the search for the HTTPS position has an answer
  uint32_t workerPulseMs=0; // monotonic loop liveness, copied via the one-slot status queue
  uint8_t clientRevision=4;
  uint8_t phase=0; // 0 disabled, 1 idle, 2 uploading, 3 retry, 4 blocked
  uint32_t accepted=0,duplicates=0,failures=0,lastAcceptedUTC=0,lastAckDay=0;
  uint64_t lastSuccessMs=0; // Authenticated website heartbeat or reading receipt
  uint64_t lastTransportSuccessMs=0,durableSinceMs=0;
  uint64_t lastDurableMs=0; // on this boot: last answer about a stored reading, or end of a clock hold
  bool durableWaiting=false;
  bool contactFailed=false,readingFailed=false;
  uint32_t expiredLiveRetries=0; // Ephemeral unacknowledged snapshots replaced after TTL
  uint32_t liveRejected=0; // live samples the website refused; dropped
  uint32_t unreadableDays=0,unreadableDay=0; // archive days skipped on this boot, bytes kept
  // Monotonic times of the next attempt, 0 or past when due; sampled every 5 s.
  uint64_t heartbeatRetryAtMs=0,readingRetryAtMs=0,liveRetryAtMs=0,trendRetryAtMs=0,localRetryAtMs=0;
  int32_t trendHttp=0,trendTransportError=0,trendTlsError=0;
  bool trendHeld=false; // many refusals in a row: trend records are kept, not retired
  uint32_t trendSent=0,trendDropped=0,lastTrendUTC=0; // Gas trend slots since boot
  // Store-and-forward ring: unacknowledged records in flash, the oldest one
  // still to be sent, records lost to overwrite or the 14-day limit since
  // boot, and backlog records acknowledged after a resend since boot.
  uint32_t trendQueued=0,trendBacklogOldestUTC=0,trendBacklogDropped=0,trendResent=0;
  GasLiveStatus gasLive{};
  // Warning only, independent of network availability and durable ACK writes.
  // cursorKnown=false means the distance cannot yet be calculated.
  uint32_t backfillDaysBehind=0,backfillRemainingDays=0;
  bool backfillCursorKnown=false,backfillNearLimit=false,backfillWindowExceeded=false;
  // Server presence and reading receipts are independent: heartbeat never
  // modifies accepted/duplicates, lastAcceptedUTC or the archive cursor.
  uint32_t heartbeatAttempts=0,heartbeatAccepted=0,heartbeatFailures=0,lastHeartbeatUTC=0;
  uint32_t lastManualRequestedUTC=0,lastManualServedUTC=0;
  int32_t heartbeatHttp=0,heartbeatTransportError=0,heartbeatTlsError=0,heartbeatTlsFlags=0;
  char heartbeatError[40]={};
  char archiveError[40]={};
  uint8_t lastAckSlot=0,recordsSetAside=0; // stored records the website refused, kept for a later offer
  uint32_t setAsideOldestDay=0; // 0: none
  int32_t httpStatus=0,transportError=0,socketErrno=0,tlsError=0,tlsFlags=0;
  uint32_t freeHeapBeforePost=0,freeHeapBeforeProbe=0;
  // Aggregate free heap is not the largest contiguous TLS allocation.
  uint32_t internalFreeBeforePost=0,internalLargestBeforePost=0;
  uint32_t tlsHeapSkips=0; // HTTPS attempts not started: too little internal heap for TLS
  uint32_t memoryFailures=0; // sessions that ran out of memory; serial only
  uint32_t psramFreeBeforePost=0,psramLargestBeforePost=0;
  bool tlsAllocatorPsram=false;
  bool probeAttempted=false;
  int32_t probeHttp=0,probeTransportError=0,probeTlsError=0,probeTlsFlags=0;
  char error[40]={};
  char bindingProfile[65]={}, activeProfile[65]={};
  bool profileBlocked=false;
  // Website time minus DS3231 time from the last accepted heartbeat (seconds).
  int32_t clockSkewSeconds=0;
  bool clockSkewKnown=false;
  bool readingsBlocked=false,heartbeatBlocked=false,readingClockSafe=false;
  int32_t rawClockSkewSeconds=0;
  bool rawClockSkewKnown=false; // measured under the clock revision below
  uint32_t clockSkewRevision=0;
};
struct FlowInput {
  flow_meter::Sample sample{};
  uint32_t capturedUTC=0,receivedAtMs=0,clockSampleMs=0,clockRevision=0,archiveRevision=0,queuedUTC=0;
  uint8_t alarms=0;
  bool active=false,sourceReady=false,archiveReady=false,samplePresent=false;
};
bool start(SemaphoreHandle_t filesystemMutex,bool filesystemMounted);
void update(const CaptureDay &active,const CaptureDay &previous,
            bool captureDurable,bool stationOnline,bool clockValid,uint32_t utc,
            uint32_t liveCapturedUTC,bool telemetryValid,double telemetryKWh,uint8_t profile,
            bool currentValid,double currentA,const FlowInput &flow);
Status readStatus();
TaskHandle_t uplinkTaskHandle(); // nullptr while no worker runs
// Alternating transports: true while Adaptive-LoRa owns the RAM this boot.
// The worker then starts no TLS at all and reports lora_transport_active.
void setSuspended(bool loraTransport);
uint32_t deviceFingerprint();
bool websiteHeaderPresent();
const char *compiledMeterProfile(); // nullptr for LoRa-only provisioning
// Website endpoint and private CA set over USB (for example an intranet
// server with its own root). Stored in NVS namespace "iotsite"; applied at
// the next boot. Returns "" when saved, otherwise a short error code. An
// empty CA keeps the public CA bundle; clearing restores the compiled URL.
constexpr size_t SITE_CA_MAX=2048;
const char *storeSiteOverride(const char *url,const char *caPem);
bool clearSiteOverride();
// One GET without bearer to the effective endpoint; result on the serial log.
void requestProbe();
} }
