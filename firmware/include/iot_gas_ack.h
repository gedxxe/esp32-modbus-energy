// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <ArduinoJson.h>
#include "iot_gas_contract.h"

namespace fort { namespace iot {

enum class GasAckKind { Heartbeat, Live };

struct GasAck {
    uint32_t heartbeat = GAS_HEARTBEAT_DEFAULT, interval = GAS_LIVE_DEFAULT, until = 0;
};

inline bool decodeGasAck(const char *json, size_t size, int http, GasAckKind kind,
                         const Binding &binding, GasAck &out) {
    if (http != 200 || !size || !valid(binding) || !gasBinding(binding)) return false;
    JsonDocument reply;
    if (deserializeJson(reply, json, size) || !reply.is<JsonObject>()) return false;
    const bool heartbeat = kind == GasAckKind::Heartbeat;
    const char *type = reply["event_type"] | "";
    const char *device = reply["device_id"] | "";
    if (strcmp(type, heartbeat ? "heartbeat" : "live") || strcmp(device, binding.device))
        return false;
    const JsonVariantConst until = reply["live_until_utc"];
    if (!until.is<uint32_t>() && (!heartbeat || !until.isNull())) return false;
    const int64_t seconds = reply["heartbeat_interval_seconds"] | int64_t(GAS_HEARTBEAT_DEFAULT);
    const uint32_t interval = reply["live_interval_seconds"] | GAS_LIVE_DEFAULT;
    GasAck next;
    next.heartbeat = seconds < 10 ? 10 : seconds > 60 ? 60 : uint32_t(seconds);
    next.interval = interval >= 1 && interval <= 10 ? interval : GAS_LIVE_DEFAULT;
    next.until = until | 0UL;
    out = next;
    return true;
}

}} // namespace fort::iot
