// SPDX-License-Identifier: GPL-3.0-only
// What the uploader does with every kind of website answer: one row per branch.
// The program compiles the real iot_uplink.cpp against uplink_stub/ and plays
// one scripted HTTP answer per row, so the rows describe the firmware itself.
//
// Needs the pinned ArduinoJson headers. It also stops at a private credential
// header, so that no real identity ends up in a test program.
#include <stdio.h>
#if !__has_include(<ArduinoJson.h>)
int main() { puts("SKIP: uplink answer tests need ArduinoJson"); }
#elif __has_include("../include/iot_credentials.local.h")
int main() { puts("SKIP: uplink answer tests do not run with a private credential header"); }
#else
#include "../src/iot_uplink.cpp"
#include <string>
#ifdef _WIN32
#include <direct.h>
#include <fcntl.h>
#endif

uint64_t testMicros = 0;
bool testLockBusy = false;
std::string testMount = "tmp/uplink_answers";

using namespace fort;
using namespace fort::iot;

// ---------------------------------------------------------------- the server
struct Answer {
    int http = 0;            // status of a complete answer
    std::string body;        // $ID stands for the event ID of the request
    const char *retryAfter = nullptr;
    esp_err_t transport = ESP_OK;
    int tls = 0, flags = 0;
    int headerStatus = 0;    // status of an answer whose transfer then failed
    bool admitted = true, client = true;
} answer;
unsigned requests = 0;
std::string during; // status text while the request runs
constexpr int ERRNO = 113;
struct TestHttpClient { esp_http_client_config_t config; std::string json; } httpClient;

esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *config) {
    httpClient.config = *config;
    return answer.client ? &httpClient : nullptr;
}
esp_err_t esp_http_client_set_header(esp_http_client_handle_t, const char *, const char *) { return ESP_OK; }
esp_err_t esp_http_client_set_post_field(esp_http_client_handle_t c, const char *data, int size) {
    c->json.assign(data, size_t(size));
    return ESP_OK;
}
esp_err_t esp_http_client_perform(esp_http_client_handle_t c) {
    ++requests;
    during = status.error;
    esp_http_client_event_t event{};
    event.user_data = c->config.user_data;
    if (answer.retryAfter) {
        std::string key = "Retry-After", value = answer.retryAfter;
        event.event_id = HTTP_EVENT_ON_HEADER;
        event.header_key = &key[0];
        event.header_value = &value[0];
        c->config.event_handler(&event);
    }
    std::string body = answer.body;
    const size_t mark = body.find("$ID"), id = c->json.find("\"event_id\":\"");
    if (mark != std::string::npos && id != std::string::npos)
        body.replace(mark, 3, c->json.substr(id + 12, c->json.find('"', id + 12) - id - 12));
    if (!body.empty()) {
        event.event_id = HTTP_EVENT_ON_DATA;
        event.data = &body[0];
        event.data_len = int(body.size());
        c->config.event_handler(&event);
    }
    return answer.transport;
}
int esp_http_client_get_status_code(esp_http_client_handle_t) { return answer.transport == ESP_OK ? answer.http : answer.headerStatus; }
int esp_http_client_get_errno(esp_http_client_handle_t) { return ERRNO; }
esp_err_t esp_http_client_get_and_clear_last_tls_error(esp_http_client_handle_t, int *error, int *flags) {
    *error = answer.tls;
    *flags = answer.flags;
    return ESP_OK;
}
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t) { return ESP_OK; }

namespace fort { namespace heap {
bool enterTls(bool) { return answer.admitted; }
void leaveTls() {}
bool rescueMode(bool) { return false; }
}
namespace flow_meter {
FileRead readHourlyDay(SemaphoreHandle_t, uint32_t, HourlyDay &) { return FileRead::Absent; }
}
namespace iot {
TrendIo trendArchiveBegin(SemaphoreHandle_t, uint32_t) { return TrendIo::Done; }
TrendIo trendArchiveCapture(const TrendPoint &) { return TrendIo::Done; }
TrendIo trendArchiveRetire(uint32_t, bool) { return TrendIo::Done; }
TrendIo trendArchiveNext(uint32_t, uint32_t, TrendPoint &) { return TrendIo::Empty; }
void trendArchiveAnswered(uint32_t) {}
TrendCounters trendArchiveCounters() { return TrendCounters{}; }
}}

