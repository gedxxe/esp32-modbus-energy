// SPDX-License-Identifier: GPL-3.0-only
#include "iot_status_web.h"
#include "iot_uplink.h"
#include "json_text.h"

namespace fort {
void addIoTStatusJSON(JsonObject iotState,const iot::Status &uplink,uint32_t nowMs){
    iotState["configured"]=uplink.configured;iotState["enabled"]=uplink.enabled;
    iotState["localHeaderPresent"]=uplink.localHeaderPresent;
    iotState["clientRevision"]=uplink.clientRevision;
    iotState["workerPulseAgeMs"]=uplink.workerPulseMs?uint32_t(nowMs-uplink.workerPulseMs):0;
    iotState["workerPulseSeen"]=uplink.workerPulseMs!=0;
    iotState["phase"]=uplink.phase;iotState["archiveReady"]=uplink.archiveReady;
    iotState["cursorVerified"]=uplink.cursorVerified;
    iotState["accepted"]=uplink.accepted;iotState["duplicates"]=uplink.duplicates;
    iotState["expiredLiveRetries"]=uplink.expiredLiveRetries;
    iotState["trendSent"]=uplink.trendSent;
    iotState["trendDropped"]=uplink.trendDropped;
    iotState["lastTrendUTC"]=uplink.lastTrendUTC;
    iotState["trendQueued"]=uplink.trendQueued;
    iotState["trendBacklogOldestUTC"]=uplink.trendBacklogOldestUTC;
    iotState["trendBacklogDropped"]=uplink.trendBacklogDropped;
    iotState["trendResent"]=uplink.trendResent;
    const auto &live=uplink.gasLive;
    iotState["liveUntilUTC"]=live.liveUntilUTC;
    iotState["liveLeaseSeenUTC"]=live.liveLeaseSeenUTC;
    iotState["liveIntervalSeconds"]=live.liveIntervalSeconds;
    iotState["liveAttempts"]=live.liveAttempts;
    iotState["liveAccepted"]=live.liveAccepted;
    JsonObject dropped=iotState["liveDropped"].to<JsonObject>();
    dropped["stale"]=live.stale;
    dropped["noLease"]=live.noLease;
    dropped["noSample"]=live.noSample;
    dropped["sameSample"]=live.sameSample;
    iotState["liveFailures"]=live.liveFailures;
    iotState["liveLastHttp"]=live.liveLastHttp;
    iotState["liveLastError"]=jsonText(live.liveLastError);
    iotState["lastLiveSentUTC"]=live.lastLiveSentUTC;
    iotState["lastLiveCapturedUTC"]=live.lastLiveCapturedUTC;
    iotState["lastLiveSampleAgeMs"]=live.lastLiveSampleAgeMs;
    iotState["lastGasSampleQueuedUTC"]=live.lastGasSampleQueuedUTC;
    iotState["lastGasSampleAgeMs"]=live.lastGasSampleQueuedUTC?uint32_t(nowMs-live.lastGasSampleReceivedMs):0;
    iotState["backfillCursorKnown"]=uplink.backfillCursorKnown;
    iotState["backfillDaysBehind"]=uplink.backfillDaysBehind;
    iotState["backfillRemainingDays"]=uplink.backfillRemainingDays;
    iotState["backfillNearLimit"]=uplink.backfillNearLimit;
    iotState["backfillWindowExceeded"]=uplink.backfillWindowExceeded;
    iotState["failures"]=uplink.failures;iotState["lastHttp"]=uplink.httpStatus;
    iotState["heartbeatAttempts"]=uplink.heartbeatAttempts;
    iotState["heartbeatAccepted"]=uplink.heartbeatAccepted;
    iotState["heartbeatFailures"]=uplink.heartbeatFailures;
    iotState["lastHeartbeatUTC"]=uplink.lastHeartbeatUTC;
    iotState["heartbeatHttp"]=uplink.heartbeatHttp;
    iotState["heartbeatTransportError"]=uplink.heartbeatTransportError;
    iotState["heartbeatTlsError"]=uplink.heartbeatTlsError;
    iotState["heartbeatTlsFlags"]=uplink.heartbeatTlsFlags;
    iotState["heartbeatError"]=jsonText(uplink.heartbeatError);
    iotState["readingsBlocked"]=uplink.readingsBlocked;
    iotState["heartbeatBlocked"]=uplink.heartbeatBlocked;
    iotState["readingClockSafe"]=uplink.readingClockSafe;
    iotState["rawClockSkewSeconds"]=uplink.rawClockSkewSeconds;
  iotState["lastManualRequestedUTC"]=uplink.lastManualRequestedUTC;
  iotState["lastManualServedUTC"]=uplink.lastManualServedUTC;
    iotState["archiveError"]=jsonText(uplink.archiveError);
    iotState["transportError"]=uplink.transportError;
    iotState["socketErrno"]=uplink.socketErrno;
    iotState["tlsError"]=uplink.tlsError;iotState["tlsFlags"]=uplink.tlsFlags;
    iotState["freeHeapBeforePost"]=uplink.freeHeapBeforePost;
    iotState["internalFreeBeforePost"]=uplink.internalFreeBeforePost;
    iotState["internalLargestBeforePost"]=uplink.internalLargestBeforePost;
    iotState["psramFreeBeforePost"]=uplink.psramFreeBeforePost;
    iotState["psramLargestBeforePost"]=uplink.psramLargestBeforePost;
    iotState["tlsAllocatorPsram"]=uplink.tlsAllocatorPsram;
    iotState["probeAttempted"]=uplink.probeAttempted;
    iotState["probeHttp"]=uplink.probeHttp;
    iotState["probeTransportError"]=uplink.probeTransportError;
    iotState["probeTlsError"]=uplink.probeTlsError;iotState["probeTlsFlags"]=uplink.probeTlsFlags;
    iotState["freeHeapBeforeProbe"]=uplink.freeHeapBeforeProbe;
    iotState["lastAcceptedUTC"]=uplink.lastAcceptedUTC;
    iotState["lastAckDay"]=uplink.lastAckDay;
    iotState["lastAckSlot"]=uplink.lastAckDay?uplink.lastAckSlot:-1;
    iotState["recordsSetAside"]=uplink.recordsSetAside;
    iotState["setAsideOldestDay"]=uplink.setAsideOldestDay;
    iotState["error"]=jsonText(uplink.error);
    if(uplink.clockSkewKnown)iotState["clockSkewSeconds"]=uplink.clockSkewSeconds;
    else iotState["clockSkewSeconds"]=nullptr;
    if(uplink.profileBlocked){
      iotState["bindingProfile"]=jsonText(uplink.bindingProfile);
      iotState["activeProfile"]=jsonText(uplink.activeProfile);
    }

}
} // namespace fort
