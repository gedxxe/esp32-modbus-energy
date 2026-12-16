// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Core-0 owner of the SX1262 when the Adaptive-LoRa wire-v7 stack is selected.
// Core 1 owns NVS, archives and the delivery cursor and talks to this task only
// through the copies below.
#include "adaptive_lora_store.h"
#include "airtime_ledger.h"
#include "lora_app_payload.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace fort { namespace adaptive {

// Sent once by core 1 after it has read the stack record and credential.
struct BootConfig {
    uint32_t floor = 0;
    bool httpsFallback = false;
    uint8_t device[PROFILE_SIZE] = {};
    uint8_t record[BOUND_SIZE] = {};
    airtime_ledger::Record airtime;
    airtime_ledger::Restore airtimeRead = airtime_ledger::Restore::MISSING;
};

uint32_t requestedFloor();
// Core 1 only. The claimed record stays immutable until finishAirtimeWrite.
const airtime_ledger::Record *claimAirtimeWrite();
void finishAirtimeWrite(bool verified);
// Operator attestation from the dashboard: this Client radio has not
// transmitted during the last regional duty window. The radio worker clears
// the boot charge only if no frame was sent in this boot.
void requestAirtimeWaiver();
const char *schedulerPreset();

struct Offer {
    uint32_t id = 0;
    uint8_t length = 0;
    uint8_t bytes[lora_app::MAX_BYTES] = {};
};

struct Result {
    uint32_t id = 0;
    uint8_t outcome = 0;
};

enum LinkPhase : uint8_t {
    LINK_OFF = 0, LINK_CONFIG_ERROR = 1, LINK_RADIO_ERROR = 2, LINK_SEARCHING = 3, LINK_ONLINE = 4,
    LINK_STALE = 5
};
struct LinkView {
    bool started = false, startupFailed = false;
    uint8_t phase = LINK_OFF;
    char error[40] = {};
    int16_t radioCode = 0;
    uint16_t population = 0;
    uint32_t frame = 0, peerAgeMs = 0;
    float rssi = 0, snr = 0;
    bool peerSeen = false, metrics = false;
    uint8_t dataSf = 0, scheduleIssue = 0;
    uint32_t submitted = 0, accepted = 0, missing = 0, unknown = 0, notAdmitted = 0;
    uint32_t authDrops = 0, cryptoLate = 0, radioErrors = 0, logDropped = 0;
    uint32_t stackHighWater = 0;
    bool payloadPending = false, httpsHealthy = false, airtimeWaiting = false;
    // Duty budget: seconds until the next frame fits, saved wait checkpoints,
    // transmissions in this boot and whether an operator waiver was applied.
    uint32_t airtimeWaitS = 0, airtimeCheckpoints = 0, transmissions = 0;
    // Age of the last authenticated Gateway Beacon; UINT32_MAX before the first.
    uint32_t beaconAgeMs = UINT32_MAX;
    uint64_t lastBeaconMs = 0;
    bool airtimeLimited = false, airtimeWaived = false;
};

// Core-1 owned station state, copied to core 0 inside the regular Snapshot.
// Never carries key material.
struct AdaptiveStatus {
    uint8_t storedStack = STACK_V1, bootStack = STACK_V1, policy = TELEMETRY_WHEN_HTTPS_OFFLINE;
    uint16_t minutes = MIN_TELEMETRY_MINUTES;
    uint32_t stackGeneration = 0;
    bool stackCorrupt = false, active = false, credentialStored = false, credentialChanged = false;
    uint16_t network = 0, gateway = 0, node = 0;
    uint8_t clients = 0;
    uint32_t tag = 0;
    char credentialError[40] = {};
    uint8_t stream = 0, cursorIndex = 0, lastResult = 0, pendingKind = 0, pendingIndex = 0;
    bool floorPending = false, cursorKnown = false, pending = false, waiting = false, deliveryStopped = false;
    uint32_t cursorDay = 0, pendingDay = 0;
    uint32_t offered = 0, accepted = 0, retried = 0, droppedTelemetry = 0, telemetrySent = 0;
    uint64_t lastAcceptedMs = 0, durableSinceMs = 0;
    bool durableWaiting = false, wifiTurn = false;
    bool wifiCapable = false; // website header and a configured station network
    uint32_t skippedInvalid = 0, cursorWrites = 0, cursorWriteFailures = 0;
    char deliveryError[40] = {};
};

// Core 0 creates the status mailbox. Work queues are allocated only when selected.
bool initAdaptiveLoRa();
// Core 1 calls once at boot when Adaptive is selected and provisioned.
bool configureAdaptiveLoRa(const BootConfig &);
// Core 1: hand one offer to core 0. False while a previous offer is still queued.
bool offerAdaptive(const Offer &);
// Core 1: collect one outcome, if any.
bool takeAdaptiveResult(Result &);
// Core 0 loop publishes direct delivery readiness for the radio fallback.
void setAdaptiveHttpsHealthy(bool healthy);
LinkView readAdaptiveView();
TaskHandle_t adaptiveTaskHandle();
const char *upstreamCommit();

}} // namespace fort::adaptive
