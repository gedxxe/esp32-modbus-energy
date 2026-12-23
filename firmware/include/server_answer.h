// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <ArduinoJson.h>
#include <cstdio>

namespace fort { namespace iot {

// The `error` text of a website answer. Empty when the answer is empty, cut,
// not JSON, not an object, or has no such text. A proxy or a login page answers
// like that, so an empty text never confirms anything. The longest text the
// firmware compares has 23 characters; a longer one is cut and matches none.
inline void readErrorText(const char *body, size_t used, bool overflow, char (&out)[40]) {
    out[0] = 0;
    if (overflow || !used) return;
    JsonDocument doc;
    if (deserializeJson(doc, body, used) || !doc.is<JsonObject>()) return;
    snprintf(out, sizeof(out), "%s", doc["error"] | "");
}

}} // namespace fort::iot