// ------------------------------------------------------------------- effects
enum Effect : unsigned {
    HB_RETRY = 1,       // heartbeat failure counted, next one after its backoff
    HB_SOON = 2,        // heartbeat again after the first step, no failure counted
    HB_HELD = 4,        // heartbeat refused, next one after 15 minutes
    RD_RETRY = 8,       // reading failure counted, next one after its backoff
    RD_HELD = 16,       // stored records refused, next one after 15 minutes
    RD_FAILED = 32,     // the reading path counts as failed
    AUTH = 64,          // readings pause until the next accepted heartbeat
    CONTACT = 128,      // the website contact counts as failed
    ALL_WAIT = 256,     // rate limit for all requests
    DEFERRED = 512,     // short local wait, nothing was sent
    MEMORY = 1024,      // longer local wait, no failure counted
    LEASE_END = 2048,   // live gas samples stop
    DROPPED = 4096      // a live sample is given up
};
constexpr uint32_t LEASE = 4000000000UL;
constexpr uint64_t NOW = 10000;
unsigned failed = 0;
#define CHECK(x) do { if (!(x)) { ++failed; printf("FAIL %s line %d: %s\n", rowName.c_str(), __LINE__, #x); } } while (0)
std::string rowName;

void reset(bool gas) {
    testMicros = NOW * 1000;
    status = Status{};
    status.enabled = true;
    snprintf(binding.device, sizeof(binding.device), "%s", "station-01");
    snprintf(binding.meter, sizeof(binding.meter), "%s", "meter-01");
    snprintf(binding.profile, sizeof(binding.profile), "%s", gas ? flow_meter::PROFILE_KEY : "fort");
    readingRetry = heartbeatRetry = RetryState{};
    durableRefusal = heartbeatRefusal = Refusal{};
    serverRateLimitUntil = localRetryAt = 0;
    readingAuthPaused = false;
    lastHeartbeatAttempt = 1234;
    gasLiveUntil = LEASE;
    ack = Cursor{};
    mounted = true;
    snprintf(answerError, sizeof(answerError), "%s", "TEXT_OF_AN_EARLIER_ANSWER");
    testLockBusy = false;
    requests = 0;
}
// Every trace that an answer can leave, seen from the state after reset().
unsigned effects(uint32_t retryMs) {
    unsigned e = 0;
    if (heartbeatRetry.failures) { e |= HB_RETRY; CHECK(heartbeatRetry.failures == 1 && heartbeatRetry.at == NOW + retryMs); }
    else if (heartbeatRetry.at) { e |= HB_SOON; CHECK(heartbeatRetry.at == NOW + 5000 && !lastHeartbeatAttempt); }
    if (heartbeatRefusal.held) { e |= HB_HELD; CHECK(heartbeatRefusal.at == NOW + 900000); }
    if (readingRetry.failures) { e |= RD_RETRY; CHECK(readingRetry.failures == 1 && readingRetry.at == NOW + retryMs); }
    if (durableRefusal.held) { e |= RD_HELD; CHECK(durableRefusal.at == NOW + 900000); }
    if (status.readingFailed) e |= RD_FAILED;
    if (readingAuthPaused) e |= AUTH;
    if (status.contactFailed) e |= CONTACT;
    if (serverRateLimitUntil) { e |= ALL_WAIT; CHECK(serverRateLimitUntil == NOW + retryMs); }
    if (status.memoryFailures) { e |= MEMORY; CHECK(status.memoryFailures == 1 && localRetryAt == NOW + 30000); }
    else if (localRetryAt) { e |= DEFERRED; CHECK(localRetryAt == NOW + 2000); }
    if (!gasLiveUntil) e |= LEASE_END;
    if (status.liveRejected) { e |= DROPPED; CHECK(status.liveRejected == 1); }
    CHECK(status.heartbeatBlocked == heartbeatRefusal.held && status.readingsBlocked == durableRefusal.held);
    CHECK(status.failures == (e & RD_RETRY ? 1u : 0u));
    return e;
}
std::string error(const char *text) { return text ? std::string("{\"error\":\"") + text + "\"}" : std::string(); }
void play(const Answer &next) { answer = next; }

// One row: an answer, then the text, the phase and the effects.
struct Row {
    int http;
    const char *text;       // `error` of the answer, nullptr: no readable text
    esp_err_t transport;
    int tls, flags;
    const char *reason;
    uint8_t phase;
    unsigned effect;
    const char *retryAfter;
    uint32_t retryMs;       // wait of the first failure
};
#define HTTP(code, text) code, text, ESP_OK, 0, 0
#define FAILS(error, tls, flags) 0, nullptr, error, tls, flags
#define FIRST nullptr, 5000

// The causes that /api/status shows next to the text.
void causes(const Row &r) {
    CHECK(status.transportError == r.transport && status.tlsError == r.tls && status.tlsFlags == r.flags);
    CHECK(status.socketErrno == (r.transport == ESP_OK ? 0 : ERRNO));
}
Answer toAnswer(const Row &r) {
    Answer a;
    a.http = r.http;
    a.body = error(r.text);
    a.retryAfter = r.retryAfter;
    a.transport = r.transport;
    a.tls = r.tls;
    a.flags = r.flags;
    return a;
}
std::string name(const char *stream, const Row &r) {
    char out[200];
    snprintf(out, sizeof(out), "%s http=%d text=%s transport=%d tls=%d flags=%d", stream, r.http, r.text ? r.text : "-",
             int(r.transport), r.tls, r.flags);
    return out;
}

