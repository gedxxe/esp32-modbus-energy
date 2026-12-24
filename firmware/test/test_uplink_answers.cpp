// SPDX-License-Identifier: GPL-3.0-only
// What the uploader does with every kind of website answer: one row per branch.
// The program compiles the real iot_uplink.cpp against uplink_stub/ and plays
// one scripted HTTP answer per row, so the rows describe the firmware itself.
// The last part runs the whole worker for hours of a simulated clock.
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
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>
#ifdef _WIN32
#include <direct.h>
#include <fcntl.h>
#endif

uint64_t testMicros = 0;
bool testLockBusy = false;
std::string testMount = "tmp/uplink_answers", testNoAnswer;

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
    std::string more;        // a second piece of the body
    esp_err_t prepared = ESP_OK; // result of setting the headers
    unsigned dripHandshake = 0, dripAnswer = 0; // bytes that arrive one by one, 5.9 s apart
} answer;
constexpr uint32_t REQUEST_MS = 3000, JITTER = 700; // duration of a request, esp_random()
unsigned requests = 0;
std::string during; // status text while the request runs
constexpr int ERRNO = 113;
// The simulated station: a website that looks at the request, and the archive.
std::function<Answer(const std::string &json)> website;
std::map<uint32_t, flow_meter::HourlyDay> hourly;
void choosePath();
struct TestHttpClient { esp_http_client_config_t config; std::string json; } httpClient;

esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *config) {
    httpClient.config = *config;
    return answer.client ? &httpClient : nullptr;
}
esp_err_t esp_http_client_set_header(esp_http_client_handle_t, const char *, const char *) { return answer.prepared; }
esp_err_t esp_http_client_set_post_field(esp_http_client_handle_t c, const char *data, int size) {
    c->json.assign(data, size_t(size));
    return ESP_OK;
}
// The socket under the TLS library. Every read and write passes the functions
// of the firmware that the linker puts in front of it.
bool readBytes(unsigned count, uint32_t ms) {
    uint8_t byte;
    for (unsigned i = 0; i < count; ++i) {
        testMicros += ms * 1000ULL;
        if (__wrap_mbedtls_net_recv(nullptr, &byte, 1) != 1) return false;
    }
    return true;
}
bool writeBytes() { const uint8_t byte = 0; return __wrap_mbedtls_net_send(nullptr, &byte, 1) == 1; }
esp_err_t esp_http_client_perform(esp_http_client_handle_t c) {
    ++requests;
    esp_http_client_event_t event{};
    event.user_data = c->config.user_data;
    const auto handshake = [&] {
        if (!writeBytes() || !readBytes(answer.dripHandshake, 5900)) return false;
        event.event_id = HTTP_EVENT_ON_CONNECTED;
        c->config.event_handler(&event);
        return writeBytes();
    };
    if (website) answer = website(c->json);
    during = status.error;
    testMicros += REQUEST_MS * 500;
    if (website) choosePath(); // the station decides while a request runs, too
    if (!handshake()) { answer.tls = -MBEDTLS_ERR_NET_RECV_FAILED; return ESP_FAIL; }
    testMicros += REQUEST_MS * 500;
    if (!readBytes(answer.dripAnswer, 5900)) return ESP_FAIL;
    readBytes(1, 0);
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
    for (const std::string &text : {body, answer.more}) {
        if (text.empty()) continue;
        std::string piece = text;
        event.event_id = HTTP_EVENT_ON_DATA;
        event.data = &piece[0];
        event.data_len = int(piece.size());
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
FileRead readHourlyDay(SemaphoreHandle_t, uint32_t day, HourlyDay &out) {
    const auto found = hourly.find(day);
    if (found == hourly.end()) return FileRead::Absent;
    out = found->second;
    return FileRead::Valid;
}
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
    RD_RETRY = 8,       // failure counted for this stream only: stored records or live values
    RD_HELD = 16,       // stored records refused, next one after 15 minutes
    RD_FAILED = 32,     // the reading path counts as failed
    AUTH = 64,          // readings pause until the next accepted heartbeat
    CONTACT = 128,      // the website contact counts as failed
    ALL_WAIT = 256,     // rate limit for all requests
    DEFERRED = 512,     // short local wait, nothing was sent
    MEMORY = 1024,      // longer local wait, no failure counted
    LEASE_END = 2048,   // live gas samples stop
    POSITION = 8192,    // the position is not saved, stored records wait
    DROPPED = 4096      // a live sample is given up
};
constexpr uint32_t LEASE = 4000000000UL;
constexpr uint64_t NOW = 1000000, END = NOW + REQUEST_MS;
unsigned failed = 0;
#define CHECK(x) do { if (!(x)) { ++failed; printf("FAIL %s line %d: %s\n", rowName.c_str(), __LINE__, #x); } } while (0)
std::string rowName;

// The last copy that other tasks can read.
Status published;
void testPublish(const void *item, unsigned size) {
    if (size == sizeof(Status)) published = *static_cast<const Status *>(item);
}
void checkPublished() {
    const Status &a = status, &b = published;
    CHECK(!strcmp(a.error, b.error) && a.phase == b.phase && a.httpStatus == b.httpStatus && a.failures == b.failures);
    CHECK(!strcmp(a.heartbeatError, b.heartbeatError) && !strcmp(a.archiveError, b.archiveError));
    CHECK(a.readingsBlocked == b.readingsBlocked && a.heartbeatBlocked == b.heartbeatBlocked);
    CHECK(a.contactFailed == b.contactFailed && a.readingFailed == b.readingFailed && a.durableWaiting == b.durableWaiting);
    CHECK(a.lastSuccessMs == b.lastSuccessMs && a.lastTransportSuccessMs == b.lastTransportSuccessMs && a.lastDurableMs == b.lastDurableMs);
    CHECK(a.memoryFailures == b.memoryFailures && a.liveRejected == b.liveRejected && a.heartbeatFailures == b.heartbeatFailures);
    CHECK(a.transportError == b.transportError && a.tlsError == b.tlsError && a.tlsFlags == b.tlsFlags && a.socketErrno == b.socketErrno);
    CHECK(a.accepted == b.accepted && a.duplicates == b.duplicates && a.heartbeatAccepted == b.heartbeatAccepted);
}
// The state before a request. `used`: earlier failures left their marks, and
// every mark that a row does not name must stay as it is.
struct Before {
    RetryState reading, live, heartbeat;
    PositionRetry position;
    Refusal stored, contact;
    uint64_t all, local;
    bool paused;
    Status status;
} before;
void remember() {
    before = Before{readingRetry, liveRetry, heartbeatRetry, positionRetry, durableRefusal, heartbeatRefusal, serverRateLimitUntil, localRetryAt, readingAuthPaused, status};
}
void reset(bool gas, bool used = false) {
    testMicros = NOW * 1000;
    statusQ = &published;
    status = Status{};
    status.enabled = true;
    snprintf(binding.device, sizeof(binding.device), "%s", "station-01");
    snprintf(binding.meter, sizeof(binding.meter), "%s", "meter-01");
    snprintf(binding.profile, sizeof(binding.profile), "%s", gas ? flow_meter::PROFILE_KEY : "fort");
    readingRetry = liveRetry = heartbeatRetry = RetryState{};
    positionRetry = PositionRetry{};
    durableRefusal = heartbeatRefusal = Refusal{};
    serverRateLimitUntil = localRetryAt = 0;
    readingAuthPaused = false;
    lastHeartbeatAttempt = 1234;
    gasLiveUntil = LEASE;
    gasLiveAcceptedAt = 0;
    ack = Cursor{};
    refusedRecords = RefusedRecords{};
    offeringRefused = false;
    refusedKnown = true;
    mounted = true;
    snprintf(answerError, sizeof(answerError), "%s", "TEXT_OF_AN_EARLIER_ANSWER");
    testLockBusy = false;
    testNoAnswer.clear();
    requests = 0;
    lastDeferred = true;
    lastSend = 0;
    heartbeatAcceptedThisBoot = false;
    pendingManualUTC = 0;
    if (used) {
        for (RetryState *r : {&readingRetry, &liveRetry, &heartbeatRetry}) for (int i = 0; i < 3; ++i) r->failed(NOW - 50000, 0, 0);
        durableRefusal.refused(NOW - 900001);
        heartbeatRefusal.refused(NOW - 900001);
        serverRateLimitUntil = NOW - 20;
        localRetryAt = NOW - 10;
        readingAuthPaused = status.contactFailed = status.readingFailed = status.readingsBlocked = status.heartbeatBlocked = true;
    }
    remember();
}
// Every trace that an answer can leave: the named ones have their new value,
// the others are as before the request. Waits count from its end.
bool same(const RetryState &a, const RetryState &b) { return a.failures == b.failures && a.at == b.at; }
bool same(const Refusal &a, const Refusal &b) { return a.held == b.held && a.at == b.at; }
void retried(const RetryState &now, const RetryState &old, uint32_t retryMs, uint32_t longest = 300000) {
    CHECK(now.failures == old.failures + 1);
    CHECK(now.at == uptimeMs() + std::max<uint64_t>(retryMs, std::min<uint32_t>(5000UL << old.failures, longest)) + JITTER);
}
bool sendingLive = false, sendingWatched = false; // what the last send() was
void effects(unsigned e, uint32_t retryMs, bool trend = false) {
    const uint64_t end = uptimeMs();
    if (e & HB_RETRY) retried(heartbeatRetry, before.heartbeat, retryMs);
    else if (e & HB_SOON) CHECK(heartbeatRetry.failures == before.heartbeat.failures && heartbeatRetry.at == end + 5000 + JITTER && !lastHeartbeatAttempt);
    else CHECK(same(heartbeatRetry, before.heartbeat));
    const RetryState &stream = sendingLive ? liveRetry : readingRetry;
    if (e & RD_RETRY) retried(stream, sendingLive ? before.live : before.reading, retryMs, sendingWatched && !(e & ALL_WAIT) ? 15000 : 300000);
    if (!(e & RD_RETRY) || sendingLive) CHECK(same(readingRetry, before.reading));
    if (!(e & RD_RETRY) || !sendingLive) CHECK(same(liveRetry, before.live));
    CHECK(positionRetry.at == (e & POSITION ? end + 5000 : before.position.at) && positionRetry.failures == before.position.failures + (e & POSITION ? 1 : 0));
    if (e & HB_HELD) CHECK(heartbeatRefusal.held && heartbeatRefusal.at == end + 900000);
    else CHECK(same(heartbeatRefusal, before.contact));
    if (e & RD_HELD) CHECK(durableRefusal.held && durableRefusal.at == end + 900000);
    else CHECK(same(durableRefusal, before.stored));
    CHECK(status.readingFailed == (e & RD_FAILED || before.status.readingFailed));
    CHECK(status.contactFailed == (e & CONTACT || before.status.contactFailed));
    CHECK(readingAuthPaused == (e & AUTH || before.paused));
    // A trend always asks for the first step, the others for the wait of their stream.
    if (e & ALL_WAIT) CHECK(serverRateLimitUntil == (trend ? end + retryMs + JITTER : e & HB_RETRY ? heartbeatRetry.at : stream.at));
    else CHECK(serverRateLimitUntil == before.all);
    CHECK(localRetryAt == (e & MEMORY ? end + 30000 : e & DEFERRED ? end + 2000 : before.local));
    CHECK(status.memoryFailures == (e & MEMORY ? 1u : 0u) && status.liveRejected == (e & DROPPED ? 1u : 0u));
    CHECK(gasLiveUntil == (e & LEASE_END ? 0 : LEASE));
    CHECK(status.heartbeatBlocked == heartbeatRefusal.held && status.readingsBlocked == durableRefusal.held);
    CHECK(status.failures == (e & (RD_RETRY | POSITION) ? 1u : 0u));
}
std::string error(const char *text) { return text ? std::string("{\"error\":\"") + text + "\"}" : std::string(); }
void play(const Answer &next) { answer = next; }
// A complete, valid text and then more than the buffer takes: not to be trusted.
const std::string TOO_MUCH(RESPONSE_BODY_BYTES, ' ');
// The text that confirms a refusal with this status.
const char *confirming(int http) {
    switch (http) {
        case 400: return "INVALID_IOT_EVENT";
        case 401: return "DEVICE_UNAUTHORIZED";
        case 403: return "DEVICE_BINDING_MISMATCH";
        case 409: return "EVENT_CONFLICT";
        case 413: return "BODY_TOO_LARGE";
        case 415: return "INVALID_CONTENT_TYPE";
        default: return "IOT_NOT_CONFIGURED";
    }
}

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
    {FAILS(ESP_ERR_NO_MEM, 0, 4), "heartbeat_tls_certificate_rejected", 3, HB_FAIL, FIRST}, // not a lack of memory
    {HTTP(503, nullptr), "heartbeat_http_server_error", 3, HB_FAIL, "60", 5000}, // only 429 sets the wait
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
void heartbeatOnce(const Row &r, bool gas, bool used, const Answer &a) {
    rowName = name(gas ? "heartbeat gas" : "heartbeat power", r) + (used ? " used" : "") + " headers=" + std::to_string(a.headerStatus);
    reset(gas, used);
    play(a);
    CHECK(!transmitHeartbeat(1766448000));
    CHECK(requests == (a.prepared == ESP_OK ? 1u : 0u) && status.heartbeatAttempts == 1 && !lastDeferred);
    effects(r.effect, r.retryMs);
    checkPublished();
    CHECK(!strcmp(status.error, r.reason) && !strcmp(status.heartbeatError, r.reason));
    CHECK(status.phase == r.phase && status.heartbeatHttp == r.http && status.httpStatus == r.http);
    causes(r);
    CHECK(status.heartbeatTransportError == r.transport && status.heartbeatTlsError == r.tls && status.heartbeatTlsFlags == r.flags);
    CHECK(during == "heartbeat_uploading" && lastHeartbeatAttempt == NOW && lastSend == NOW);
    CHECK(status.heartbeatFailures == (r.effect & CONTACT ? 1u : 0u));
    CHECK(!status.heartbeatAccepted && !status.lastSuccessMs);
}
void heartbeatRow(const Row &r, bool gas) { for (bool used : {false, true}) heartbeatOnce(r, gas, used, toAnswer(r)); }
void heartbeats() {
    for (bool gas : {false, true}) {
        for (const Row &r : HEARTBEAT) heartbeatRow(r, gas);
        // The headers arrived, then the transfer failed: counts as no answer, whatever the headers said.
        for (int headers : {200, 302, 400, 401, 403, 409, 429, 503}) for (bool used : {false, true}) {
            const Row r = {FAILS(ESP_FAIL, 0, 0), "heartbeat_transport_failed", 3, HB_FAIL, "60", 5000};
            Answer a = toAnswer(r);
            a.headerStatus = headers;
            a.body = headers == 200 ? "{\"event_type\":\"heartbeat\",\"device_id\":\"station-01\"}" : error(confirming(headers));
            heartbeatOnce(r, gas, used, a);
        }
        // A complete text, then too much: no text at all.
        for (int http : {400, 409, 413, 415}) {
            const Row r = {HTTP(http, confirming(http)), "heartbeat_unverified_http_error", 3, HB_FAIL, FIRST};
            Answer a = toAnswer(r);
            a.more = TOO_MUCH;
            heartbeatOnce(r, gas, false, a);
        }
        // Not sent: a local wait or an identity that cannot be sent.
        for (bool admitted : {false, true}) for (bool used : {false, true}) {
            rowName = "heartbeat deferred";
            reset(gas, used);
            Answer a;
            a.admitted = admitted;
            a.client = false;
            play(a);
            CHECK(!transmitHeartbeat(1766448000) && !requests && lastDeferred == !admitted);
            effects(DEFERRED, 0);
            checkPublished();
            CHECK(status.phase == 3 && !strcmp(status.error, "local_memory_wait"));
            CHECK(!status.heartbeatError[0] && !status.heartbeatAttempts && lastHeartbeatAttempt == 1234);
        }
        // Memory ran out while the request was prepared: nothing was sent, and the session was open.
        {
            Answer a;
            a.prepared = ESP_ERR_NO_MEM;
            play(a);
            rowName = "heartbeat not prepared";
            reset(gas);
            CHECK(!transmitHeartbeat(1766448000) && !requests && !strcmp(status.error, "heartbeat_http_no_memory"));
            effects(MEMORY, 0);
        }
        // Accepted: everything that an earlier failure left behind is cleared.
        rowName = "heartbeat accepted";
        for (bool storage : {false, true}) for (uint64_t waiting : {0ULL, 600000ULL, 600001ULL}) {
            reset(gas, true);
            mounted = storage;
            // A record that waits too long: the contact does not count for the choice of the path.
            status.durableWaiting = waiting != 0;
            status.durableSinceMs = END - waiting;
            status.lastTransportSuccessMs = 5;
            gasHeartbeatSeconds = 60;
            snprintf(status.heartbeatError, sizeof(status.heartbeatError), "x");
            Answer a;
            a.http = 200;
            a.body = "{\"event_type\":\"heartbeat\",\"device_id\":\"station-01\",\"live_until_utc\":4000000001,"
                     "\"heartbeat_interval_seconds\":20,\"server_time\":\"2025-12-23T00:00:07.000Z\",\"refresh_after_utc\":1766447990}";
            play(a);
            CHECK(transmitHeartbeat(1766448000) && requests == 1);
            CHECK(!heartbeatRetry.failures && !heartbeatRetry.at && !heartbeatRefusal.held && !status.heartbeatBlocked);
            CHECK(!status.contactFailed && !readingAuthPaused);
            CHECK(same(readingRetry, before.reading) && same(durableRefusal, before.stored) && status.readingFailed);
            CHECK(gasHeartbeatSeconds == (gas ? 20u : 60u) && status.gasLive.liveLeaseSeenUTC == (gas ? 1766448003u : 0u));
            // No reading may leave before this, and only a power station reads the request here.
            CHECK(heartbeatAcceptedThisBoot && status.clockSkewKnown && status.clockSkewSeconds == 5 && pendingManualUTC == (gas ? 0u : 1766447990u));
            checkPublished();
            CHECK(!status.heartbeatError[0] && status.phase == 1 && status.httpStatus == 200);
            CHECK(!strcmp(status.error, storage ? "heartbeat_accepted" : "heartbeat_accepted_storage_unavailable"));
            CHECK(status.heartbeatAccepted == 1 && status.lastSuccessMs == END && status.lastHeartbeatUTC == 1766448000);
            CHECK(status.lastTransportSuccessMs == (waiting > 600000 ? 5 : END));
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
            CHECK(!transmitHeartbeat(1766448000) && !strcmp(status.error, "heartbeat_ack_mismatch"));
            effects(HB_FAIL, 5000);
        }
        {
            rowName = "heartbeat 200, too much";
            reset(gas);
            Answer a;
            a.http = 200;
            a.body = "{\"event_type\":\"heartbeat\",\"device_id\":\"station-01\"}";
            a.more = TOO_MUCH;
            play(a);
            CHECK(!transmitHeartbeat(1766448000) && !strcmp(status.error, "heartbeat_ack_mismatch"));
            effects(HB_FAIL, 5000);
        }
    }
    for (const Row &r : HEARTBEAT_POWER) heartbeatRow(r, false);
    for (const Row &r : HEARTBEAT_GAS) heartbeatRow(r, true);
    rowName = "heartbeat without identity";
    reset(false);
    binding.device[0] = 0;
    CHECK(!transmitHeartbeat(1766448000) && !requests);
    effects(HB_HELD, 0);
    CHECK(status.phase == 4);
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
    {FAILS(ESP_ERR_NO_MEM, 0, 4), "tls_certificate_rejected", 3, RD_FAIL, FIRST},
    {HTTP(503, nullptr), "http_server_error", 3, RD_FAIL, "60", 5000},
    {HTTP(425, "IOT_EVENT_TOO_EARLY"), "http_unexpected_status", 3, RD_FAIL, FIRST}, // the clock is ahead: the record waits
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
const Row STORED_REFUSED[] = { // with a full list: stays first in its stream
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
Sent send(Kind kind) {
    sendingLive = kind != STORED;
    sendingWatched = kind == WATCHED;
    return transmit(reading(), kind == STORED, kind == WATCHED);
}
void fillList() {
    for (uint8_t i = 0; i < REFUSED_LIMIT; ++i) refusedRecords.add(20600, i % CAPTURE_COUNT, 400, 0);
}
void readingOnce(const Row &r, Kind kind, bool gas, bool used, const Answer &a) {
    rowName = name(KIND[kind], r) + (gas ? " gas" : " power") + (used ? " used" : "") + " headers=" + std::to_string(a.headerStatus);
    reset(gas, used);
    play(a);
    if (r.effect & RD_HELD) fillList();
    CHECK(send(kind) == (r.effect & (DROPPED | RD_HELD) ? Sent::Refused : Sent::Failed));
    CHECK(requests == (a.prepared == ESP_OK ? 1u : 0u) && !strcmp(status.error, r.reason) && !lastDeferred);
    effects(r.effect, r.retryMs);
    checkPublished();
    CHECK(status.phase == r.phase && status.httpStatus == r.http);
    causes(r);
    CHECK(during == "uploading" && lastSend == NOW);
    CHECK(!ack.day && !status.accepted && !status.duplicates && !status.lastSuccessMs);
}
void readingRow(const Row &r, Kind kind, bool gas) { for (bool used : {false, true}) readingOnce(r, kind, gas, used, toAnswer(r)); }
// With room in the list the position moves on, and nothing is held or failed.
void setAside(const Row &r, bool gas, bool used) {
    rowName = name("set aside", r) + (gas ? " gas" : " power") + (used ? " used" : "");
    reset(gas, used);
    play(toAnswer(r));
    CHECK(send(STORED) == Sent::Refused && !strcmp(status.error, "stored_record_set_aside") && status.phase == 3);
    before.stored = Refusal{}; // an earlier hold ends
    effects(0, 0);
    checkPublished();
    CHECK(ack.day == 20700 && ack.index == 3 && !status.accepted && status.httpStatus == r.http);
    CHECK(refusedRecords.count == 1 && refusedRecords.items[0].http == r.http && published.recordsSetAside == 1);
    CHECK(refusedRecords.items[0].due == END + 4 * 3600000);
    // Either file cannot be written: the same record is sent again after a wait of its own.
    reset(gas, used);
    testLockBusy = true;
    CHECK(send(STORED) == Sent::Failed && !strcmp(status.archiveError, "refused_list_storage_failed") && !ack.day);
    effects(POSITION, 0);
    testLockBusy = false;
    CHECK(send(STORED) == Sent::Refused && !positionRetry.at && refusedRecords.count == 1 && ack.day == 20700 && !refusedRecords.dirty);
}
void readings() {
    for (bool gas : {false, true}) for (Kind kind : {STORED, LIVE, WATCHED}) {
        if (kind == WATCHED && !gas) continue;
        for (const Row &r : READING) readingRow(r, kind, gas);
        if (gas) for (const Row &r : READING_GAS) readingRow(r, kind, gas);
        else for (const Row &r : READING_POWER) readingRow(r, kind, gas);
        if (kind == STORED) for (const Row &r : STORED_REFUSED) {
            readingRow(r, kind, gas);
            for (bool used : {false, true}) setAside(r, gas, used);
        }
        else for (const Row &r : LIVE_REFUSED) readingRow(r, kind, gas);
        const std::string receipt = kind == WATCHED ? "{\"event_type\":\"live\",\"device_id\":\"station-01\",\"live_until_utc\":4000000001}"
                                                    : "{\"event_id\":\"$ID\"}";
        for (int headers : {200, 201, 302, 400, 401, 403, 409, 413, 415, 429, 503}) for (bool used : {false, true}) {
            const Row r = {FAILS(ESP_FAIL, 0, 0), "http_transport_failed", 3, RD_FAIL, "60", 5000};
            Answer a = toAnswer(r);
            a.headerStatus = headers;
            a.body = headers < 300 ? receipt : error(confirming(headers));
            readingOnce(r, kind, gas, used, a);
        }
        for (int http : {400, 409, 413, 415}) {
            const Row r = {HTTP(http, confirming(http)), "unverified_http_error", 3, RD_FAIL, FIRST};
            Answer a = toAnswer(r);
            a.more = TOO_MUCH;
            readingOnce(r, kind, gas, false, a);
        }
        {
            Answer a;
            a.http = 200;
            a.body = receipt;
            a.more = TOO_MUCH;
            play(a);
            rowName = std::string(KIND[kind]) + " 200, too much";
            reset(gas);
            CHECK(send(kind) == Sent::Failed && !strcmp(status.error, kind == WATCHED ? "gas_live_ack_mismatch" : "receipt_id_mismatch"));
            effects(RD_FAIL, 5000);
            a = Answer{};
            a.prepared = ESP_ERR_NO_MEM;
            play(a);
            rowName = std::string(KIND[kind]) + " not prepared";
            reset(gas);
            CHECK(send(kind) == Sent::Failed && !requests && !strcmp(status.error, "http_no_memory"));
            effects(MEMORY, 0);
        }

        for (bool admitted : {false, true}) {
            rowName = std::string(KIND[kind]) + " deferred";
            reset(gas, true);
            Answer a;
            a.admitted = admitted;
            a.client = false;
            play(a);
            CHECK(send(kind) == Sent::Deferred && !requests && lastDeferred == !admitted);
            effects(DEFERRED, 0);
            checkPublished();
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
                CHECK(send(kind) == Sent::Failed && status.phase == 3);
                effects(RD_FAIL, 5000);
                CHECK(!strcmp(status.error, kind == WATCHED ? "gas_live_ack_mismatch" : "receipt_id_mismatch") && !ack.day);
            }
            // Accepted, after earlier failures. A watched sample needs 200.
            rowName = std::string(KIND[kind]) + " accepted";
            reset(gas, true);
            status.durableWaiting = true;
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
            CHECK(kind == STORED ? !durableRefusal.held && !status.readingsBlocked : same(durableRefusal, before.stored) && status.readingsBlocked);
            CHECK(!(kind == STORED ? readingRetry : liveRetry).at && !(kind == STORED ? readingRetry : liveRetry).failures);
            CHECK(kind == STORED ? same(liveRetry, before.live) : same(readingRetry, before.reading));
            CHECK(!status.contactFailed && !status.readingFailed);
            // Only a heartbeat ends the pause and its own refusal.
            CHECK(readingAuthPaused && same(heartbeatRetry, before.heartbeat) && same(heartbeatRefusal, before.contact));
            checkPublished();
            CHECK(status.lastSuccessMs == END && status.lastDurableMs == (kind == STORED ? END : 0));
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
    CHECK(send(STORED) == Sent::Failed && !ack.day);
    effects(POSITION, 0);
    checkPublished();
    CHECK(!strcmp(status.error, "ack_storage_failed") && !strcmp(status.archiveError, "ack_storage_failed"));
    CHECK(!status.accepted && status.lastSuccessMs == END);
    // Each attempt writes to flash: the wait grows to 15 minutes, whatever else is accepted.
    for (uint32_t wait : {10, 20, 40, 80, 160, 320, 640, 900, 900}) {
        CHECK(send(STORED) == Sent::Failed && positionRetry.at == uptimeMs() + wait * 1000);
        readingRetry.accepted();
        liveRetry.accepted();
    }
    testLockBusy = false;
    CHECK(send(STORED) == Sent::Accepted && !positionRetry.at && !positionRetry.failures && !status.archiveError[0] && ack.day);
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
    // memory ran out after the headers: a wait for memory, and the code still counts
    {{0, "EVENT_CONFLICT", ESP_ERR_NO_MEM, 0, 0, "", 0, MEMORY, FIRST}, 409, TrendReply::Rejected, 0},
    {{0, nullptr, ESP_ERR_NO_MEM, 0, 0, "", 0, MEMORY | ALL_WAIT, "60", 60000}, 429, TrendReply::Retry, 60},
    {{FAILS(ESP_ERR_NO_MEM, 0, 4), "", 0, 0, FIRST}, 0, TrendReply::Retry, 0},
    {{HTTP(503, nullptr), "", 0, 0, "60", 5000}, 0, TrendReply::Retry, 0},
    {TREND(425, "IOT_EVENT_TOO_EARLY", 0), TrendReply::Retry, 0},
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
    for (const TrendRow &t : TRENDS) for (bool used : {false, true}) {
        rowName = name("trend", t.r) + (used ? " used" : "") + " headers=" + std::to_string(t.headerStatus);
        reset(true, used);
        snprintf(status.error, sizeof(status.error), "unchanged");
        status.httpStatus = status.transportError = status.tlsError = status.tlsFlags = status.socketErrno = 77;
        Answer a = toAnswer(t.r);
        a.headerStatus = t.headerStatus;
        play(a);
        uint32_t retrySeconds = 77;
        CHECK(transmitTrend(trendPoint(), retrySeconds) == t.reply && requests == 1);
        CHECK(retrySeconds == t.retrySeconds && lastSend == NOW);
        effects(t.r.effect, t.r.retryMs, true);
        CHECK(status.httpStatus == 77 && status.transportError == 77 && status.tlsError == 77 && status.tlsFlags == 77 && status.socketErrno == 77);
        // finishTrend() reads these.
        CHECK(!lastDeferred && !lastTrendPost.deferred && lastTrendPost.memory == !!(t.r.effect & MEMORY));
        const int code = t.headerStatus >= 300 ? t.headerStatus : t.r.http;
        CHECK(lastTrendHttp == code && status.trendHttp == code && status.trendTlsError == t.r.tls);
        CHECK(status.trendTransportError == t.r.transport && lastTrendPost.socketErrno == (t.r.transport == ESP_OK ? 0 : ERRNO));
        CHECK(!strcmp(answerError, t.r.text ? t.r.text : "")); // for the serial line
        CHECK(!strcmp(status.error, "unchanged") && !status.lastSuccessMs); // trends never change the station status
    }
    for (int http : {200, 201}) {
        rowName = "trend accepted";
        reset(true, true);
        Answer a;
        a.http = http;
        a.body = "{\"event_id\":\"$ID\"}";
        play(a);
        uint32_t retrySeconds = 77;
        CHECK(transmitTrend(trendPoint(), retrySeconds) == TrendReply::Accepted && !retrySeconds);
        CHECK(status.lastSuccessMs == END && lastTrendHttp == http && !answerError[0] && !status.contactFailed && !published.contactFailed);
        before.status.contactFailed = false; // the only mark that a trend removes
        effects(0, 0);
        // The same receipt, but the transfer failed or there was too much.
        for (bool failedTransfer : {false, true}) {
            rowName = "trend receipt that does not count";
            reset(true);
            Answer b = a;
            if (failedTransfer) { b.transport = ESP_FAIL; b.headerStatus = http; } else b.more = TOO_MUCH;
            play(b);
            CHECK(transmitTrend(trendPoint(), retrySeconds) == TrendReply::Retry && !status.lastSuccessMs);
            CHECK(lastTrendHttp == (failedTransfer ? 0 : http));
            effects(0, 0);
        }
    }
    {
        rowName = "trend refusal, too much";
        reset(true);
        Answer a;
        a.http = 409;
        a.body = error("EVENT_CONFLICT");
        a.more = TOO_MUCH;
        play(a);
        uint32_t retrySeconds = 77;
        CHECK(transmitTrend(trendPoint(), retrySeconds) == TrendReply::Retry && !answerError[0]);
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
        effects(DEFERRED, 0);
        CHECK(lastDeferred == !admitted && lastTrendPost.deferred && lastTrendHttp == -1);
    }
    rowName = "trend that cannot be written";
    reset(true);
    TrendPoint p = trendPoint();
    p.captured = p.slot + 121;
    uint32_t retrySeconds = 77;
    CHECK(transmitTrend(p, retrySeconds) == TrendReply::Rejected && !retrySeconds && !requests);
    effects(0, 0);
    CHECK(lastTrendHttp == -1);
}

// ------------------------------------------------------------ whole station
// The real worker with a simulated clock, archive, website and path choice.
constexpr uint32_t START = 1766455200;             // 2025-12-23 02:00 UTC, 09:00 WIB
constexpr uint32_t DAY = START / 86400;
constexpr uint64_t MINUTE = 60000;
const char *const ACCEPT = "accept", *const SILENT = "silent";
struct EndOfRun {};
struct Station {
    bool gas = false;
    uint32_t booted = START;                       // correct time of the last start
    uint32_t ahead = 0;                            // error of the station clock in seconds
    uint32_t clockRevision = 1;
    uint64_t until = 0;
    uint32_t revision = 1;
    std::map<uint32_t, CaptureDay> power;          // the newest day is not in the archive yet
    bool heartbeats = true;                        // the website answers them
    const char *live = nullptr;                    // somebody watches: ACCEPT, SILENT or an error text for live values
    unsigned liveTries = 0;
    unsigned beat = 60;                            // seconds between heartbeats that the website asks for
    int saved = -1;                                // meter mode: -1 as the card, 0 the other one, 1 none
    std::vector<uint64_t> contacts;                // times of the heartbeats
    std::function<const char *(const std::string &id)> decide; // ACCEPT, SILENT or an error text
    std::function<void()> tick;                    // events at the station during a run
    std::map<std::string, unsigned> offered, accepted;
    std::map<std::string, uint64_t> lastOffer;
    adaptive::TransportSwitch change = adaptive::TransportSwitch::Stay;
    uint64_t changedAt = 0;
} station;
uint32_t websiteUTC() { return station.booted + uint32_t(uptimeMs() / 1000); }
uint32_t stationUTC() { return websiteUTC() + station.ahead; }
std::string valueOf(const std::string &json, const char *key) {
    const std::string mark = std::string("\"") + key + "\":\"";
    const size_t at = json.find(mark);
    return at == std::string::npos ? "" : json.substr(at + mark.size(), json.find('"', at + mark.size()) - at - mark.size());
}
int statusOf(const char *text) {
    if (!strcmp(text, "DEVICE_UNAUTHORIZED")) return 401;
    if (!strcmp(text, "INVALID_IOT_EVENT")) return 400;
    return !strcmp(text, "EVENT_CONFLICT") ? 409 : 503;
}
Answer stationWebsite(const std::string &json) {
    Answer a;
    if (valueOf(json, "event_type") == "live") {
        ++station.liveTries;
        if (station.live == SILENT) {
            a.transport = ESP_FAIL;
        } else if (station.live != ACCEPT) {
            a.http = statusOf(station.live);
            a.body = error(station.live);
        } else {
            a.http = 200;
            a.body = "{\"event_type\":\"live\",\"device_id\":\"station-01\",\"live_until_utc\":" +
                     std::to_string(websiteUTC() + 300) + "}";
        }
        return a;
    }
    const std::string id = valueOf(json, "event_id");
    const char *verdict = id.empty() ? station.heartbeats ? ACCEPT : SILENT : station.decide(id);
    if (id.empty()) station.contacts.push_back(uptimeMs());
    if (!id.empty()) {
        ++station.offered[id];
        station.lastOffer[id] = uptimeMs();
    }
    if (verdict == SILENT) {
        a.transport = ESP_FAIL;
    } else if (verdict != ACCEPT) {
        a.http = statusOf(verdict);
        a.body = error(verdict);
    } else if (id.empty()) {
        char now[21];
        utcText(websiteUTC(), now);
        a.http = 200;
        // Somebody looks at the page and asks for a reading.
        const std::string watch = station.live || station.saved == 0 ? std::to_string(websiteUTC() + 300) : "0";
        a.body = std::string("{\"event_type\":\"heartbeat\",\"device_id\":\"station-01\",\"live_until_utc\":") + watch +
                             ",\"refresh_after_utc\":" + (station.saved == 0 ? std::to_string(websiteUTC()) : "0") + std::string(","
                             "\"heartbeat_interval_seconds\":") + std::to_string(station.beat) + ",\"server_time\":\"" + now + "\"}";
    } else {
        a.http = station.accepted[id]++ ? 200 : 201;
        a.body = "{\"event_id\":\"$ID\"}";
    }
    return a;
}
// What serviceTransport() decides every few seconds.
void choosePath() {
    if (station.change != adaptive::TransportSwitch::Stay) return;
    station.change = adaptive::leaveWifi(uptimeMs(), published.lastTransportSuccessMs, true, published.durableWaiting,
                                         published.durableSinceMs, adaptive::TRANSPORT_FAIL_MS);
    station.changedAt = uptimeMs();
}
BaseType_t testReceive(void *item, unsigned size, uint32_t wait) {
    testMicros += uint64_t(wait) * 1000;
    choosePath();
    if (uptimeMs() >= station.until) throw EndOfRun{};
    if (station.tick) station.tick();
    if (size != sizeof(Input)) return 0;
    static Input in;
    in = Input{};
    in.station = in.clock = in.durable = true;
    in.utc = stationUTC();
    if (!station.power.empty()) in.active = station.power.rbegin()->second;
    in.profile = profiles::FORT;
    in.flow.sourceReady = station.saved != 1;
    in.flow.archiveReady = true;
    in.flow.active = station.saved == 0 ? !station.gas : station.gas;
    in.flow.archiveRevision = station.revision;
    in.flow.clockSampleMs = millis();
    in.flow.clockRevision = station.clockRevision;
    if (station.live) { // a new sample every second
        in.flow.samplePresent = true;
        in.flow.sample = trendPoint().sample;
        in.flow.receivedAtMs = millis() / 1000 * 1000;
        in.flow.capturedUTC = stationUTC() / 300 * 300 + 100;
        in.flow.queuedUTC = stationUTC();
    }
    memcpy(item, &in, sizeof(in));
    return pdTRUE;
}
std::string recordId(unsigned slot, uint32_t day = DAY) {
    Event e;
    if (station.gas) gasCheckpoint(flow_meter::hourAt(day, slot), hourly[day].records[slot], binding, e);
    else checkpoint(station.power[day], slot, binding, e);
    return e.id;
}
// One more stored record: an hour for gas, a checkpoint of today for power.
void store(unsigned slot, uint32_t number = DAY) {
    ++station.revision;
    if (station.gas) {
        flow_meter::HourlyDay &day = hourly[number];
        day.number = number;
        day.records[slot].started = flow_meter::hourAt(number, slot) + 1;
        day.records[slot].captured = day.records[slot].started + 1;
        day.records[slot].sample = trendPoint().sample;
        return;
    }
    CaptureDay &day = station.power[number];
    day.number = number;
    ++day.revision;
    MeterCapture &p = day.points[slot];
    p.raw = 100000 + slot;
    p.energy = profiles::primaryEnergy(profiles::FORT, p.raw, 1, 1, 1);
    p.generation = 1;
    p.startedUTC = captureTarget(number, slot) + 1;
    p.capturedUTC = p.startedUTC + 1;
    p.source.baud = 9600;
    p.source.ptNum = p.source.ptDen = p.source.ct = 1;
    p.source.slave = 1;
    p.source.parity = 'N';
    p.status = CAPTURE_RECORDED;
    for (const auto &d : station.power) {
        if (d.first == station.power.rbegin()->first) continue;
        uint8_t bytes[CAPTURE_RECORD_SIZE];
        encodeCaptureDay(d.second, bytes);
        char path[40];
        archivePath(d.first, false, path, sizeof(path));
        CHECK(StationFiles().write(FilePath(path), bytes, sizeof(bytes)));
    }
}
// The archive gives a day away.
void forget(uint32_t day) {
    hourly.erase(day);
    station.power.erase(day);
    char path[40];
    archivePath(day, false, path, sizeof(path));
    remove((testMount + path).c_str());
}
// A start of the station: nothing in RAM survives.
void boot() {
    answer = Answer{};
    if (testMicros) station.booted = websiteUTC() + 5;
    reset(station.gas);
    refusedKnown = false;
    testMicros = 0;
    published = status;
    lastHeartbeatAttempt = lastLive = 0;
    rawSkewKnown = false;
    observedClockRevision = 0;
    fingerprint = bindingFingerprint(binding);
    station.change = adaptive::TransportSwitch::Stay;
}
void newStation(bool gas, const char *title) {
    rowName = std::string(title) + (gas ? " gas" : " power");
    for (const char *path : {ACK_A, ACK_B, GAS_ACK_A, GAS_ACK_B, REFUSED_A, REFUSED_B, GAS_REFUSED_A, GAS_REFUSED_B})
        remove((testMount + path).c_str());
    for (uint32_t day = DAY - 62; day <= DAY; ++day) forget(day);
    station = Station{};
    station.gas = gas;
    station.decide = [](const std::string &) { return ACCEPT; };
    testMicros = 0;
    boot();
}
// The operator or a time server corrects the clock.
void changeClockAt(uint64_t at) {
    station.tick = [at] { if (uptimeMs() >= at && station.clockRevision == 1) ++station.clockRevision; };
}
// The state of worker() starts again with every call: one call for each start.
void run(uint32_t minutes) {
    website = stationWebsite;
    station.until = uint64_t(minutes) * MINUTE;
    try { worker(nullptr); } catch (const EndOfRun &) {}
    website = nullptr;
}

// A refusal is an answer: the path works, and the other path ends at the same website.
void pathAfterRefusal() {
    using adaptive::TransportSwitch;
    for (bool gas : {false, true}) {
        for (const char *refusal : {"EVENT_CONFLICT", "INVALID_IOT_EVENT"}) {
            newStation(gas, refusal);
            store(0);
            station.decide = [refusal](const std::string &) { return refusal; };
            run(45);
            CHECK(station.offered[recordId(0)] >= 1 && station.accepted.empty());
            CHECK(station.change == TransportSwitch::Stay && !published.durableWaiting);
            CHECK(uptimeMs() - published.lastTransportSuccessMs < 2 * MINUTE);
        }
        // A full list: the stream waits, also over several slow attempts and a clock change.
        for (uint64_t clockChange : {0, 2, 20}) {
            newStation(gas, "refused with a full list");
            store(0);
            station.decide = [](const std::string &) { return "EVENT_CONFLICT"; };
            for (uint32_t i = 0; i < REFUSED_LIMIT; ++i) store(0, DAY - 20 + i);
            run(5);
            CHECK(published.recordsSetAside == REFUSED_LIMIT && published.readingsBlocked);
            station.offered.clear();
            boot();
            if (clockChange) changeClockAt(clockChange * MINUTE);
            run(65);
            CHECK(station.offered[recordId(0)] >= 4 && published.readingsBlocked);
            CHECK(station.change == TransportSwitch::Stay && !published.durableWaiting);
        }
        // The website is there, but the record gets no usable answer.
        for (const char *failure : {"IOT_NOT_CONFIGURED", SILENT}) {
            newStation(gas, failure);
            store(0);
            station.decide = [failure](const std::string &) { return failure; };
            run(45);
            CHECK(station.change == TransportSwitch::DurableWaiting);
            CHECK(station.changedAt >= 10 * MINUTE && station.changedAt < 11 * MINUTE);
        }
        newStation(gas, "nothing answers");
        store(0);
        station.heartbeats = false;
        station.decide = [](const std::string &) { return SILENT; };
        run(45);
        CHECK(station.change != TransportSwitch::Stay && station.changedAt < 11 * MINUTE);

        // The website disappears after the refusal: the heartbeats show it.
        newStation(gas, "refused, then nothing answers");
        store(0);
        station.decide = [](const std::string &) { return "EVENT_CONFLICT"; };
        station.tick = [] { station.heartbeats = uptimeMs() < 5 * MINUTE; };
        run(45);
        CHECK(station.change == TransportSwitch::WifiUnhealthy);
        CHECK(station.changedAt >= 13 * MINUTE && station.changedAt < 16 * MINUTE);

        // No usable answer for five minutes, then a refusal: the wait is over.
        newStation(gas, "late refusal");
        store(0);
        store(1);
        station.decide = [](const std::string &) { return uptimeMs() < 5 * MINUTE ? "IOT_NOT_CONFIGURED" : "EVENT_CONFLICT"; };
        run(45);
        CHECK(station.change == TransportSwitch::Stay && !published.durableWaiting);

        // The station clock is ahead: the records wait for the clock, not for a path.
        newStation(gas, "clock ahead");
        store(0);
        station.ahead = 600;
        run(45);
        CHECK(station.offered.empty() && !strcmp(status.error, "clock_ahead_of_website"));
        CHECK(station.change == TransportSwitch::Stay && !published.durableWaiting);
        // Corrected: the record goes out.
        newStation(gas, "clock corrected");
        store(0);
        station.ahead = 600;
        station.tick = [] {
            if (uptimeMs() < 20 * MINUTE || !station.ahead) return;
            station.ahead = 0;
            ++station.clockRevision;
        };
        run(45);
        CHECK(station.accepted[recordId(0)] == 1 && station.change == TransportSwitch::Stay);
    }
}

// A record from the time of a clock that was ahead. It stays unsent
// until its time has come. Hour 2 is stored by hand after the correction, which the
// station does not do; it shows that the position did not move.
void recordFromTheFuture() {
    // Tomorrow is already queued when the clock is corrected.
    newStation(true, "future day");
    store(3, DAY + 1);
    station.ahead = 86400 + 7200;
    const std::string future = recordId(3, DAY + 1);
    station.decide = [](const std::string &) { return ACCEPT; };
    station.tick = [] {
        if (uptimeMs() >= 20 * MINUTE && station.ahead) {
            station.ahead = 0;
            ++station.clockRevision;
        }
        if (uptimeMs() >= 30 * MINUTE && !hourly[DAY].records[2].captured) store(2);
    };
    run(120);
    CHECK(station.accepted[recordId(2)] == 1);
    CHECK(!station.offered.count(future) && ack.day == DAY && ack.index == 2 && !published.durableWaiting);
    // Later the same day: the record goes out when its time has come.
    for (bool gas : {false, true}) {
        newStation(gas, "future slot");
        const unsigned slot = 5; // 05:00 UTC, or 17:00 WIB
        store(slot);
        const uint32_t captured = gas ? hourly[DAY].records[slot].captured : station.power[DAY].points[slot].capturedUTC;
        const uint64_t due = uint64_t(captured - START) * 1000;
        station.ahead = captured - START + 60;
        station.tick = [] {
            if (uptimeMs() < 20 * MINUTE || !station.ahead) return;
            station.ahead = 0;
            ++station.clockRevision;
        };
        run(uint32_t(due / MINUTE) + 30);
        CHECK(station.offered[recordId(slot)] == 1 && station.accepted[recordId(slot)] == 1);
        CHECK(station.lastOffer[recordId(slot)] >= due && station.change == adaptive::TransportSwitch::Stay);
    }
}

// A stream of stored records: number i of n, the last one shortly before START.
struct Place { uint32_t day; unsigned slot; };
Place place(unsigned i, unsigned n) {
    const unsigned slots = cursorSlots();
    const uint32_t last = station.gas ? START / 3600 - 1 : DAY * slots + 4; // 08:00 WIB
    const uint32_t record = last + 1 - n + i;
    return {record / slots, record % slots};
}
std::vector<std::string> backlog(unsigned n) {
    std::vector<std::string> ids;
    for (unsigned i = 0; i < n; ++i) {
        const Place p = place(i, n);
        store(p.slot, p.day);
        ids.push_back(recordId(p.slot, p.day));
    }
    return ids;
}
bool deliveredOnce(const std::vector<std::string> &ids, const std::set<unsigned> &except = {}) {
    for (unsigned i = 0; i < ids.size(); ++i)
        if (station.accepted[ids[i]] != (except.count(i) ? 0u : 1u)) return false;
    return true;
}
std::string fileText(const char *path) {
    std::string text;
    if (FILE *f = fopen((testMount + path).c_str(), "rb")) {
        for (int c; (c = fgetc(f)) != EOF;) text += char(c);
        fclose(f);
    }
    return text;
}
void writeFile(const char *path, const std::string &text) {
    if (text.empty()) { remove((testMount + path).c_str()); return; }
    FILE *f = fopen((testMount + path).c_str(), "wb");
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
}
std::map<std::string, std::string> files(bool list) {
    std::map<std::string, std::string> out;
    for (bool bank : {false, true}) {
        const char *path = list ? refusedPath(bank) : cursorPath(bank);
        out[path] = fileText(path);
    }
    return out;
}
void restore(const std::map<std::string, std::string> &saved) { for (const auto &f : saved) writeFile(f.first.c_str(), f.second); }

const char *const CONFLICT = "EVENT_CONFLICT", *const INVALID = "INVALID_IOT_EVENT";
void refuse(const std::vector<std::string> &ids, std::set<unsigned> which, const char *answer = CONFLICT) {
    station.decide = [=](const std::string &id) {
        for (unsigned i : which) if (ids[i] == id) return answer;
        return ACCEPT;
    };
}
using adaptive::TransportSwitch;

// One refused record in a backlog: the others go out, it is offered again later.
void setAsideInABacklog() {
    for (bool gas : {false, true}) for (const char *answer : {CONFLICT, INVALID}) {
        newStation(gas, answer);
        auto ids = backlog(20);
        refuse(ids, {7}, answer);
        run(3 * 60 + 50);
        CHECK(deliveredOnce(ids, {7}) && station.offered[ids[7]] == 1 && station.change == TransportSwitch::Stay);
        CHECK(published.recordsSetAside == 1 && published.setAsideOldestDay == place(7, 20).day);
        CHECK(!published.readingsBlocked && !published.durableWaiting && !published.readingFailed);
        CHECK(ack.day == place(19, 20).day && ack.index == place(19, 20).slot);

        // The offers go on every four hours. An acceptance leaves the position alone.
        newStation(gas, "accepted later");
        ids = backlog(20);
        const auto newest = place(19, 20);
        station.decide = [ids](const std::string &id) { return id == ids[7] && uptimeMs() < 6 * 60 * MINUTE ? CONFLICT : ACCEPT; };
        run(8 * 60 + 30);
        CHECK(deliveredOnce(ids) && station.offered[ids[7]] == 3 && station.offered[ids[8]] == 1);
        CHECK(!published.recordsSetAside && !published.setAsideOldestDay);
        CHECK(ack.day == newest.day && ack.index == newest.slot);
        boot();
        run(30);
        CHECK(!published.recordsSetAside && station.offered[ids[7]] == 3 && station.offered[ids[19]] == 1);
    }
}
// A restart keeps the list. Records that were not offered yet go first.
void setAsideAfterARestart() {
    for (bool gas : {false, true}) {
        newStation(gas, "restart, refused again");
        auto ids = backlog(20);
        refuse(ids, {2, 5, 9});
        run(10);
        CHECK(published.recordsSetAside == 3 && deliveredOnce(ids, {2, 5, 9}));
        const auto list = files(true);
        boot();
        run(10);
        CHECK(published.recordsSetAside == 3 && files(true) == list); // a refused offer writes nothing
        for (unsigned i : {2u, 5u, 9u}) CHECK(station.offered[ids[i]] == 2);

        // Another reason is stored, because only a conflict may make room later.
        refuse(ids, {2, 5, 9}, INVALID);
        boot();
        run(5);
        CHECK(published.recordsSetAside == 3 && files(true) != list);
        boot();
        CHECK(loadRefused() && refusedRecords.count == 3 && refusedRecords.oldestConflict() < 0);

        // One of them stays refused. It does not hide the others.
        refuse(ids, {2});
        boot();
        run(10);
        CHECK(published.recordsSetAside == 1 && deliveredOnce(ids, {2}));
        boot();
        const unsigned slot = gas ? 2 : 5;
        station.tick = [slot] { if (uptimeMs() > MINUTE && !station.offered.count("stored")) { station.offered["stored"] = 1; store(slot); } };
        station.booted = (gas ? flow_meter::hourAt(DAY, slot) : captureTarget(DAY, slot)) + 300;
        run(10);
        CHECK(station.accepted[recordId(slot)] == 1);

        // An offer that is queued while the website is away does not delay a new record.
        rowName += ", website away";
        store(slot + 1);
        const std::string added = recordId(slot + 1);
        forget(DAY);
        for (unsigned i = 0; i < 20; ++i) if (place(i, 20).day == DAY) store(place(i, 20).slot);
        store(slot);
        station.offered.erase("stored");
        station.tick = [slot] {
            station.heartbeats = uptimeMs() > 5 * MINUTE;
            if (uptimeMs() > 2 * MINUTE && !station.offered.count("stored")) { station.offered["stored"] = 1; store(slot + 1); }
        };
        boot();
        station.booted = (gas ? flow_meter::hourAt(DAY, slot + 1) : captureTarget(DAY, slot + 1)) + 300;
        run(15);
        CHECK(station.accepted[added] == 1 && station.lastOffer[added] < station.lastOffer[ids[2]]);
        station.heartbeats = true;

        // The other path cannot help a record that was refused, also when its offer gets no answer.
        rowName += ", no answer";
        station.tick = nullptr;
        station.decide = [](const std::string &) { return "IOT_NOT_CONFIGURED"; };
        boot();
        run(45);
        CHECK(station.change == TransportSwitch::Stay && published.recordsSetAside == 1 && !published.durableWaiting);
        CHECK(station.offered[ids[2]] >= 6 && station.offered[ids[2]] <= 9);
    }
}
// The guard against a website that refuses everything, and what ends the hold.
void fullList() {
    for (bool gas : {false, true}) for (const char *answer : {CONFLICT, INVALID}) {
        newStation(gas, "all refused");
        rowName += answer;
        auto ids = backlog(40);
        const Place last = place(15, 40);
        station.decide = [answer](const std::string &) { return uptimeMs() < 5 * 60 * MINUTE ? answer : ACCEPT; };
        std::function<void()> hold = [&] {
            if (uptimeMs() / 1000 != 60 * 60) return;
            CHECK(published.recordsSetAside == REFUSED_LIMIT && published.readingsBlocked && !published.durableWaiting);
            CHECK(ack.day == last.day && ack.index == last.slot);
            CHECK(station.offered[ids[16]] >= 4 && station.offered[ids[16]] <= 5 && !station.offered.count(ids[17]));
        };
        station.tick = hold;
        run(6 * 60 + 30);
        CHECK(station.change == TransportSwitch::Stay && station.accepted.size() == 24); // the stream; the list follows
        run(8 * 60 + 30);
        CHECK(deliveredOnce(ids) && !published.recordsSetAside && !published.readingsBlocked);

        // While the stream is held, the list is still offered. One acceptance makes room.
        newStation(gas, "held, list goes on");
        ids = backlog(20);
        station.decide = [=](const std::string &id) { return id == ids[3] && uptimeMs() > 60 * MINUTE ? ACCEPT : answer; };
        run(5 * 60);
        CHECK(station.accepted.size() == 1 && station.accepted[ids[3]] == 1 && published.recordsSetAside == REFUSED_LIMIT);
        CHECK(ack.day == place(16, 20).day && ack.index == place(16, 20).slot && published.readingsBlocked);
        CHECK(station.offered[ids[16]] > 10 && station.offered[ids[17]] >= 3 && station.change == TransportSwitch::Stay);
    }
}
// Single conflicts between good records never stop the stream.
void conflictsMakeRoom() {
    for (bool gas : {false, true}) {
        newStation(gas, "every second record in conflict");
        auto ids = backlog(80);
        std::set<unsigned> odd;
        for (unsigned i = 1; i < 80; i += 2) odd.insert(i);
        refuse(ids, odd);
        run(30);
        CHECK(deliveredOnce(ids, odd) && published.recordsSetAside == REFUSED_LIMIT && !published.readingsBlocked);
        for (unsigned i : odd) CHECK(station.offered[ids[i]] == 1);
        CHECK(refusedRecords.find(place(79, 80).day, uint8_t(place(79, 80).slot)) == 15);
        CHECK(refusedRecords.find(place(49, 80).day, uint8_t(place(49, 80).slot)) == 0);

        // Another refusal never makes room, whatever was accepted.
        newStation(gas, "every second record invalid");
        ids = backlog(80);
        refuse(ids, odd, INVALID);
        run(30);
        CHECK(published.recordsSetAside == REFUSED_LIMIT && published.readingsBlocked && station.accepted.size() == 17);
        CHECK(ack.day == place(32, 80).day && ack.index == place(32, 80).slot);

        // One acceptance pays for one place, not for all that follow.
        newStation(gas, "one good record, then conflicts");
        ids = backlog(40);
        station.decide = [ids](const std::string &id) { return id == ids[0] ? ACCEPT : CONFLICT; };
        run(30);
        CHECK(published.readingsBlocked && published.recordsSetAside == REFUSED_LIMIT && !station.offered.count(ids[19]));
        CHECK(ack.day == place(17, 40).day && ack.index == place(17, 40).slot);

        // Known corner: a full list, a restart, and the next record is a conflict.
        newStation(gas, "full, restart, conflict");
        ids = backlog(20);
        std::set<unsigned> all;
        for (unsigned i = 0; i < 20; ++i) all.insert(i);
        refuse(ids, all);
        run(5);
        CHECK(published.readingsBlocked);
        boot();
        run(30);
        CHECK(published.readingsBlocked && published.recordsSetAside == REFUSED_LIMIT && station.accepted.empty());
        CHECK(station.offered[ids[0]] == 2 && station.offered[ids[15]] == 2 && !station.offered.count(ids[17]));
    }
}
// Power cuts, damage and failed writes.
void listAndPositionFiles() {
    for (bool gas : {false, true}) {
        // The list is written, the position is not.
        for (bool later : {false, true}) {
            newStation(gas, later ? "cut before the position, accepted" : "cut before the position, refused");
            auto ids = backlog(20);
            refuse(ids, {6});
            std::map<std::string, std::string> position;
            station.tick = [&] { if (!station.offered.count(ids[6])) position = files(false); };
            run(5);
            CHECK(published.recordsSetAside == 1);
            restore(position);
            boot();
            station.tick = nullptr;
            if (later) station.decide = [](const std::string &) { return ACCEPT; };
            run(5);
            CHECK(published.recordsSetAside == (later ? 0 : 1) && ack.day == place(19, 20).day && ack.index == place(19, 20).slot);
            CHECK(station.accepted[ids[6]] == (later ? 1u : 0u));
            for (const auto &id : ids) CHECK(id == ids[6] || station.accepted[id]);
            boot();
            run(5);
            CHECK(published.recordsSetAside == (later ? 0 : 1));
        }
        // The second write of the list is cut off: the first list and the position are intact.
        newStation(gas, "cut in the list");
        auto ids = backlog(20);
        refuse(ids, {3, 8});
        std::map<std::string, std::string> position;
        station.tick = [&] { if (!station.offered.count(ids[8])) position = files(false); };
        run(5);
        CHECK(published.recordsSetAside == 2);
        restore(position);
        writeFile(refusedPath(refusedRecords.bank), "IREF");
        boot();
        station.tick = nullptr;
        run(5);
        CHECK(published.recordsSetAside == 2 && deliveredOnce({ids.begin(), ids.begin() + 8}, {3}) && !station.accepted[ids[8]]);

        // Both files damaged: the uploads go on with an empty list.
        rowName += ", both damaged";
        for (bool bank : {false, true}) writeFile(refusedPath(bank), "damaged");
        boot();
        run(5);
        CHECK(!published.recordsSetAside && published.cursorVerified);
        const unsigned slot = gas ? 2 : 5;
        store(slot);
        station.booted = (gas ? flow_meter::hourAt(DAY, slot) : captureTarget(DAY, slot)) + 300;
        boot();
        station.decide = [](const std::string &) { return CONFLICT; };
        run(5);
        CHECK(published.recordsSetAside == 1 && published.setAsideOldestDay == DAY);

        // The list cannot be written: the record is not passed.
        newStation(gas, "list not saved");
        ids = backlog(20);
        refuse(ids, {6});
        station.decide = [ids](const std::string &id) {
            testLockBusy = id == ids[6] && uptimeMs() < 3 * MINUTE;
            return id == ids[6] ? CONFLICT : ACCEPT;
        };
        station.tick = [&] {
            if (uptimeMs() / 1000 == 60) CHECK(ack.index == place(5, 20).slot && !station.offered.count(ids[7]));
        };
        run(20);
        CHECK(published.recordsSetAside == 1 && deliveredOnce(ids, {6}) && station.change == TransportSwitch::Stay);
        boot();
        station.tick = nullptr;
        testLockBusy = false;
        run(5);
        CHECK(published.recordsSetAside == 1);
    }
}
// The list cannot be read now. Good records go out, and a refusal waits, because
// a list that is written now would replace the entries that nobody knows.
void listNotReadable() {
    for (bool gas : {false, true}) {
        newStation(gas, "list not readable");
        auto ids = backlog(6);
        refuse(ids, {1});
        run(5);
        CHECK(published.recordsSetAside == 1 && deliveredOnce(ids, {1}));
        const auto list = files(true);
        const Place first = place(5, 6), next{first.day, first.slot + 1}, last{first.day, first.slot + 2};
        for (const Place &p : {next, last}) {
            store(p.slot, p.day);
            ids.push_back(recordId(p.slot, p.day));
        }
        station.booted = (gas ? flow_meter::hourAt(last.day, last.slot) : captureTarget(last.day, last.slot)) + 300;
        boot();
        testNoAnswer = "refused";
        refuse(ids, {1, 7});
        station.tick = [&] {
            if (uptimeMs() < 5 * MINUTE || testNoAnswer.empty()) return;
            CHECK(station.accepted[ids[6]] == 1 && ack.day == next.day && ack.index == next.slot);
            CHECK(station.offered[ids[7]] == 1 && published.readingsBlocked && !published.recordsSetAside);
            CHECK(!published.durableWaiting && files(true) == list);
            testNoAnswer.clear();
        };
        run(8); // the list can be read again: no need to wait for the next slow attempt
        CHECK(published.recordsSetAside == 2 && !published.readingsBlocked && station.offered[ids[1]] == 2);
        CHECK(ack.day == last.day && ack.index == last.slot && station.change == TransportSwitch::Stay);
    }
}
// What the list outlives: a new card, the other kind of meter, a clock that is wrong.
void listAndItsStation() {
    for (bool gas : {false, true}) {
        newStation(gas, "new card");
        auto ids = backlog(20);
        refuse(ids, {4});
        run(5);
        const auto list = files(true);
        boot();
        station.decide = [](const std::string &) { return ACCEPT; };
        snprintf(binding.meter, sizeof(binding.meter), "meter-02");
        fingerprint = bindingFingerprint(binding);
        run(5);
        CHECK(!published.recordsSetAside && deliveredOnce(ids)); // the others are not sent to the new card

        // The other kind of meter has its own list and leaves this one alone.
        restore(list);
        rowName += ", other meter";
        station.gas = !gas;
        boot();
        CHECK(files(true) != list);
        run(5);
        CHECK(!published.recordsSetAside);
        station.gas = gas;
        boot();
        CHECK(files(true) == list);

        // A clock that is far ahead removes nothing. The record is offered when the clock is right.
        newStation(gas, "wrong clock");
        ids = backlog(20);
        refuse(ids, {4});
        run(5);
        boot();
        station.ahead = 100 * 86400;
        run(60);
        CHECK(published.recordsSetAside == 1 && station.offered[ids[4]] == 1);

        // A clock that is behind: the record lies in its future, so it waits and stays in the list.
        rowName += ", behind";
        boot();
        station.ahead = 0;
        const Place newest = place(19, 20);
        store(newest.slot + 1, newest.day);
        const std::string next = recordId(newest.slot + 1, newest.day);
        station.booted = (gas ? flow_meter::hourAt(newest.day, newest.slot + 1) : captureTarget(newest.day, newest.slot + 1)) + 300;
        station.decide = [=](const std::string &id) { return id == next ? CONFLICT : ACCEPT; };
        run(5);
        CHECK(published.recordsSetAside == 1 && station.offered[next] == 1 && station.accepted[ids[4]] == 1);
        boot();
        station.ahead = uint32_t(-2 * 86400);
        station.decide = [](const std::string &) { return ACCEPT; };
        run(30);
        CHECK(published.recordsSetAside == 1 && station.offered[next] == 1);
        boot();
        station.ahead = 0;
        run(5);
        CHECK(!published.recordsSetAside && station.accepted[next] == 1);

        // After a start the active day is an older copy without the record, which the file still holds.
        if (!gas) {
            newStation(gas, "older copy of the day");
            ids = backlog(20);
            refuse(ids, {19});
            run(5);
            const CaptureDay full = station.power.rbegin()->second;
            station.power.rbegin()->second.points[place(19, 20).slot] = MeterCapture{};
            boot();
            run(5);
            CHECK(published.recordsSetAside == 1 && station.offered[ids[19]] == 1);
            station.power.rbegin()->second = full;
            station.decide = [](const std::string &) { return ACCEPT; };
            run(25);
            CHECK(!published.recordsSetAside && station.accepted[ids[19]] == 1);
        }

        // The archive has given the day away: the entry leaves the list.
        newStation(gas, "day no longer stored");
        ids = backlog(60);
        refuse(ids, {0, 59});
        run(10);
        CHECK(published.recordsSetAside == 2 && published.setAsideOldestDay == place(0, 60).day);
        forget(place(0, 60).day);
        boot();
        run(5);
        CHECK(published.recordsSetAside == 1 && station.offered[ids[0]] == 1 && station.offered[ids[59]] == 2);
    }
    // The warning before the retention ends counts from the oldest record that is still open.
    newStation(true, "retention warning");
    store(1, DAY - 58);
    store(1);
    const std::string old = recordId(1, DAY - 58);
    station.decide = [old](const std::string &id) { return id == old ? CONFLICT : ACCEPT; };
    run(5);
    CHECK(ack.day == DAY && published.backfillNearLimit && published.backfillDaysBehind == 58);
}
// The wait for a path starts again with every answer.
void waitAfterARefusal() {
    for (bool gas : {false, true}) {
        newStation(gas, "wait after a refusal");
        const auto ids = backlog(2);
        station.decide = [ids](const std::string &id) {
            if (uptimeMs() < 5 * MINUTE) return "IOT_NOT_CONFIGURED";
            if (id == ids[0]) return CONFLICT;
            return uptimeMs() < 9 * MINUTE ? "IOT_NOT_CONFIGURED" : ACCEPT;
        };
        run(20);
        CHECK(station.accepted[ids[1]] == 1 && station.change == TransportSwitch::Stay);
    }
}

// The saved meter mode does not match the card: heartbeats only, and no LoRa turn.
void otherMeterMode() {
    for (bool gas : {false, true}) {
        const char *const REASON = "active_meter_profile_mismatch";
        newStation(gas, "other meter mode");
        auto ids = backlog(3);
        station.saved = 0;
        station.tick = [&] {
            if (uptimeMs() < 3000) return;
            CHECK(!gasLiveUntil && !pendingManualUTC && !hasOutstandingLive && !published.durableWaiting);
            CHECK(published.profileBlocked && !strcmp(published.error, REASON) && published.phase == 4);
        };
        run(45);
        CHECK(station.offered.empty() && station.contacts.size() >= 40 && station.contacts.size() <= 46);
        CHECK(station.change == TransportSwitch::Stay && published.heartbeatAccepted == station.contacts.size());

        // The operator selects the mode of the card: everything goes out at once.
        station.tick = [&] { if (uptimeMs() > 10 * MINUTE) station.saved = -1; };
        boot();
        run(20);
        CHECK(deliveredOnce(ids) && !published.profileBlocked && station.change == TransportSwitch::Stay);
        CHECK(station.lastOffer[ids[0]] < 11 * MINUTE);

        // The mode is changed while a record waits for an answer.
        newStation(gas, "mode changed while a record waits");
        ids = backlog(3);
        station.decide = [](const std::string &) { return "IOT_NOT_CONFIGURED"; };
        station.tick = [&] { if (uptimeMs() > 5 * MINUTE) station.saved = 0; };
        run(45);
        CHECK(station.change == TransportSwitch::Stay && !published.durableWaiting && station.accepted.empty());

        // The website is away: this is still a reason for the other path.
        newStation(gas, "other meter mode, no website");
        station.saved = 0;
        station.heartbeats = false;
        run(45);
        CHECK(station.change != TransportSwitch::Stay && station.changedAt < 11 * MINUTE);
        CHECK(!strcmp(status.error, REASON) && status.heartbeatError[0]);

        // The wait after a refusal, a rate limit or a lack of memory holds as in the normal state.
        for (int http : {409, 429, 0}) {
            newStation(gas, "other meter mode, refused");
            station.saved = 0;
            run(1);
            const unsigned before = requests;
            website = nullptr;
            answer = Answer{};
            answer.http = http;
            answer.body = http == 409 ? error(CONFLICT) : "";
            answer.retryAfter = http == 429 ? "600" : nullptr;
            answer.transport = http ? ESP_OK : ESP_ERR_NO_MEM;
            const uint64_t start = uptimeMs();
            CHECK(!transmitHeartbeat(websiteUTC()) && requests == before + 1);
            station.contacts.clear();
            website = stationWebsite;
            station.until = start + 30 * MINUTE;
            try { worker(nullptr); } catch (const EndOfRun &) {}
            website = nullptr;
            CHECK(!station.contacts.empty());
            const uint64_t wait = station.contacts.empty() ? 0 : station.contacts[0] - start;
            CHECK(wait >= (http == 409 ? 15 * MINUTE : http == 429 ? 10 * MINUTE : 30000) && wait < 17 * MINUTE);
        }

        // A LoRa turn sends nothing over HTTPS.
        newStation(gas, "other meter mode, LoRa turn");
        station.saved = 0;
        suspendedForLoRa = true;
        run(20);
        suspendedForLoRa = false;
        CHECK(station.contacts.empty());

        // A new clock revision asks for the time of the website at once and keeps its answer.
        newStation(gas, "other meter mode, clock change");
        station.saved = 0;
        changeClockAt(90 * 1000);
        run(3);
        CHECK(station.contacts.size() == 4 && published.clockSkewRevision == 2 && rawSkewKnown);

        // No mode at all: nothing is sent.
        newStation(gas, "no meter mode");
        backlog(3);
        station.saved = 1;
        run(20);
        CHECK(station.contacts.empty() && station.offered.empty() && !strcmp(status.error, "waiting_for_meter_mode"));

        // The meter that is read decides which window stays free of uploads.
        unsigned inside = 0;
        for (uint32_t shift = 0; shift < 60; shift += 10) {
            newStation(gas, "other meter mode, window");
            station.saved = 0;
            station.booted = captureTarget(DAY, 5) - 120 - shift;
            run(5);
            CHECK(station.contacts.size() >= 4);
            for (uint64_t at : station.contacts) inside += checkpointWindowProtected(station.booted + uint32_t(at / 1000));
        }
        CHECK(gas ? !inside : inside > 0);
    }
}

// Somebody watches the page the whole time. Live values that fail must not take
// the turn of the stored hours, whatever the website answers to them.
void watchedStation() {
    for (const char *live : {static_cast<const char *>(nullptr), ACCEPT, "IOT_NOT_CONFIGURED", SILENT, "INVALID_IOT_EVENT"}) {
        newStation(true, !live ? "not watched" : live == ACCEPT ? "watched" : live == SILENT ? "watched, live values without an answer" : live);
        const auto ids = backlog(6);
        station.live = live;
        run(240);
        CHECK(live ? station.liveTries > 0 : !station.liveTries);
        CHECK(deliveredOnce(ids));
        CHECK(station.change == adaptive::TransportSwitch::Stay && !published.durableWaiting);
        // The website asks for a heartbeat every 15 s. The answers to live values renew
        // the lease too, so while they are accepted one in 45 s is enough.
        newStation(true, "heartbeats of a watched station");
        station.live = live;
        station.beat = 15;
        run(60);
        const size_t beats = station.contacts.size();
        if (live == ACCEPT) CHECK(beats >= 70 && beats <= 90);
        else CHECK(beats >= 190);
    }
}

// One byte every 5.9 s never reaches the limit of a single read. The whole
// request has a limit, so the task is free again and asks once more.
void drippingServer() {
    for (bool inHandshake : {true, false}) for (int kind = 0; kind < 3; ++kind) {
        rowName = std::string("a byte every 5.9 s in the ") + (inHandshake ? "handshake " : "answer ") + std::to_string(kind);
        reset(true);
        Answer a;
        a.http = 200;
        (inHandshake ? a.dripHandshake : a.dripAnswer) = 2400;
        play(a);
        if (kind == 0) CHECK(!transmitHeartbeat(1766448000));
        else CHECK(send(kind == 1 ? STORED : WATCHED) == Sent::Failed);
        CHECK(requests == 1 && uptimeMs() - NOW >= RequestClock::LIMIT_MS && uptimeMs() - NOW <= RequestClock::LIMIT_MS + 6000);
        CHECK(requestClock.stopped && strstr(status.error, inHandshake ? "tls_handshake_failed" : "transport_failed"));
        // The same wait as after any request without an answer.
        CHECK((kind == 2 ? liveRetry : kind ? readingRetry : heartbeatRetry).at == uptimeMs() + 5000 + JITTER);
        // The next request has its own time.
        Answer good;
        good.http = 200;
        good.body = "{\"event_type\":\"heartbeat\",\"device_id\":\"station-01\"}";
        play(good);
        CHECK(transmitHeartbeat(1766448070) && !requestClock.stopped && requestClock.end - requestClock.start == REQUEST_MS);
    }
}

// The time of the website belongs to the moment when it got the request. A slow
// handshake is not a clock that is wrong.
void clockAfterASlowHandshake() {
    for (bool gas : {false, true}) for (unsigned slow : {0u, 1u, 3u, 7u}) {
        rowName = "handshake of " + std::to_string(slow * 5900) + " ms";
        reset(gas);
        Answer a;
        a.http = 200;
        a.dripHandshake = slow;
        const uint32_t station = 1766448000, site = station + (slow * 5900 + REQUEST_MS / 2 + 999) / 1000;
        char text[21];
        utcText(site, text);
        a.body = std::string("{\"event_type\":\"heartbeat\",\"device_id\":\"station-01\",\"server_time\":\"") + text + "\"}";
        play(a);
        CHECK(transmitHeartbeat(station) && status.clockSkewKnown && std::abs(status.clockSkewSeconds) <= 1);
        CHECK(status.rawClockSkewKnown && std::abs(status.rawClockSkewSeconds) <= 1 && status.lastHeartbeatUTC == station);
    }
}

// The names in the root folder, for the search of the newest checkpoint day.
void folderNames() {
    rowName = "names in the folder";
    const StationFiles files;
    const uint8_t byte = 1;
    for (const char *path : {"/c20001.bin", "/c20002.bin"}) CHECK(files.write(FilePath(path), &byte, 1));
    std::set<std::string> found;
    CHECK(files.names([&](const char *name) { found.insert(name); return true; }));
    CHECK(found.count("c20001.bin") && found.count("c20002.bin"));
    unsigned seen = 0;
    CHECK(files.names([&](const char *) { return ++seen < 2; }) && seen == 2);
    for (const char *path : {"/c20001.bin", "/c20002.bin"}) CHECK(files.remove(FilePath(path)));
    const std::string mount = testMount;
    testMount += "/absent";
    CHECK(!files.names([](const char *) { return true; })); // not taken for an empty folder
    testMount = mount;
}

// Without an argument all parts run. With a number only that part runs, in a
// folder of its own, so that several can run at the same time.
int main(int argc, char **argv) {
    void (*const PARTS[])() = {heartbeats, readings, trends, pathAfterRefusal, recordFromTheFuture, setAsideInABacklog,
                               setAsideAfterARestart, fullList, conflictsMakeRoom, listAndPositionFiles, listNotReadable,
                               listAndItsStation, waitAfterARefusal, otherMeterMode, watchedStation, folderNames, drippingServer,
                               clockAfterASlowHandshake};
    const int count = int(sizeof(PARTS) / sizeof(PARTS[0])), only = argc > 1 ? atoi(argv[1]) : -1;
    if (only >= count) return 2;
    if (only >= 0) testMount += std::to_string(only);
#ifdef _WIN32
    _fmode = _O_BINARY;
    _mkdir("tmp");
    _mkdir(testMount.c_str());
#else
    mkdir("tmp", 0755);
    mkdir(testMount.c_str(), 0755);
#endif
    for (int i = 0; i < count; ++i) if (only < 0 || only == i) PARTS[i]();
    if (failed) { printf("%u checks failed\n", failed); return 1; }
    puts("Uplink answer tests passed");
}
#endif
