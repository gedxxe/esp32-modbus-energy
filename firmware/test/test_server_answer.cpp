// SPDX-License-Identifier: GPL-3.0-only
// Needs the pinned ArduinoJson headers, which PlatformIO installs. Without them
// the program says SKIP: add their folder to the include path.
#include <stdio.h>
#if !__has_include(<ArduinoJson.h>)
int main() { puts("SKIP: server answer tests need ArduinoJson"); }
#else
#include "server_answer.h"
#include "iot_contract.h"
#include <assert.h>
#include <string>
using namespace fort::iot;

std::string text(const std::string &body, bool overflow = false) {
    char out[40];
    memset(out, 'x', sizeof(out)); // an earlier answer must not remain
    readErrorText(body.data(), body.size(), overflow, out);
    return out;
}
// The rule before the text was read once: parse again for every comparison.
bool parsedEquals(const std::string &body, const char *code) {
    if (body.empty()) return false;
    JsonDocument doc;
    if (deserializeJson(doc, body.data(), body.size()) || !doc.is<JsonObject>()) return false;
    return !strcmp(doc["error"] | "", code);
}
int main() {
    const char *const codes[] = {"INVALID_IOT_EVENT", "INVALID_INPUT", "DEVICE_UNAUTHORIZED", "DEVICE_BINDING_MISMATCH",
        "EVENT_CONFLICT", "BODY_TOO_LARGE", "INVALID_CONTENT_TYPE", "TREND_EXPIRED", "IOT_NOT_CONFIGURED",
        "IOT_GAS_NOT_READY", "IOT_GAS_TREND_NOT_READY"};
    const int status[] = {400, 401, 403, 409, 413, 415, 500, 503};
    const std::string unreadable[] = {"", "{", "<html><title>403</title></html>", "null", "[]", "\"INVALID_INPUT\"", "{}",
        "{\"error\":null}", "{\"error\":7}", "{\"error\":{\"code\":\"INVALID_INPUT\"}}", "{\"message\":\"INVALID_INPUT\"}"};
    for (const std::string &body : unreadable) {
        assert(text(body).empty());
        for (int http : status) assert(!confirmedIngestRejection(http, text(body).c_str()));
    }
    for (const char *code : codes) {
        const std::string body = std::string("{\"error\":\"") + code + "\",\"ok\":false}";
        assert(text(body) == code);
        assert(text(body, true).empty());
        for (size_t cut = 0; cut < body.size(); ++cut) assert(text(body.substr(0, cut)).empty());
        const std::string longer = std::string("{\"error\":\"") + code + "_" + std::string(60, 'A') + "\"}";
        assert(text(longer).size() == 39);
        for (const char *other : codes) {
            assert((text(body) == other) == parsedEquals(body, other));
            assert(text(longer) != other && !parsedEquals(longer, other));
        }
        for (int http : status)
            assert(confirmedIngestRejection(http, text(body).c_str()) == confirmedIngestRejection(http, code));
    }
    puts("Server answer tests passed");
}
#endif