// ---------------------------------------------------------------- heartbeats
constexpr unsigned HB_FAIL = HB_RETRY | CONTACT;
const Row HEARTBEAT[] = {
    // 200 that is not the authenticated heartbeat: a portal or a proxy
    {HTTP(200, nullptr), "heartbeat_ack_mismatch", 3, HB_FAIL, FIRST},
    // confirmed refusals
    {HTTP(400, "INVALID_IOT_EVENT"), "heartbeat_binding_or_payload_invalid", 4, HB_HELD | CONTACT, FIRST},
    {HTTP(400, "INVALID_INPUT"), "heartbeat_binding_or_payload_invalid", 4, HB_HELD | CONTACT, FIRST},
    {HTTP(409, "EVENT_CONFLICT"), "heartbeat_binding_or_payload_invalid", 4, HB_HELD | CONTACT, FIRST},
    {HTTP(413, "BODY_TOO_LARGE"), "heartbeat_binding_or_payload_invalid", 4, HB_HELD | CONTACT, FIRST},
    {HTTP(415, "INVALID_CONTENT_TYPE"), "heartbeat_content_type_invalid", 4, HB_HELD | CONTACT, FIRST},
    {HTTP(401, "DEVICE_UNAUTHORIZED"), "heartbeat_device_unauthorized", 3, HB_FAIL | AUTH, FIRST},
    {HTTP(403, "DEVICE_BINDING_MISMATCH"), "heartbeat_binding_mismatch", 3, HB_FAIL | AUTH, FIRST},
    // the same codes from something else than the website
    {HTTP(400, nullptr), "heartbeat_unverified_http_error", 3, HB_FAIL, FIRST},
    {HTTP(409, nullptr), "heartbeat_unverified_http_error", 3, HB_FAIL, FIRST},
    {HTTP(413, nullptr), "heartbeat_unverified_http_error", 3, HB_FAIL, FIRST},
    {HTTP(415, nullptr), "heartbeat_unverified_http_error", 3, HB_FAIL, FIRST},
    {HTTP(400, "EVENT_CONFLICT"), "heartbeat_unverified_http_error", 3, HB_FAIL, FIRST}, // text of another code
    {HTTP(401, nullptr), "heartbeat_401_upstream_protection", 3, HB_FAIL, FIRST},
    {HTTP(403, nullptr), "heartbeat_403_upstream_protection", 3, HB_FAIL, FIRST},
    // redirects and a missing endpoint
    {HTTP(301, nullptr), "heartbeat_redirect_blocked", 3, HB_FAIL, FIRST},
    {HTTP(302, nullptr), "heartbeat_redirect_blocked", 3, HB_FAIL, FIRST},
    {HTTP(303, nullptr), "heartbeat_redirect_blocked", 3, HB_FAIL, FIRST},
    {HTTP(307, nullptr), "heartbeat_redirect_blocked", 3, HB_FAIL, FIRST},
    {HTTP(308, nullptr), "heartbeat_redirect_blocked", 3, HB_FAIL, FIRST},
    {HTTP(404, nullptr), "heartbeat_endpoint_not_found", 3, HB_FAIL, FIRST},
    // website not ready, or something else is wrong there
    {HTTP(503, "IOT_NOT_CONFIGURED"), "heartbeat_cloud_disabled", 3, HB_FAIL, FIRST},
    {HTTP(503, nullptr), "heartbeat_http_server_error", 3, HB_FAIL, FIRST},
    {HTTP(500, nullptr), "heartbeat_http_server_error", 3, HB_FAIL, FIRST},
    {HTTP(500, "IOT_NOT_CONFIGURED"), "heartbeat_http_server_error", 3, HB_FAIL, FIRST}, // only 503 says this
    {HTTP(201, nullptr), "heartbeat_unexpected_http_status", 3, HB_FAIL, FIRST},
    {HTTP(204, nullptr), "heartbeat_unexpected_http_status", 3, HB_FAIL, FIRST},
    {HTTP(418, nullptr), "heartbeat_unexpected_http_status", 3, HB_FAIL, FIRST},
    // no answer
    {FAILS(ESP_FAIL, 0x2700, 4), "heartbeat_tls_certificate_rejected", 3, HB_FAIL, FIRST},
    {FAILS(ESP_FAIL, 0x7F00, 4), "heartbeat_tls_certificate_rejected", 3, HB_FAIL, FIRST},
    {FAILS(ESP_FAIL, 0x7280, 0), "heartbeat_tls_handshake_failed", 3, HB_FAIL, FIRST},
    {FAILS(ESP_FAIL, 0, 0), "heartbeat_transport_failed", 3, HB_FAIL, FIRST},
    {FAILS(ESP_OK, 0, 0), "heartbeat_no_response", 3, HB_FAIL, FIRST},
    // memory ran out during the session
    {FAILS(ESP_FAIL, 0x7F00, 0), "heartbeat_tls_out_of_memory", 3, MEMORY, FIRST},
    {FAILS(ESP_FAIL, -0x7F00, 0), "heartbeat_tls_out_of_memory", 3, MEMORY, FIRST},
    {FAILS(ESP_ERR_NO_MEM, 0, 0), "heartbeat_http_no_memory", 3, MEMORY, FIRST},
    {FAILS(ESP_ERR_NO_MEM, 0x7280, 0), "heartbeat_tls_handshake_failed", 3, MEMORY, FIRST},
};
const Row HEARTBEAT_POWER[] = {
    {HTTP(503, "IOT_GAS_NOT_READY"), "heartbeat_http_server_error", 3, HB_FAIL, FIRST},
    {HTTP(429, nullptr), "heartbeat_rate_limited", 3, HB_FAIL | ALL_WAIT, FIRST},
    {HTTP(429, nullptr), "heartbeat_rate_limited", 3, HB_FAIL | ALL_WAIT, "60", 60000},
    {HTTP(429, nullptr), "heartbeat_rate_limited", 3, HB_FAIL | ALL_WAIT, "99999", 900000},
};
const Row HEARTBEAT_GAS[] = {
    {HTTP(503, "IOT_GAS_NOT_READY"), "gas_website_setup_required", 3, HB_FAIL, FIRST},
    {HTTP(429, nullptr), "heartbeat_rate_limited", 3, HB_FAIL | ALL_WAIT | LEASE_END, FIRST},
    {HTTP(429, nullptr), "heartbeat_rate_limited", 3, HB_FAIL | ALL_WAIT | LEASE_END, "60", 60000},
};
void heartbeatRow(const Row &r, bool gas) {
    rowName = name(gas ? "heartbeat gas" : "heartbeat power", r);
    reset(gas);
    play(toAnswer(r));
    CHECK(!transmitHeartbeat(1766448000));
    CHECK(requests == 1 && status.heartbeatAttempts == 1);
    CHECK(effects(r.retryMs) == r.effect);
    CHECK(!strcmp(status.error, r.reason) && !strcmp(status.heartbeatError, r.reason));
    CHECK(status.phase == r.phase && status.heartbeatHttp == r.http && status.httpStatus == r.http);
    causes(r);
    CHECK(status.heartbeatTransportError == r.transport && status.heartbeatTlsError == r.tls && status.heartbeatTlsFlags == r.flags);
    CHECK(during == "heartbeat_uploading" && lastHeartbeatAttempt == NOW && lastSend == NOW);
    CHECK(status.heartbeatFailures == (r.effect & CONTACT ? 1u : 0u));
    CHECK(!status.heartbeatAccepted && !status.lastSuccessMs);
}
void heartbeats() {
    for (bool gas : {false, true}) {
        for (const Row &r : HEARTBEAT) heartbeatRow(r, gas);
        // Not sent: a local wait or an identity that cannot be sent.
        for (bool admitted : {false, true}) {
            rowName = "heartbeat deferred";
            reset(gas);
            Answer a;
            a.admitted = admitted;
            a.client = false;
            play(a);
            CHECK(!transmitHeartbeat(1766448000) && !requests);
            CHECK(effects(0) == DEFERRED && status.phase == 3 && !strcmp(status.error, "local_memory_wait"));
            CHECK(!status.heartbeatError[0] && !status.heartbeatAttempts && lastHeartbeatAttempt == 1234);
        }
        // Accepted: everything that an earlier failure left behind is cleared.
        rowName = "heartbeat accepted";
        for (bool storage : {false, true}) {
            reset(gas);
            mounted = storage;
            heartbeatRetry.failed(0, 0, 0);
            heartbeatRefusal.refused(0);
            status.heartbeatBlocked = status.contactFailed = readingAuthPaused = true;
            snprintf(status.heartbeatError, sizeof(status.heartbeatError), "x");
            Answer a;
            a.http = 200;
            a.body = "{\"event_type\":\"heartbeat\",\"device_id\":\"station-01\",\"live_until_utc\":4000000001}";
            play(a);
            CHECK(transmitHeartbeat(1766448000) && requests == 1);
            CHECK(effects(0) == 0 && !status.heartbeatError[0] && status.phase == 1 && status.httpStatus == 200);
            CHECK(!strcmp(status.error, storage ? "heartbeat_accepted" : "heartbeat_accepted_storage_unavailable"));
            CHECK(status.heartbeatAccepted == 1 && status.lastSuccessMs == NOW && status.lastTransportSuccessMs == NOW && status.lastHeartbeatUTC == 1766448000);
            CHECK(gasLiveUntil == (gas ? 4000000001UL : LEASE));
        }
        // 200 for another station, of another kind, and cut off.
        for (const std::string &body : {std::string("{\"event_type\":\"heartbeat\",\"device_id\":\"station-02\"}"),
                                        std::string("{\"event_type\":\"live\",\"device_id\":\"station-01\"}"),
                                        std::string("<html></html>"), std::string(RESPONSE_BODY_BYTES + 10, ' ')}) {
            rowName = "heartbeat 200 " + body.substr(0, 60);
            reset(gas);
            Answer a;
            a.http = 200;
            a.body = body;
            play(a);
            CHECK(!transmitHeartbeat(1766448000) && effects(5000) == HB_FAIL && !strcmp(status.error, "heartbeat_ack_mismatch"));
        }
    }
    for (const Row &r : HEARTBEAT_POWER) heartbeatRow(r, false);
    for (const Row &r : HEARTBEAT_GAS) heartbeatRow(r, true);
    rowName = "heartbeat without identity";
    reset(false);
    binding.device[0] = 0;
    CHECK(!transmitHeartbeat(1766448000) && !requests);
    CHECK(effects(0) == HB_HELD && status.phase == 4);
    CHECK(!strcmp(status.error, "heartbeat_payload_invalid") && !strcmp(status.heartbeatError, "heartbeat_payload_invalid"));
}

