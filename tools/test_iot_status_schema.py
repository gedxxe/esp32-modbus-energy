#!/usr/bin/env python3
"""Pin /api/status.iot serialization fields across main.cpp extraction.

Structural regression only: the firmware compiler and runtime/browser tests
must independently verify ArduinoJson and endpoint behavior.
"""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parent.parent
EXPECTED = ("configured", "enabled", "localHeaderPresent", "clientRevision", "workerPulseAgeMs", "workerPulseSeen", "phase", "archiveReady", "cursorVerified", "accepted", "duplicates", "expiredLiveRetries", "trendSent", "trendDropped", "lastTrendUTC", "trendQueued", "trendBacklogOldestUTC", "trendBacklogDropped", "trendResent", "backfillCursorKnown", "backfillDaysBehind", "backfillRemainingDays", "backfillNearLimit", "backfillWindowExceeded", "failures", "lastHttp", "heartbeatAttempts", "heartbeatAccepted", "heartbeatFailures", "lastHeartbeatUTC", "heartbeatHttp", "heartbeatTransportError", "heartbeatTlsError", "heartbeatTlsFlags", "heartbeatError", "readingsBlocked", "heartbeatBlocked", "readingClockSafe", "rawClockSkewSeconds", "lastManualRequestedUTC", "lastManualServedUTC", "archiveError", "transportError", "socketErrno", "tlsError", "tlsFlags", "freeHeapBeforePost", "internalFreeBeforePost", "internalLargestBeforePost", "psramFreeBeforePost", "psramLargestBeforePost", "tlsAllocatorPsram", "probeAttempted", "probeHttp", "probeTransportError", "probeTlsError", "probeTlsFlags", "freeHeapBeforeProbe", "lastAcceptedUTC", "lastAckDay", "lastAckSlot", "recordsSetAside", "setAsideOldestDay", "error",)
source = (ROOT / "firmware/src/iot_status_web.cpp").read_text()
main = (ROOT / "firmware/src/main.cpp").read_text()
actual = tuple(re.findall(r'\biotState\["([^"]+)"\]\s*=', source))
LIVE_FIELDS = (
    "liveUntilUTC", "liveLeaseSeenUTC", "liveIntervalSeconds", "liveAttempts",
    "liveAccepted", "liveFailures", "liveLastHttp", "liveLastError",
    "lastLiveSentUTC", "lastLiveCapturedUTC", "lastLiveSampleAgeMs",
    "lastGasSampleQueuedUTC", "lastGasSampleAgeMs",
)
live_start = EXPECTED.index("trendResent") + 1
EXPECTED = EXPECTED[:live_start] + LIVE_FIELDS + EXPECTED[live_start:]
assert actual == EXPECTED + ("clockSkewSeconds", "clockSkewSeconds", "bindingProfile", "activeProfile"), (
    f"IoT status schema changed: expected {EXPECTED!r}, got {actual!r}"
)
assert 'iotState["liveDropped"].to<JsonObject>()' in source
assert tuple(re.findall(r'\bdropped\["([^"]+)"\]\s*=', source)) == ("stale", "noLease", "noSample", "sameSample")
assert 'iotState["liveLastError"]=jsonText(live.liveLastError)' in source
assert 'c["elfMatch"]=crash::elfMatchName(crashSummary.elfMatch)' in main
assert 'if(uplink.profileBlocked){' in source
iot_adapter = 'addIoTStatusJSON(d["iot"].to<JsonObject>(),uplink,millis())'
adaptive_adapter = 'addAdaptiveLoRaJSON(d["adaptiveLora"].to<JsonObject>(),s.adaptive,uplink.lastSuccessMs)'
assert main.count(iot_adapter) == main.count(adaptive_adapter) == 1
assert 'const iot::Status uplink=iot::readStatus();' in main[main.index('addLoRaJSON(d["lora"]'):main.index(adaptive_adapter)]
assert 'uint32_t(nowMs-uplink.workerPulseMs)' in source
assert 'uplink.lastAckDay?uplink.lastAckSlot:-1' in source
assert 'boundedWrite(data,size,requestStarted_,5000' in (
    ROOT / "firmware/src/bounded_web_server.cpp"
).read_text()
http = (ROOT / "firmware/src/bounded_web_server.cpp").read_text()
assert http.index("frame_.complete(received_)") < http.index("_parseRequest(buffered)")

# Post-PR#29 composition: main.cpp must preserve both independent JSON
# adapters. In particular the IRQ counters from the merged LoRa fix must not
# disappear when the IoT status serializer is moved out of main.cpp.
assert main.count('addLoRaJSON(d["lora"].to<JsonObject>())') == 1
assert main.index('addLoRaJSON(d["lora"].to<JsonObject>())') < main.index(adaptive_adapter) < main.index(iot_adapter)
lora_json = (ROOT / "firmware/src/lora_web.cpp").read_text()
lora_task = (ROOT / "firmware/src/lora_service.cpp").read_text()
for field in ("irqNotifications", "irqPinFallbacks"):
    assert f'd["{field}"]=v.{field}' in lora_json, f"Lost PR#29 LoRa field: {field}"
assert "vTaskNotifyGiveFromISR(target,&higherPriorityWoken)" in lora_task
assert "ulTaskNotifyTake(pdTRUE,0)" in lora_task

# Both LoRa scans use the tested rule for a record from the future, and a clock
# change drops the record that was chosen before.
assert main.count("iot::loraPick(from,day,uint8_t(i),") == main.count("if(pick==iot::LoraPick::Wait)") == 2
# Without a clock nothing is chosen, for power and gas alike.
assert "void selectAdaptiveDurable(){\n  if(!state.utc)return;" in main
assert "if(adaptiveSender.chosenUnderOtherClock(state.clockRevision))adaptiveSender.abandon();" in main
assert "adaptiveDurable.bytes,adaptiveDurable.length,adaptiveDurable.clockRevision)" in main

# Owner explicitly freezes the installed dependency versions.
platform = (ROOT / "firmware/platformio.ini").read_text()
requirements = (ROOT / "requirements-dev.txt").read_text()
assert "releases/download/55.03.311/platform-espressif32.zip" in platform
assert "pioarduino==6.1.19" in requirements
print(f"PASS: {len(EXPECTED)} IoT fields, clock skew field, two conditional profile fields, PR#29 LoRa ISR/JSON integration, bounded HTTP intake and writes, and pinned framework")