// ------------------------------------------------------------------ readings
constexpr unsigned RD_FAIL = RD_RETRY | RD_FAILED;
constexpr unsigned RD_AUTH = RD_FAIL | AUTH | HB_SOON;
const Row READING[] = { // the same for stored records and live samples
    {HTTP(401, "DEVICE_UNAUTHORIZED"), "cloud_device_unauthorized", 3, RD_AUTH, FIRST},
    {HTTP(403, "DEVICE_BINDING_MISMATCH"), "cloud_binding_mismatch", 3, RD_AUTH, FIRST},
    {HTTP(400, nullptr), "unverified_http_error", 3, RD_FAIL, FIRST},
    {HTTP(409, nullptr), "unverified_http_error", 3, RD_FAIL, FIRST},
    {HTTP(413, nullptr), "unverified_http_error", 3, RD_FAIL, FIRST},
    {HTTP(415, nullptr), "unverified_http_error", 3, RD_FAIL, FIRST},
    {HTTP(400, "EVENT_CONFLICT"), "unverified_http_error", 3, RD_FAIL, FIRST},
    {HTTP(401, nullptr), "http_401_upstream_protection", 3, RD_FAIL, FIRST},
    {HTTP(403, nullptr), "http_403_upstream_protection", 3, RD_FAIL, FIRST},
    {HTTP(301, nullptr), "endpoint_redirect_blocked", 3, RD_FAIL, FIRST},
    {HTTP(302, nullptr), "endpoint_redirect_blocked", 3, RD_FAIL, FIRST},
    {HTTP(303, nullptr), "endpoint_redirect_blocked", 3, RD_FAIL, FIRST},
    {HTTP(307, nullptr), "endpoint_redirect_blocked", 3, RD_FAIL, FIRST},
    {HTTP(308, nullptr), "endpoint_redirect_blocked", 3, RD_FAIL, FIRST},
    {HTTP(404, nullptr), "endpoint_not_found", 3, RD_FAIL, FIRST},
    {HTTP(503, "IOT_NOT_CONFIGURED"), "cloud_iot_disabled", 3, RD_FAIL, FIRST},
    {HTTP(503, nullptr), "http_server_error", 3, RD_FAIL, FIRST},
    {HTTP(500, nullptr), "http_server_error", 3, RD_FAIL, FIRST},
    {HTTP(500, "IOT_NOT_CONFIGURED"), "http_server_error", 3, RD_FAIL, FIRST},
    {HTTP(204, nullptr), "http_unexpected_status", 3, RD_FAIL, FIRST},
    {HTTP(418, nullptr), "http_unexpected_status", 3, RD_FAIL, FIRST},
    {FAILS(ESP_FAIL, 0x2700, 4), "tls_certificate_rejected", 3, RD_FAIL, FIRST},
    {FAILS(ESP_FAIL, 0x7F00, 4), "tls_certificate_rejected", 3, RD_FAIL, FIRST},
    {FAILS(ESP_FAIL, 0x7280, 0), "tls_handshake_failed", 3, RD_FAIL, FIRST},
    {FAILS(ESP_FAIL, 0, 0), "http_transport_failed", 3, RD_FAIL, FIRST},
    {FAILS(ESP_OK, 0, 0), "http_no_response", 3, RD_FAIL, FIRST},
    {FAILS(ESP_FAIL, 0x7F00, 0), "tls_out_of_memory", 3, MEMORY, FIRST},
    {FAILS(ESP_ERR_NO_MEM, 0, 0), "http_no_memory", 3, MEMORY, FIRST},
    {FAILS(ESP_ERR_NO_MEM, 0x7280, 0), "http_no_memory", 3, MEMORY, FIRST}, // the heartbeat names the handshake
};
const Row READING_POWER[] = {
    {HTTP(503, "IOT_GAS_NOT_READY"), "http_server_error", 3, RD_FAIL, FIRST},
    {HTTP(429, nullptr), "http_rate_limited", 3, RD_FAIL | ALL_WAIT, FIRST},
    {HTTP(429, nullptr), "http_rate_limited", 3, RD_FAIL | ALL_WAIT, "60", 60000},
};
const Row READING_GAS[] = {
    {HTTP(503, "IOT_GAS_NOT_READY"), "gas_website_setup_required", 3, RD_FAIL, FIRST},
    {HTTP(429, nullptr), "http_rate_limited", 3, RD_FAIL | ALL_WAIT | LEASE_END, FIRST},
    {HTTP(429, nullptr), "http_rate_limited", 3, RD_FAIL | ALL_WAIT | LEASE_END, "60", 60000},
};
const Row STORED_REFUSED[] = { // stays first in its stream
    {HTTP(400, "INVALID_IOT_EVENT"), "review_binding_or_payload", 4, RD_HELD | RD_FAILED, FIRST},
    {HTTP(400, "INVALID_INPUT"), "review_binding_or_payload", 4, RD_HELD | RD_FAILED, FIRST},
    {HTTP(409, "EVENT_CONFLICT"), "event_id_conflict", 4, RD_HELD | RD_FAILED, FIRST},
    {HTTP(413, "BODY_TOO_LARGE"), "review_binding_or_payload", 4, RD_HELD | RD_FAILED, FIRST},
    {HTTP(415, "INVALID_CONTENT_TYPE"), "invalid_content_type", 4, RD_HELD | RD_FAILED, FIRST},
};
const Row LIVE_REFUSED[] = { // given up
    {HTTP(400, "INVALID_IOT_EVENT"), "live_sample_refused", 3, DROPPED, FIRST},
    {HTTP(400, "INVALID_INPUT"), "live_sample_refused", 3, DROPPED, FIRST},
    {HTTP(409, "EVENT_CONFLICT"), "live_sample_refused", 3, DROPPED, FIRST},
    {HTTP(413, "BODY_TOO_LARGE"), "live_sample_refused", 3, DROPPED, FIRST},
    {HTTP(415, "INVALID_CONTENT_TYPE"), "live_sample_refused", 3, DROPPED, FIRST},
};
enum Kind { STORED, LIVE, WATCHED }; // WATCHED: a live gas sample while somebody looks
const char *const KIND[] = {"stored", "live", "watched"};
Event reading() {
    Event e;
    snprintf(e.id, sizeof(e.id), "event-1");
    e.size = size_t(snprintf(e.json, sizeof(e.json), "{\"event_id\":\"%s\"}", e.id));
    e.day = 20700;
    e.index = 3;
    return e;
}
Sent send(Kind kind) { return transmit(reading(), kind == STORED, kind == WATCHED); }
void readingRow(const Row &r, Kind kind, bool gas) {
    rowName = name(KIND[kind], r) + (gas ? " gas" : " power");
    reset(gas);
    play(toAnswer(r));
    CHECK(send(kind) == (r.effect & DROPPED ? Sent::Refused : Sent::Failed));
    CHECK(requests == 1 && effects(r.retryMs) == r.effect && !strcmp(status.error, r.reason));
    CHECK(status.phase == r.phase && status.httpStatus == r.http);
    causes(r);
    CHECK(during == "uploading" && lastSend == NOW);
    CHECK(!ack.day && !status.accepted && !status.duplicates && !status.lastSuccessMs);
}
void readings() {
    for (bool gas : {false, true}) for (Kind kind : {STORED, LIVE, WATCHED}) {
        if (kind == WATCHED && !gas) continue;
        for (const Row &r : READING) readingRow(r, kind, gas);
        if (gas) for (const Row &r : READING_GAS) readingRow(r, kind, gas);
        else for (const Row &r : READING_POWER) readingRow(r, kind, gas);
        if (kind == STORED) for (const Row &r : STORED_REFUSED) readingRow(r, kind, gas);
        else for (const Row &r : LIVE_REFUSED) readingRow(r, kind, gas);

        for (bool admitted : {false, true}) {
            rowName = std::string(KIND[kind]) + " deferred";
            reset(gas);
            Answer a;
            a.admitted = admitted;
            a.client = false;
            play(a);
            CHECK(send(kind) == Sent::Deferred && !requests && effects(0) == DEFERRED);
            CHECK(status.phase == 3 && !strcmp(status.error, "local_memory_wait"));
        }
        for (int http : {200, 201}) {
            const std::string own = kind == WATCHED ? "{\"event_type\":\"live\",\"device_id\":\"station-01\",\"live_until_utc\":4000000001}"
                                                    : "{\"event_id\":\"$ID\"}";
            for (const std::string &body : {std::string(), std::string("{\"event_id\":\"another\"}"), std::string("<html></html>"),
                                            std::string(RESPONSE_BODY_BYTES + 10, ' '), kind == WATCHED ? std::string("{\"event_id\":\"$ID\"}") : std::string("[]")}) {
                rowName = std::string(KIND[kind]) + " 20x " + body.substr(0, 40);
                reset(gas);
                Answer a;
                a.http = http;
                a.body = body;
                play(a);
                CHECK(send(kind) == Sent::Failed && effects(5000) == RD_FAIL && status.phase == 3);
                CHECK(!strcmp(status.error, kind == WATCHED ? "gas_live_ack_mismatch" : "receipt_id_mismatch") && !ack.day);
            }
            // Accepted, after earlier failures. A watched sample needs 200.
            rowName = std::string(KIND[kind]) + " accepted";
            reset(gas);
            readingRetry.failed(0, 0, 0);
            durableRefusal.refused(NOW);
            status.readingsBlocked = status.contactFailed = status.readingFailed = status.durableWaiting = true;
            snprintf(status.archiveError, sizeof(status.archiveError), "x");
            Answer a;
            a.http = http;
            a.body = own;
            play(a);
            if (kind == WATCHED && http == 201) {
                CHECK(send(kind) == Sent::Failed && !strcmp(status.error, "gas_live_ack_mismatch"));
                continue;
            }
            CHECK(send(kind) == Sent::Accepted && !strcmp(status.error, "accepted") && status.phase == 1);
            // Only a stored record ends the hold of stored records.
            CHECK(effects(0) == (kind == STORED ? 0u : unsigned(RD_HELD)));
            CHECK(durableRefusal.held == (kind != STORED) && !readingRetry.at && !status.contactFailed && !status.readingFailed);
            CHECK(status.lastSuccessMs == NOW && status.lastDurableMs == (kind == STORED ? NOW : 0));
            CHECK(status.durableWaiting == (kind != STORED) && (status.archiveError[0] == 0) == (kind == STORED));
            CHECK(ack.day == (kind == STORED ? 20700u : 0u) && (kind != STORED || ack.index == 3));
            const bool duplicate = http == 200 && kind != WATCHED;
            CHECK(status.duplicates == (duplicate ? 1u : 0u) && status.accepted == (duplicate ? 0u : 1u));
            CHECK(gasLiveUntil == (kind == WATCHED ? 4000000001UL : LEASE));
        }
    }
    // The receipt is there, but the new position cannot be saved.
    rowName = "stored, position not saved";
    reset(false);
    testLockBusy = true;
    Answer a;
    a.http = 201;
    a.body = "{\"event_id\":\"$ID\"}";
    play(a);
    CHECK(send(STORED) == Sent::Failed && effects(5000) == RD_RETRY && !ack.day);
    CHECK(!strcmp(status.error, "ack_storage_failed") && !strcmp(status.archiveError, "ack_storage_failed"));
    CHECK(!status.accepted && status.lastSuccessMs == NOW);
}

// -------------------------------------------------------------------- trends
struct TrendRow {
    Row r;
    int headerStatus;       // the transfer failed after these headers
    TrendReply reply;
    uint32_t retrySeconds;
};
#define TREND(http, text, effect) {HTTP(http, text), "", 0, effect, FIRST}, 0
const TrendRow TRENDS[] = {
    {TREND(400, "INVALID_IOT_EVENT", 0), TrendReply::Rejected, 0},
    {TREND(400, "INVALID_INPUT", 0), TrendReply::Rejected, 0},
    {TREND(409, "EVENT_CONFLICT", 0), TrendReply::Rejected, 0},
    {TREND(409, "TREND_EXPIRED", 0), TrendReply::Rejected, 0},
    {TREND(413, "BODY_TOO_LARGE", 0), TrendReply::Rejected, 0},
    {TREND(400, nullptr, 0), TrendReply::Retry, 0},
    {TREND(409, nullptr, 0), TrendReply::Retry, 0},
    {TREND(413, nullptr, 0), TrendReply::Retry, 0},
    {TREND(400, "TREND_EXPIRED", 0), TrendReply::Retry, 0},
    {TREND(415, "INVALID_CONTENT_TYPE", 0), TrendReply::Retry, 0},
    {TREND(401, "DEVICE_UNAUTHORIZED", 0), TrendReply::Retry, 0}, // readings go on; only a heartbeat pauses them
    {TREND(403, "DEVICE_BINDING_MISMATCH", 0), TrendReply::Retry, 0},
    {TREND(503, "IOT_GAS_TREND_NOT_READY", 0), TrendReply::Retry, 60},
    {TREND(500, "IOT_GAS_TREND_NOT_READY", 0), TrendReply::Retry, 0},
    {TREND(503, "IOT_NOT_CONFIGURED", 0), TrendReply::Retry, 0},
    {TREND(503, nullptr, 0), TrendReply::Retry, 0},
    {TREND(302, nullptr, 0), TrendReply::Retry, 0},
    {TREND(404, nullptr, 0), TrendReply::Retry, 0},
    {TREND(200, nullptr, 0), TrendReply::Retry, 0},
    {TREND(201, nullptr, 0), TrendReply::Retry, 0},
    {TREND(204, nullptr, 0), TrendReply::Retry, 0},
    {TREND(429, nullptr, ALL_WAIT), TrendReply::Retry, 0},
    {{HTTP(429, nullptr), "", 0, ALL_WAIT, "60", 60000}, 0, TrendReply::Retry, 60},
    {{FAILS(ESP_FAIL, 0x7280, 0), "", 0, 0, FIRST}, 0, TrendReply::Retry, 0},
    {{FAILS(ESP_OK, 0, 0), "", 0, 0, FIRST}, 0, TrendReply::Retry, 0},
    {{FAILS(ESP_FAIL, 0x7F00, 0), "", 0, MEMORY, FIRST}, 0, TrendReply::Retry, 0},
    {{FAILS(ESP_ERR_NO_MEM, 0, 0), "", 0, MEMORY, FIRST}, 0, TrendReply::Retry, 0},
    // the headers arrived, then the transfer failed: the code still counts
    {{0, "EVENT_CONFLICT", ESP_FAIL, 0, 0, "", 0, 0, FIRST}, 409, TrendReply::Rejected, 0},
    {{0, nullptr, ESP_FAIL, 0, 0, "", 0, ALL_WAIT, "60", 60000}, 429, TrendReply::Retry, 60},
    {{0, nullptr, ESP_FAIL, 0, 0, "", 0, 0, FIRST}, 200, TrendReply::Retry, 0},
};
TrendPoint trendPoint() {
    TrendPoint p;
    p.slot = 1766448000;
    p.captured = p.slot + 7;
    p.sample.total = 1000;
    p.sample.standard = 12.5f;
    p.sample.actual = 11.75f;
    p.sample.pressure = 101.25f;
    p.sample.temperature = 21.5f;
    return p;
}
void trends() {
    for (const TrendRow &t : TRENDS) {
        rowName = name("trend", t.r) + " headers=" + std::to_string(t.headerStatus);
        reset(true);
        snprintf(status.error, sizeof(status.error), "unchanged");
        Answer a = toAnswer(t.r);
        a.headerStatus = t.headerStatus;
        play(a);
        uint32_t retrySeconds = 77;
        CHECK(transmitTrend(trendPoint(), retrySeconds) == t.reply && requests == 1);
        CHECK(retrySeconds == t.retrySeconds && effects(t.r.retryMs) == t.r.effect);
        const int code = t.headerStatus >= 300 ? t.headerStatus : t.r.http;
        CHECK(lastTrendHttp == code && status.trendHttp == code && status.trendTlsError == t.r.tls);
        CHECK(status.trendTransportError == t.r.transport && lastTrendPost.socketErrno == (t.r.transport == ESP_OK ? 0 : ERRNO));
        CHECK(!strcmp(answerError, t.r.text ? t.r.text : "")); // for the serial line
        CHECK(!strcmp(status.error, "unchanged") && !status.lastSuccessMs); // trends never change the station status
    }
    for (int http : {200, 201}) {
        rowName = "trend accepted";
        reset(true);
        status.contactFailed = true;
        Answer a;
        a.http = http;
        a.body = "{\"event_id\":\"$ID\"}";
        play(a);
        uint32_t retrySeconds = 77;
        CHECK(transmitTrend(trendPoint(), retrySeconds) == TrendReply::Accepted && !retrySeconds && !effects(0));
        CHECK(status.lastSuccessMs == NOW && lastTrendHttp == http && !answerError[0]);
    }
    for (bool admitted : {false, true}) {
        rowName = "trend deferred";
        reset(true);
        Answer a;
        a.admitted = admitted;
        a.client = false;
        play(a);
        uint32_t retrySeconds = 77;
        CHECK(transmitTrend(trendPoint(), retrySeconds) == TrendReply::Retry && !retrySeconds && !requests);
        CHECK(effects(0) == DEFERRED && lastTrendPost.deferred && lastTrendHttp == -1);
    }
    rowName = "trend that cannot be written";
    reset(true);
    TrendPoint p = trendPoint();
    p.captured = p.slot + 121;
    uint32_t retrySeconds = 77;
    CHECK(transmitTrend(p, retrySeconds) == TrendReply::Rejected && !retrySeconds && !requests && !effects(0));
    CHECK(lastTrendHttp == -1);
}

int main() {
#ifdef _WIN32
    _fmode = _O_BINARY;
    _mkdir("tmp");
    _mkdir(testMount.c_str());
#else
    mkdir("tmp", 0755);
    mkdir(testMount.c_str(), 0755);
#endif
    heartbeats();
    readings();
    trends();
    if (failed) { printf("%u checks failed\n", failed); return 1; }
    puts("Uplink answer tests passed");
}
#endif
