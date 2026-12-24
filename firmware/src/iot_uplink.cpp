// SPDX-License-Identifier: GPL-3.0-only
// Development-only, opt-in HTTPS uplink. Existing CRC-verified captures are the
// durable source; the small dual-bank cursor is advanced only on server ACK.
#include <atomic>
#include "iot_uplink.h"
#include "heap_gate.h"
#include "server_answer.h"
#include "request_clock.h"
#include "uplink_cursor.h"
#include "refused_records.h"
#include "uplink_policy.h"
#include "capture_archive.h"
#include "station_files.h"
#include "adaptive_lora_sender.h"
#include "flow_archive.h"
#include "gas_trend_archive.h"
#include "iot_gas_ack.h"
#include "iot_contract.h"
#include "clock_skew.h"
#include "iot_provision.h"
#include "iot_archive_path.h"
#include "iot_tls_diagnostics.h"
#include "adaptive_lora_sender.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <esp_system.h>
#include <esp_err.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <Preferences.h>
#include <sdkconfig.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <strings.h>

// A positive build marker proves that this translation unit saw the private
// local header. Neither the marker nor /api/status exposes credentials.
#if defined(__has_include)
# if __has_include("../include/iot_credentials.local.h")
#  include "../include/iot_credentials.local.h"
#  define IOT_LOCAL_HEADER_PRESENT 1
# else
#  define IOT_LOCAL_HEADER_PRESENT 0
# endif
#else
# define IOT_LOCAL_HEADER_PRESENT 0
#endif
#ifndef IOT_DEV_ENABLED
#define IOT_DEV_ENABLED 0
#endif
#ifndef IOT_DEV_ENDPOINT
#define IOT_DEV_ENDPOINT ""
#endif
#ifndef IOT_DEV_DEVICE_ID
#define IOT_DEV_DEVICE_ID ""
#endif
#ifndef IOT_DEV_METER_ID
#define IOT_DEV_METER_ID ""
#endif
#ifndef IOT_DEV_METER_PROFILE
#define IOT_DEV_METER_PROFILE ""
#endif
#ifndef IOT_DEV_BEARER
#define IOT_DEV_BEARER ""
#endif
#if defined(IOT_EXPECT_LOCAL_PROVISION) && IOT_EXPECT_LOCAL_PROVISION && !IOT_LOCAL_HEADER_PRESENT
#error "Local IoT credential header was found by PlatformIO but not included by firmware/src/iot_uplink.cpp"
#endif
#if IOT_DEV_ENABLED && (!defined(CONFIG_MBEDTLS_CERTIFICATE_BUNDLE) || !CONFIG_MBEDTLS_CERTIFICATE_BUNDLE)
#error "IoT HTTPS requires CONFIG_MBEDTLS_CERTIFICATE_BUNDLE=y (TLS verification cannot be disabled)"
#endif
#if IOT_DEV_ENABLED && (!defined(CONFIG_ESP_HTTP_CLIENT_ENABLE_HTTPS) || !CONFIG_ESP_HTTP_CLIENT_ENABLE_HTTPS)
#error "IoT HTTPS requires CONFIG_ESP_HTTP_CLIENT_ENABLE_HTTPS=y"
#endif
#if IOT_DEV_ENABLED && !defined(CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC)
#error "IoT HTTPS requires the internal Mbed TLS allocator on Heltec"
#endif
#if IOT_DEV_ENABLED
static_assert(-MBEDTLS_ERR_SSL_ALLOC_FAILED==0x7F00,"Unexpected Mbed TLS allocation failure code");
#endif

namespace fort { namespace iot {
namespace {
inline uint64_t uptimeMs(){return uint64_t(esp_timer_get_time()/1000LL);}
constexpr char builtEndpoint[]=IOT_DEV_ENDPOINT;
// A USB-provisioned override replaces the compiled URL and, when present,
// the public CA bundle with one private root (see storeSiteOverride).
char siteEndpoint[256]={},siteCa[SITE_CA_MAX+1]={};
const char *endpoint=builtEndpoint;
std::atomic<bool> probeRequested{false};
constexpr char token[]=IOT_DEV_BEARER;
constexpr char deviceId[]=IOT_DEV_DEVICE_ID;
constexpr char meterId[]=IOT_DEV_METER_ID;
constexpr char meterProfile[]=IOT_DEV_METER_PROFILE;
// The 60-second authenticated heartbeat remains independent of telemetry.
constexpr uint32_t MIN_SEND_PERIOD_MS=2100; // well below website's 120/min quota
constexpr uint32_t BACKFILL_DAYS=30;
TaskHandle_t uplinkTask=nullptr; // set once at boot
constexpr char ACK_A[]="/iot_ack_a.bin",ACK_B[]="/iot_ack_b.bin";
constexpr char GAS_ACK_A[]="/iot_gas_ack_a.bin",GAS_ACK_B[]="/iot_gas_ack_b.bin";
constexpr char REFUSED_A[]="/iot_refused_a.bin",REFUSED_B[]="/iot_refused_b.bin";
constexpr char GAS_REFUSED_A[]="/iot_gas_refused_a.bin",GAS_REFUSED_B[]="/iot_gas_refused_b.bin";
std::atomic<bool> suspendedForLoRa{false};
struct Input {
  CaptureDay active{},previous{};
  bool durable=false,station=false,clock=false,live=false,currentValid=false;
  uint32_t utc=0,liveCapturedUTC=0;
  double liveEnergy=0,liveCurrentA=0;
  uint8_t profile=0;
  FlowInput flow{};
};
struct Response {
  char body[RESPONSE_BODY_BYTES]={};
  size_t used=0;
  uint32_t retrySeconds=0;
  int httpStatus=0;
  bool overflow=false;
};
struct PostResult {
  int http=0;
  int32_t transportError=0,socketErrno=0,tlsError=0,tlsFlags=0;
  bool deferred=false; // not started for a local reason; nothing was sent
  bool memory=false;   // started, and memory ran out before an answer
};
QueueHandle_t incoming=nullptr,statusQ=nullptr;
SemaphoreHandle_t filesystem=nullptr;
bool mounted=false,ready=false;
Binding binding{};
Status status{};
Cursor ack{};
RefusedRecords refusedRecords;
bool refusedKnown=false;    // the files of refusedRecords were read
bool offeringRefused=false; // the queued stored record comes from refusedRecords
uint32_t fingerprint=0;
uint32_t bootId=0,liveSequence=0,lastSend=0,lastLive=0;
// 64-bit monotonic deadlines must not revive after millis() wraps or a long
// offline outage. The selected UTC source supplies capture and TLS time.
// Live values have their own retry state: a stored record that fails does not
// silence them, and one that is accepted does not end the wait of the other.
RetryState readingRetry,liveRetry,heartbeatRetry;
PositionRetry positionRetry;
uint64_t serverRateLimitUntil=0,localRetryAt=0;
uint32_t pendingManualUTC=0,outstandingManualUTC=0,servedManualUTC=0,refusedManualUTC=0;
uint64_t outstandingCreatedAt=0;
uint32_t lastHeartbeatAttempt=0;
uint32_t observedClockRevision=0; // station clock changes seen by the worker
uint32_t gasHeartbeatSeconds=GAS_HEARTBEAT_DEFAULT,gasLiveSeconds=GAS_LIVE_DEFAULT;
uint32_t gasLiveUntil=0,lastGasLiveAttempt=0;
uint64_t gasLiveAcceptedAt=0;
Event outstandingLive{};
bool hasOutstandingLive=false;
bool heartbeatAcceptedThisBoot=false,rawSkewKnown=false;
// A confirmed refusal holds only its own stream and is retried slowly.
// status.readingsBlocked and status.heartbeatBlocked mirror `held`.
Refusal durableRefusal,heartbeatRefusal;
bool readingAuthPaused=false;
int64_t rawSkew=0;

void report(const char *reason,uint8_t phase,int http=0){
  status.phase=phase;status.httpStatus=http;
  snprintf(status.error,sizeof(status.error),"%s",reason?reason:"");
  if(statusQ)xQueueOverwrite(statusQ,&status);
}
void reportClockHold(){
  const char *reason=heartbeatAcceptedThisBoot&&rawSkewKnown?
    "clock_ahead_of_website":"clock_reference_unknown";
  if(strcmp(status.error,reason))report(reason,3);
}
void reportAck(){
  status.lastAckDay=ack.day;status.lastAckSlot=ack.index;
  if(statusQ)xQueueOverwrite(statusQ,&status);
}
void reportRefused(){
  status.recordsSetAside=refusedRecords.count;status.setAsideOldestDay=refusedRecords.oldestDay();
  if(statusQ)xQueueOverwrite(statusQ,&status);
}
// Pure validator shared with native regressions. No secret values are logged.
const char *provisionIssue(){
  return validateProvision(IOT_DEV_ENABLED!=0,binding,token,endpoint,
                           IOT_LOCAL_HEADER_PRESENT!=0);
}
unsigned cursorSlots(){return gasBinding(binding)?flow_meter::HOURS_PER_DAY:CAPTURE_COUNT;}
const char *cursorPath(bool bank){
  if(gasBinding(binding))return bank?GAS_ACK_B:GAS_ACK_A;
  return bank?ACK_B:ACK_A;
}
// False: a file cannot be read now, ask again. An older position would send
// records again. Kept out of worker(), whose frame lies below every TLS call.
__attribute__((noinline)) bool loadCursor(){
  if(xSemaphoreTake(filesystem,pdMS_TO_TICKS(200))!=pdTRUE)return false;
  StationFiles files;
  const char *const paths[2]={cursorPath(false),cursorPath(true)};
  const CursorOrigin origin=findCursor(files,paths,cursorSlots(),fingerprint,ack);
  xSemaphoreGive(filesystem);
  if(!settled(origin))return false;
  if(origin==CursorOrigin::OtherRegistration)
    Serial.printf("[IoT] upload position kept from another registration: day=%lu slot=%u\n",(unsigned long)ack.day,unsigned(ack.index));
  if(origin==CursorOrigin::Lost)
    Serial.println("[IoT] no usable upload position; starting with the oldest stored record");
  status.cursorVerified=true;
  reportAck();return true;
}
bool saveCursor(uint32_t day,uint8_t index){
  const Cursor next=nextCursor(ack,day,index,fingerprint);
  uint8_t bytes[CURSOR_SIZE],verified[CURSOR_SIZE];
  cursorBytes(next,bytes);
  const char *path=cursorPath(next.bank);
  if(xSemaphoreTake(filesystem,pdMS_TO_TICKS(200))!=pdTRUE)return false;
  StationFiles files;
  Cursor parsed;
  const bool ok=writeChecked(files,FilePath(path),bytes,verified,sizeof(bytes))&&decodeCursor(verified,cursorSlots(),parsed);
  xSemaphoreGive(filesystem);
  if(!ok)return false;
  ack=next;status.cursorVerified=true;reportAck();return true;
}
const char *refusedPath(bool bank){
  if(gasBinding(binding))return bank?GAS_REFUSED_B:GAS_REFUSED_A;
  return bank?REFUSED_B:REFUSED_A;
}
// False: ask again. Until then accepted records go on, and a refusal holds the
// stream, because a new list would replace entries that nobody has read.
__attribute__((noinline)) bool loadRefused(){
  if(xSemaphoreTake(filesystem,pdMS_TO_TICKS(200))!=pdTRUE)return false;
  StationFiles files;
  const char *const paths[2]={refusedPath(false),refusedPath(true)};
  const RefusedOrigin origin=findRefused(files,paths,cursorSlots(),refusedRecords);
  xSemaphoreGive(filesystem);
  if(origin==RefusedOrigin::Busy)return false;
  if(origin==RefusedOrigin::Lost)
    Serial.println("[IoT] the list of refused records is damaged; starting with an empty list");
  refusedKnown=true;durableRefusal.at=0;
  if(refusedRecords.count)
    Serial.printf("[IoT] %u refused records are set aside; they are offered again\n",unsigned(refusedRecords.count));
  reportRefused();return true;
}
// Writes the older file. After a failure the list stays dirty and the newer file is intact.
__attribute__((noinline)) bool saveRefused(){
  reportRefused();
  if(!refusedRecords.dirty)return true;
  uint32_t sequence=refusedRecords.sequence+1;
  if(!sequence)sequence=1;
  const uint8_t bank=refusedRecords.bank^1;
  uint8_t bytes[REFUSED_SIZE],verified[REFUSED_SIZE];
  refusedBytes(refusedRecords,sequence,bytes);
  if(xSemaphoreTake(filesystem,pdMS_TO_TICKS(200))!=pdTRUE)return false;
  StationFiles files;
  const bool ok=writeChecked(files,FilePath(refusedPath(bank)),bytes,verified,sizeof(bytes));
  xSemaphoreGive(filesystem);
  if(!ok)return false;
  refusedRecords.sequence=sequence;refusedRecords.bank=bank;refusedRecords.dirty=false;
  return true;
}
FileRead readArchive(uint32_t day,CaptureDay &out){
  if(!mounted||xSemaphoreTake(filesystem,pdMS_TO_TICKS(100))!=pdTRUE)return FileRead::Unreadable;
  uint8_t bytes[CAPTURE_RECORD_SIZE];
  StationFiles files;
  const FileRead result=readCaptureArchive(files,day,bytes,out);
  xSemaphoreGive(filesystem);
  return result;
}
bool receiptMatches(const Response &response,const Event &event){
  if(response.overflow||!response.used)return false;
  JsonDocument doc;
  if(deserializeJson(doc,response.body, response.used))return false;
  const char *id=doc["event_id"] | "";
  return strcmp(id,event.id)==0;
}
// The website heartbeat ACK is separate from event_id receipt semantics.
bool heartbeatReceiptMatches(const Response &response,int http){
  if(response.overflow||!response.used||http!=200)return false;
  JsonDocument doc;
  if(deserializeJson(doc,response.body,response.used)||!doc.is<JsonObject>())return false;
  const char *kind=doc["event_type"] | "";
  const char *device=doc["device_id"] | "";
  return heartbeatAckFields(http,kind,device,binding);
}

void applyGasWatch(const GasAck &reply,uint32_t utc){
  gasLiveUntil=reply.until;
  gasLiveSeconds=reply.interval;
  status.gasLive.liveUntilUTC=reply.until;
  status.gasLive.liveIntervalSeconds=reply.interval;
  if(reply.until)status.gasLive.liveLeaseSeenUTC=utc;
}

bool gasLiveReceiptMatches(const Response &response,int http,uint32_t utc){
  GasAck reply;
  if(response.overflow||!decodeGasAck(response.body,response.used,http,GasAckKind::Live,binding,reply))
    return false;
  applyGasWatch(reply,utc);
  return true;
}
RequestClock requestClock;              // of the running or the last request
TaskHandle_t requestTask=nullptr;       // the only task that has one
esp_err_t onHttp(esp_http_client_event_t *event){
  if(event->event_id==HTTP_EVENT_ON_CONNECTED)requestClock.handshakeDone(uptimeMs());
  Response *r=static_cast<Response*>(event->user_data);
  if(!r)return ESP_OK;
  if(event->event_id==HTTP_EVENT_ON_DATA&&event->data_len>0){
    const size_t n=size_t(event->data_len);
    if(r->used+n>=sizeof(r->body))r->overflow=true;
    else{memcpy(r->body+r->used,event->data,n);r->used+=n;r->body[r->used]=0;}
  }
  if(event->event_id==HTTP_EVENT_ON_HEADER&&event->header_key&&event->header_value&&
     !strcasecmp(event->header_key,"Retry-After")){
    char *end=nullptr;unsigned long seconds=strtoul(event->header_value,&end,10);
    if(end!=event->header_value&&!*end)r->retrySeconds=uint32_t(std::min(seconds,900UL));
  }
  return ESP_OK;
}
// The no-data probe uses GET on the same HTTPS origin with NO bearer and NO
// payload. A 405 response proves only HTTPS routing, not device authorization.
bool lastDeferred=false; // the last request started no session
bool outOfMemory(const PostResult &r){
  return !r.http&&noReplyCause(r.deferred,r.tlsFlags!=0,tlsAllocationFailure(r.tlsError),
                               r.transportError==ESP_ERR_NO_MEM)==NoReply::Memory;
}
// One line for each request: which step takes the time, or in which one it ended.
// Formatted here, because Serial.printf() takes heap for a long line.
__attribute__((noinline)) void logRequest(const char *kind,int http){
  char steps[80],line[144];
  requestClock.text(steps,sizeof(steps));
  snprintf(line,sizeof(line),"[Upload] %s http=%d %lu ms: %s ms%s",kind,http,
           (unsigned long)(requestClock.end-requestClock.start),steps,requestClock.stopped?", time limit":"");
  Serial.println(line);
}
PostResult request(const Event *event,Response &response,const char *kind){
  PostResult result{};
  lastDeferred=false;
  if(event){
    status.freeHeapBeforePost=esp_get_free_heap_size();
    const uint32_t internal=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    const uint32_t external=MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT;
    status.internalFreeBeforePost=heap_caps_get_free_size(internal);
    status.internalLargestBeforePost=heap_caps_get_largest_free_block(internal);
    status.psramFreeBeforePost=heap_caps_get_free_size(external);
    status.psramLargestBeforePost=heap_caps_get_largest_free_block(external);
  }else status.freeHeapBeforeProbe=esp_get_free_heap_size();
  // Every session passes the shared heap admission. A refusal is local: no
  // packet left the station, so it says nothing about the server.
  if(!heap::enterTls(siteCa[0]!=0)){
    ++status.tlsHeapSkips;
    result.deferred=lastDeferred=true;
    return result;
  }
  const struct TlsTurn{~TlsTurn(){heap::leaveTls();}} turn;
  esp_http_client_config_t cfg={};
  cfg.url=endpoint;cfg.method=event?HTTP_METHOD_POST:HTTP_METHOD_GET;
  if(siteCa[0])cfg.cert_pem=siteCa;else cfg.crt_bundle_attach=esp_crt_bundle_attach;
  cfg.skip_cert_common_name_check=false;
  cfg.timeout_ms=6000;cfg.disable_auto_redirect=true;
  cfg.event_handler=onHttp;cfg.user_data=&response;
  esp_http_client_handle_t client=esp_http_client_init(&cfg);
  if(!client){++status.tlsHeapSkips;result.deferred=true;return result;}
  char auth[64]={};
  if(event){
    const int written=snprintf(auth,sizeof(auth),"Bearer %s",token);
    esp_err_t prepared=written>0&&written<int(sizeof(auth))?ESP_OK:ESP_ERR_INVALID_SIZE;
    if(prepared==ESP_OK)prepared=esp_http_client_set_header(client,"Content-Type","application/json");
    if(prepared==ESP_OK)prepared=esp_http_client_set_header(client,"Authorization",auth);
    if(prepared==ESP_OK)prepared=esp_http_client_set_header(client,"X-Device-ID",binding.device);
    if(prepared==ESP_OK)prepared=esp_http_client_set_post_field(client,event->json,int(event->size));
    if(prepared!=ESP_OK){
      result.transportError=prepared;result.memory=outOfMemory(result);
      esp_http_client_cleanup(client);
      memset(auth,0,sizeof(auth));
      return result;
    }
  }
  requestTask=xTaskGetCurrentTaskHandle();
  requestClock.begin(uptimeMs());
  const esp_err_t transport=esp_http_client_perform(client);
  requestClock.finish(uptimeMs());
  if(transport==ESP_OK)result.http=esp_http_client_get_status_code(client);
  else{
    result.transportError=transport;
    result.socketErrno=esp_http_client_get_errno(client);
    int tlsError=0,tlsFlags=0;
    esp_http_client_get_and_clear_last_tls_error(client,&tlsError,&tlsFlags);
    result.tlsError=tlsError;
    result.tlsFlags=tlsFlags;
    result.memory=outOfMemory(result);
  }
  response.httpStatus=transport==ESP_OK?result.http:esp_http_client_get_status_code(client);
  esp_http_client_cleanup(client);
  memset(auth,0,sizeof(auth));
  logRequest(kind,response.httpStatus);
  return result;
}
PostResult post(const Event &event,Response &response,const char *kind){return request(&event,response,kind);}
uint64_t backoffUntil(unsigned failures,uint32_t retrySeconds=0){
  return uptimeMs()+retryDelayMs(failures,retrySeconds)+esp_random()%1500UL;
}
// Hold all requests for a moment after a local refusal. No failure count,
// backoff or contact state changes.
void deferLocally(){
  localRetryAt=uptimeMs()+localWaitMs(NoReply::Deferred);
  report("local_memory_wait",3);
}
// Memory ran out during a session. The records stay queued, all requests wait
// a constant time, and the counts of real failures stay as they are.
void waitForMemory(){
  ++status.memoryFailures;
  localRetryAt=uptimeMs()+localWaitMs(NoReply::Memory);
}
void backoff(RetryState &stream,const char *reason,uint32_t retrySeconds,uint32_t longest){
  ++status.failures;
  stream.failed(uptimeMs(),retrySeconds,esp_random()%1500UL,longest);
  if(reason&&!strcmp(reason,"http_rate_limited"))
    serverRateLimitUntil=stream.at;
  report(reason,3,status.httpStatus);
}
// Error text of the latest answer that was not accepted. Read once per POST.
char answerError[40]={};
__attribute__((noinline)) void readAnswerError(const Response &response){
  readErrorText(response.body,response.used,response.overflow,answerError);
}
bool serverError(const char *code){return !strcmp(answerError,code);}
// What an answer that was not accepted means. The callers decide what follows.
enum class AnswerClass:uint8_t {
  Invalid,Conflict,ContentType,         // the website refused this event for good
  Unauthorized,Mismatch,                // the website refused this station
  NoReceipt,Unverified,Protected401,Protected403,Redirect,NotFound,
  Disabled,GasNotReady,RateLimited,ServerError,Unexpected,
  Certificate,TlsMemory,TlsFailed,NoMemory,Transport,Silent, // no answer
  Count
};
// A 4xx is a refusal only with the website's own error text. A portal or proxy
// can send the same codes, and also a 200 without the receipt.
// An answer whose transfer failed after its headers counts as no answer here.
// Only trends use its code, so Retry-After of such a 429 is known to be lost for
// heartbeats and readings; their normal backoff waits instead.
AnswerClass classifyAnswer(const PostResult &r,const char *error,bool heartbeat,bool gas){
  using C=AnswerClass;
  if(!r.http)return r.tlsFlags?C::Certificate:tlsAllocationFailure(r.tlsError)?C::TlsMemory:
    r.tlsError?C::TlsFailed:r.transportError==ESP_ERR_NO_MEM?C::NoMemory:r.transportError?C::Transport:C::Silent;
  const bool confirmed=confirmedIngestRejection(r.http,error);
  switch(r.http){
    case 200:return C::NoReceipt;
    case 201:return heartbeat?C::Unexpected:C::NoReceipt;
    case 400:case 413:return confirmed?C::Invalid:C::Unverified;
    case 409:return confirmed?C::Conflict:C::Unverified;
    case 415:return confirmed?C::ContentType:C::Unverified;
    case 401:return confirmed?C::Unauthorized:C::Protected401;
    case 403:return confirmed?C::Mismatch:C::Protected403;
    // Never followed: a redirect could send the device bearer to another host.
    case 301:case 302:case 303:case 307:case 308:return C::Redirect;
    case 404:return C::NotFound;
    case 429:return C::RateLimited;
    case 503:
      if(!strcmp(error,"IOT_NOT_CONFIGURED"))return C::Disabled;
      if(gas&&!strcmp(error,"IOT_GAS_NOT_READY"))return C::GasNotReady;
  }
  return r.http>=500?C::ServerError:C::Unexpected;
}
bool eventRefused(AnswerClass c){return c<=AnswerClass::ContentType;}
bool stationRefused(AnswerClass c){return c==AnswerClass::Unauthorized||c==AnswerClass::Mismatch;}
constexpr struct {const char *heartbeat,*reading;} ANSWER_TEXT[]={ // in the order of AnswerClass
  {"heartbeat_binding_or_payload_invalid","review_binding_or_payload"},
  {"heartbeat_binding_or_payload_invalid","event_id_conflict"},
  {"heartbeat_content_type_invalid","invalid_content_type"},
  {"heartbeat_device_unauthorized","cloud_device_unauthorized"},
  {"heartbeat_binding_mismatch","cloud_binding_mismatch"},
  {"heartbeat_ack_mismatch","receipt_id_mismatch"},
  {"heartbeat_unverified_http_error","unverified_http_error"},
  {"heartbeat_401_upstream_protection","http_401_upstream_protection"},
  {"heartbeat_403_upstream_protection","http_403_upstream_protection"},
  {"heartbeat_redirect_blocked","endpoint_redirect_blocked"},
  {"heartbeat_endpoint_not_found","endpoint_not_found"},
  {"heartbeat_cloud_disabled","cloud_iot_disabled"},
  {"gas_website_setup_required","gas_website_setup_required"},
  {"heartbeat_rate_limited","http_rate_limited"},
  {"heartbeat_http_server_error","http_server_error"},
  {"heartbeat_unexpected_http_status","http_unexpected_status"},
  {"heartbeat_tls_certificate_rejected","tls_certificate_rejected"},
  {"heartbeat_tls_out_of_memory","tls_out_of_memory"},
  {"heartbeat_tls_handshake_failed","tls_handshake_failed"},
  {"heartbeat_http_no_memory","http_no_memory"},
  {"heartbeat_transport_failed","http_transport_failed"},
  {"heartbeat_no_response","http_no_response"},
};
static_assert(sizeof(ANSWER_TEXT)/sizeof(ANSWER_TEXT[0])==size_t(AnswerClass::Count),"one line per answer class");
// Independent heartbeat retry state: failed contact must never postpone a
// freshly captured reading or mutate the durable checkpoint cursor.
void heartbeatBackoff(const char *reason,uint32_t retrySeconds=0){
  status.contactFailed=true;
  ++status.heartbeatFailures;
  heartbeatRetry.failed(uptimeMs(),retrySeconds,esp_random()%1500UL);
  if(reason&&!strcmp(reason,"heartbeat_rate_limited"))
    serverRateLimitUntil=heartbeatRetry.at;
  snprintf(status.heartbeatError,sizeof(status.heartbeatError),"%s",reason);
  report(reason,3,status.heartbeatHttp);
}
// Clock and "Read now" fields of an accepted heartbeat. Kept out of
// transmitHeartbeat(), whose frame lies below the TLS call.
__attribute__((noinline)) void readHeartbeatAnswer(const Response &response,uint32_t utc,bool manualReading){
  // Compare the DS3231 with the website clock; never written to the RTC.
  JsonDocument reply;
  int32_t skew=0;
  const bool readable=!deserializeJson(reply,response.body,response.used);
  const bool known=readable&&clockSkew(utc,reply["server_time"] | "",skew);
  status.clockSkewKnown=known;
  status.clockSkewSeconds=known?skew:0;
  int64_t value=0;
  rawSkewKnown=rawClockSkew(utc,reply["server_time"] | "",value);
  rawSkew=value;
  heartbeatAcceptedThisBoot=true;
  status.rawClockSkewKnown=rawSkewKnown;status.clockSkewRevision=observedClockRevision;
  status.rawClockSkewSeconds=int32_t(std::max<int64_t>(INT32_MIN,std::min<int64_t>(INT32_MAX,rawSkew)));
  // Optional command is carried by the existing authenticated heartbeat ACK.
  // Older website versions omit it; never trust unmatched/overflowed replies.
  if(manualReading&&readable){
    const uint32_t requested=reply["refresh_after_utc"] | 0UL;
    // The request time is on the website clock: compare it with the
    // device clock corrected by the offset this heartbeat just measured.
    if(manualRequestFresh(requested,servedManualUTC,utc,
                          status.clockSkewKnown?status.clockSkewSeconds:0)){
      pendingManualUTC=requested;
      status.lastManualRequestedUTC=requested;
    }
  }
}
bool transmitHeartbeat(uint32_t utc){
  Event contact{};
  if(!heartbeat(binding,contact)){
    snprintf(status.heartbeatError,sizeof(status.heartbeatError),"%s","heartbeat_payload_invalid");
    heartbeatRefusal.refused(uptimeMs());status.heartbeatBlocked=true;
    report("heartbeat_payload_invalid",4);
    return false;
  }
  const uint32_t previousAttempt=lastHeartbeatAttempt;
  ++status.heartbeatAttempts;
  lastHeartbeatAttempt=millis();
  lastSend=lastHeartbeatAttempt; // same global minimum request spacing as readings
  report("heartbeat_uploading",2);
  Response response{};
  // request() uses the same verified CA bundle, no redirects, bounded timeout,
  // X-Device-ID and bearer headers as an ordinary reading POST.
  const PostResult result=post(contact,response,"heartbeat");
  if(result.deferred){
    --status.heartbeatAttempts;lastHeartbeatAttempt=previousAttempt;
    deferLocally();return false;
  }
  const int code=result.http;
  status.httpStatus=code;
  status.transportError=result.transportError;
  status.socketErrno=result.socketErrno;
  status.tlsError=result.tlsError;
  status.tlsFlags=result.tlsFlags;
  status.heartbeatHttp=code;
  status.heartbeatTransportError=result.transportError;
  status.heartbeatTlsError=result.tlsError;
  status.heartbeatTlsFlags=result.tlsFlags;
  const bool gas=gasBinding(binding);
  GasAck gasReply;
  const bool accepted=gas?!response.overflow&&decodeGasAck(response.body,response.used,code,GasAckKind::Heartbeat,binding,gasReply):
                          heartbeatReceiptMatches(response,code);
  if(accepted){
    status.lastSuccessMs=uptimeMs();
    if(adaptive::wifiHeartbeatSuccess(true,status.lastSuccessMs,status.durableWaiting,status.durableSinceMs))
      status.lastTransportSuccessMs=status.lastSuccessMs;
    status.contactFailed=false;
    readingAuthPaused=false;
    heartbeatRefusal.accepted();status.heartbeatBlocked=false;
    ++status.heartbeatAccepted;
    status.lastHeartbeatUTC=utc;
    heartbeatRetry.accepted();
    status.heartbeatError[0]=0;
    readHeartbeatAnswer(response,utc+requestClock.writtenAfterSeconds(),!gas);
    if(gas){
      gasHeartbeatSeconds=gasReply.heartbeat;
      applyGasWatch(gasReply,utc+uint32_t(millis()-lastHeartbeatAttempt)/1000);
    }
    report(mounted?"heartbeat_accepted":"heartbeat_accepted_storage_unavailable",1,200);
    return true;
  }
  readAnswerError(response);
  const AnswerClass answer=classifyAnswer(result,answerError,true,gas);
  const char *reason=ANSWER_TEXT[size_t(answer)].heartbeat;
  if(result.memory){
    snprintf(status.heartbeatError,sizeof(status.heartbeatError),"%s",reason);
    waitForMemory();report(reason,3);
    return false;
  }
  if(eventRefused(answer)){
    status.contactFailed=true;
    ++status.heartbeatFailures;
    snprintf(status.heartbeatError,sizeof(status.heartbeatError),"%s",reason);
    heartbeatRefusal.refused(uptimeMs());status.heartbeatBlocked=true;
    report(reason,4,code);
    return false;
  }
  if(stationRefused(answer))readingAuthPaused=true; // until the next accepted heartbeat
  if(gas&&answer==AnswerClass::RateLimited)gasLiveUntil=0;
  heartbeatBackoff(reason,answer==AnswerClass::RateLimited?response.retrySeconds:0);
  return false;
}
// The record is sent again after the wait; the website knows its event ID.
void positionNotSaved(const char *failure){
  ++status.failures;
  positionRetry.failed(uptimeMs());
  snprintf(status.archiveError,sizeof(status.archiveError),"%s",failure);
  Serial.printf("[IoT] %s; stored records wait %lu s\n",failure,(unsigned long)((positionRetry.at-uptimeMs())/1000));
  report(failure,3,status.httpStatus);
}
// The receipt of a stored record. False: the position is not saved, send again.
__attribute__((noinline)) bool storedAccepted(const Event &event){
  if(!offeringRefused){
    // An offer from the list lies behind the position, which must not go back.
    if(!saveCursor(event.day,event.index))return false;
    refusedRecords.accepted=true;
  }
  const int at=refusedRecords.find(event.day,event.index);
  if(at<0)return true;
  refusedRecords.remove(at);
  // If this fails, the record is only offered once more after a restart.
  const bool saved=saveRefused();
  Serial.printf("[IoT] refused record accepted now id=%s; %u left set aside%s\n",event.id,
                unsigned(refusedRecords.count),saved?"":", list not saved");
  return true;
}
// The website refused a stored record for good. The list is written before the position.
__attribute__((noinline)) Sent storedRefused(const Event &event,const char *reason,int code){
  RefusedRecords &list=refusedRecords;
  const uint64_t now=uptimeMs();
  status.durableWaiting=false;status.lastDurableMs=now;
  const int at=list.find(event.day,event.index);
  if(at>=0)list.refusedAgain(at,uint16_t(code),now+REFUSED_OFFER_MS);
  if(offeringRefused){
    saveRefused(); // writes only when the answer is another one than before
    Serial.printf("[IoT] refused record refused again http=%d reason=%s id=%s; next offer in %lu h\n",code,reason,event.id,
                  (unsigned long)(REFUSED_OFFER_MS/3600000UL));
    report("stored_record_set_aside",3,code);
    return Sent::Refused;
  }
  const RefusedStep step=refusedKnown?list.step(event.day,event.index):RefusedStep::Hold;
  if(step==RefusedStep::Hold){
    // The record stays first in its stream and is offered again slowly, so
    // a correction on the server works without a visit.
    status.readingFailed=true;
    durableRefusal.refused(now);status.readingsBlocked=true;
    Serial.printf("[IoT] stored record refused http=%d reason=%s id=%s; next attempt in %lu min, list %s\n",code,reason,event.id,
                  (unsigned long)(REFUSED_RETRY_MS/60000UL),refusedKnown?"full":"not readable");
    report(reason,4,code);
    return Sent::Refused;
  }
  if(step==RefusedStep::Replace){
    const int oldest=list.oldestConflict();
    Serial.printf("[IoT] list of refused records is full; day=%lu slot=%u leaves it and stays in the archive\n",
                  (unsigned long)list.items[oldest].day,unsigned(list.items[oldest].index));
    list.remove(oldest);list.accepted=false;
  }
  if(step!=RefusedStep::Listed)list.add(event.day,event.index,uint16_t(code),now+REFUSED_OFFER_MS);
  const char *failure=!saveRefused()?"refused_list_storage_failed":!saveCursor(event.day,event.index)?"ack_storage_failed":nullptr;
  if(failure){positionNotSaved(failure);return Sent::Failed;}
  positionRetry.saved();
  durableRefusal.accepted();status.readingsBlocked=false;
  Serial.printf("[IoT] stored record refused http=%d reason=%s id=%s; set aside %u/%u, the next record follows\n",code,reason,event.id,
                unsigned(list.count),unsigned(REFUSED_LIMIT));
  report("stored_record_set_aside",3,code);
  return Sent::Refused;
}
Sent transmit(const Event &event,bool checkpointEvent,bool watchedGas=false){
  Response response{};
  if(checkpointEvent){
    const DurableWait wait=durableAttempt({status.durableWaiting,status.durableSinceMs},uptimeMs());
    status.durableWaiting=wait.waiting;status.durableSinceMs=wait.since;
  }
  report("uploading",2);
  lastSend=millis();
  const PostResult result=post(event,response,checkpointEvent?"record":"live");
  if(result.deferred){deferLocally();return Sent::Deferred;}
  const int code=result.http;
  status.httpStatus=code;
  status.transportError=result.transportError;
  status.socketErrno=result.socketErrno;
  status.tlsError=result.tlsError;
  status.tlsFlags=result.tlsFlags;
  const bool accepted=watchedGas?gasLiveReceiptMatches(response,code,
    status.gasLive.lastLiveSentUTC+uint32_t(millis()-lastSend)/1000):
                                 (code==200||code==201)&&receiptMatches(response,event);
  if(accepted){
    status.lastSuccessMs=uptimeMs();
    status.contactFailed=status.readingFailed=false;
    if(checkpointEvent){
      status.durableWaiting=false;
      status.lastDurableMs=status.lastSuccessMs;
      durableRefusal.accepted();status.readingsBlocked=false;
    }
    if(checkpointEvent&&!storedAccepted(event)){
      // A server receipt is not durable until its local ACK cursor is saved.
      // Retry the SAME immutable event ID (server deduplicates it), rather
      // than losing all future live telemetry after one transient FS failure.
      readingRetry.accepted();
      positionNotSaved("ack_storage_failed");return Sent::Failed;
    }
    if(checkpointEvent){status.archiveError[0]=0;positionRetry.saved();}
    if(code==200&&!watchedGas)++status.duplicates;else ++status.accepted;
    status.lastAcceptedUTC=uint32_t(time(nullptr));
    (checkpointEvent?readingRetry:liveRetry).accepted();
    if(watchedGas)gasLiveAcceptedAt=status.lastSuccessMs;
    report("accepted",1,code);return Sent::Accepted;
  }
  readAnswerError(response);
  const bool gas=gasBinding(binding);
  const AnswerClass answer=classifyAnswer(result,answerError,false,gas);
  const char *reason=answer==AnswerClass::NoReceipt&&watchedGas?"gas_live_ack_mismatch":ANSWER_TEXT[size_t(answer)].reading;
  if(!checkpointEvent&&eventRefused(answer)){
    // A live sample exists nowhere else and the next one replaces it. Drop
    // this one; stored readings keep their turn.
    ++status.liveRejected;
    Serial.printf("[IoT] live sample refused http=%d and dropped\n",code);
    report("live_sample_refused",3,code);
    return Sent::Refused;
  }
  if(result.memory){
    waitForMemory();
    // Unlike the heartbeat, this names the memory also after another TLS error.
    report(answer==AnswerClass::TlsMemory?reason:"http_no_memory",3);
    return Sent::Failed;
  }
  if(eventRefused(answer))return storedRefused(event,reason,code);
  status.readingFailed=true;
  if(stationRefused(answer)){
    // A card can become active again without changing the compiled identity.
    // Resume readings only after the next authenticated heartbeat.
    readingAuthPaused=true;
    lastHeartbeatAttempt=0;
    heartbeatRetry.at=backoffUntil(1);
  }
  if(gas&&answer==AnswerClass::RateLimited)gasLiveUntil=0;
  backoff(checkpointEvent?readingRetry:liveRetry,reason,answer==AnswerClass::RateLimited?response.retrySeconds:0,
          watchedGas&&answer!=AnswerClass::RateLimited?WATCHED_RETRY_MAX_MS:300000);
  return Sent::Failed;
}
// One trend POST. The body is rebuilt from the stored binary point, so a
// resend is byte-identical and keeps its gast_ event ID for deduplication.
// Gas and power are provisioned exclusively: reuse the power live buffer.
int lastTrendHttp=0;
PostResult lastTrendPost{};
TrendReply transmitTrend(const TrendPoint &point,uint32_t &retrySeconds){
  retrySeconds=0;lastTrendHttp=-1;answerError[0]=0;lastTrendPost=PostResult{};
  if(!gasTrend(point.slot,point.captured,point.sample,binding,outstandingLive))return TrendReply::Rejected;
  Response response{};
  lastSend=millis();
  lastTrendPost=post(outstandingLive,response,"trend");
  if(lastTrendPost.deferred){deferLocally();return TrendReply::Retry;}
  if(lastTrendPost.memory)waitForMemory();
  const int completedHttp=lastTrendPost.http;
  // Even a truncated error response or an authentication challenge can
  // complete its headers. Honor 4xx and Retry-After without claiming an ACK.
  const int code=response.httpStatus>=300?response.httpStatus:completedHttp;
  if(code==429){
    serverRateLimitUntil=backoffUntil(1,response.retrySeconds);
    retrySeconds=response.retrySeconds;
  }
  const bool matches=(completedHttp==200||completedHttp==201)&&receiptMatches(response,outstandingLive);
  if(matches){
    status.lastSuccessMs=uptimeMs();
    status.contactFailed=false;
    if(statusQ)xQueueOverwrite(statusQ,&status);
  }
  if(!matches)readAnswerError(response);
  // A missing trend table keeps every record; ask again after a minute.
  if(code==503&&serverError("IOT_GAS_TREND_NOT_READY"))retrySeconds=60;
  status.trendHttp=code;status.trendTransportError=lastTrendPost.transportError;status.trendTlsError=lastTrendPost.tlsError;
  lastTrendHttp=code;
  return classifyTrendReply(code,matches,answerError[0]?answerError:nullptr);
}
UnreadableDays unreadable;
// A skipped day keeps its bytes in place.
DayStep archiveStep(FileRead result,uint32_t day){
  bool skipped=false;
  const DayStep step=dayStep(result,day,unreadable,skipped);
  if(skipped){
    status.unreadableDay=day;status.unreadableDays=unreadable.count;
    Serial.printf("[IoT] archive day %lu is unreadable; kept for review, later days continue\n",(unsigned long)day);
  }
  return step;
}
void selectNextCheckpoint(const Input &input,Event &event,uint32_t &captured){
  if(!input.active.number||!input.durable)return;
  const uint32_t latest=input.active.number;
  const uint32_t retained=latest>BACKFILL_DAYS?latest-BACKFILL_DAYS:1;
  const uint32_t earliest=std::max(ack.day,retained);
  snprintf(status.archiveError,sizeof(status.archiveError),"%s",
           backfillWindowExceeded(latest,ack.day,BACKFILL_DAYS)?"archive_window_exceeded":"");
  for(uint32_t day=earliest;day<=latest;++day){
    CaptureDay record{};
    FileRead result=FileRead::Valid;
    if(day==input.active.number)record=input.active;
    else if(day==input.previous.number&&input.previous.number)record=input.previous;
    else result=readArchive(day,record);
    const DayStep step=archiveStep(result,day);
    const char *reason=result==FileRead::Invalid?"archive_corrupt_needs_review":"archive_read_retry";
    if(result==FileRead::Invalid)snprintf(status.archiveError,sizeof(status.archiveError),"%s",reason);
    if(step==DayStep::Next)continue;
    if(step==DayStep::Wait){
      if(result==FileRead::Unreadable)readingRetry.at=uptimeMs()+2000UL;
      report(reason,3);
      return;
    }
    for(unsigned i=0;i<CAPTURE_COUNT;++i){
      if(!later(day,i,ack.day,ack.index))continue;
      const auto candidate=checkpointUpload(record,i,binding.profile);
      if(candidate==CheckpointUpload::Skip)continue;
      if(candidate==CheckpointUpload::Blocked||!checkpoint(record,i,binding,event)){
        // The website rejects this record permanently. Pausing here would stop
        // every later checkpoint forever, so keep it local and report it.
        snprintf(status.archiveError,sizeof(status.archiveError),"%s","power_checkpoint_payload_invalid");
        continue;
      }
      captured=record.points[i].capturedUTC;
      return;
    }
  }
}

void selectNextHourly(uint32_t utc,Event &event,uint32_t &captured){
  using namespace flow_meter;
  const uint32_t latest=utc/86400;
  // Hours older than the 62-day ring no longer exist. Report the gap and
  // continue from the oldest retained hour instead of stalling forever.
  const bool windowExceeded=gasBackfillWindowExceeded(latest,ack.day);
  const uint32_t retained=latest-RETENTION_DAYS+1;
  const uint32_t earliest=ack.day>retained?ack.day:retained;
  const char *reason=windowExceeded?"gas_archive_window_exceeded":"";
  for(uint32_t day=earliest;day<=latest;++day){
    HourlyDay record;
    const FileRead result=readHourlyDay(filesystem,day,record);
    const DayStep step=archiveStep(result,day);
    if(result==FileRead::Invalid)reason="gas_archive_corrupt_needs_review";
    if(step==DayStep::Next)continue;
    if(step==DayStep::Wait){
      if(result==FileRead::Unreadable)reason="archive_read_retry";
      snprintf(status.archiveError,sizeof(status.archiveError),"%s",reason);
      report(reason,3);
      return;
    }
    for(unsigned i=0;i<HOURS_PER_DAY;++i){
      if(!later(day,i,ack.day,ack.index)||!record.records[i].captured)continue;
      if(!gasCheckpoint(hourAt(day,i),record.records[i],binding,event)){
        // One hour that cannot be expressed as an event must not stop the
        // others. It stays in the archive and is reported.
        reason="gas_hourly_payload_invalid";
        continue;
      }
      captured=record.records[i].captured;
      snprintf(status.archiveError,sizeof(status.archiveError),"%s",reason);
      return;
    }
  }
  snprintf(status.archiveError,sizeof(status.archiveError),"%s",reason);
}

// A record of the list, built again from the archive. Gone: the archive no
// longer has it. Unreadable: ask again soon. Unfit: not for this card or clock.
enum class Rebuilt:uint8_t {Ready,Gone,Unreadable,Unfit};
Rebuilt rebuilt(FileRead read,bool present){
  return read==FileRead::Absent||(read==FileRead::Valid&&!present)?Rebuilt::Gone:
    read==FileRead::Valid?Rebuilt::Unfit:Rebuilt::Unreadable;
}
__attribute__((noinline)) Rebuilt rebuildHourly(uint32_t utc,uint32_t day,uint8_t index,Event &event){
  flow_meter::HourlyDay record;
  const FileRead read=flow_meter::readHourlyDay(filesystem,day,record);
  const auto &hour=record.records[index];
  if(read==FileRead::Valid&&hour.captured&&!fromFuture(hour.captured,utc)&&
     gasCheckpoint(flow_meter::hourAt(day,index),hour,binding,event))return Rebuilt::Ready;
  return rebuilt(read,hour.captured!=0);
}
__attribute__((noinline)) Rebuilt rebuildCheckpoint(const Input &input,uint32_t day,uint8_t index,Event &event){
  CaptureDay record{};
  FileRead read=FileRead::Valid;
  if(day==input.active.number)record=input.active;
  else if(day==input.previous.number)record=input.previous;
  else read=readArchive(day,record);
  const MeterCapture &point=record.points[index];
  if(read==FileRead::Valid&&checkpointUpload(record,index,binding.profile)==CheckpointUpload::Ready&&
     !fromFuture(point.capturedUTC,input.utc)&&checkpoint(record,index,binding,event))return Rebuilt::Ready;
  // After a start the copy in RAM can be older than the file of the day.
  if(read==FileRead::Valid&&point.status==CAPTURE_WAITING)return Rebuilt::Unreadable;
  return rebuilt(read,point.status==CAPTURE_RECORDED);
}
// One record that was set aside, once no other stored record waits.
__attribute__((noinline)) bool selectRefused(const Input &input,bool gas,Event &event){
  if(!input.utc||!(gas?input.flow.archiveReady:input.active.number&&input.durable))return false;
  const uint64_t now=uptimeMs();
  const int at=refusedRecords.next(now);
  if(at<0)return false;
  auto &item=refusedRecords.items[at];
  const Rebuilt result=gas?rebuildHourly(input.utc,item.day,item.index,event):rebuildCheckpoint(input,item.day,item.index,event);
  if(result==Rebuilt::Ready)return true;
  if(result==Rebuilt::Gone){
    Serial.printf("[IoT] refused record day=%lu slot=%u is no longer in the archive\n",(unsigned long)item.day,unsigned(item.index));
    refusedRecords.remove(at);
    saveRefused();
  }else item.due=now+(result==Rebuilt::Unreadable?REFUSED_POSTPONE_MS:REFUSED_OFFER_MS);
  return false;
}
// The queued record after its request. An offer from the list never keeps the
// queue: records that were not offered yet go first.
void finishStored(Sent sent,Event &event){
  if(offeringRefused&&sent==Sent::Failed){
    const int at=refusedRecords.find(event.day,event.index);
    if(at>=0)refusedRecords.items[at].due=uptimeMs()+REFUSED_POSTPONE_MS;
  }
  if(offeringRefused||sent==Sent::Accepted||sent==Sent::Refused)event.size=0;
}

// A heartbeat while the saved meter mode does not match the card. The window that
// stays free of uploads belongs to the meter that is read, not to the card.
__attribute__((noinline)) bool contactDue(const Input &input){
  const uint64_t at=uptimeMs();
  const uint32_t now=uint32_t(at);
  const bool gas=gasBinding(binding);
  if(suspendedForLoRa.load(std::memory_order_relaxed)||!input.station||!input.clock||!input.utc)return false;
  if(heartbeatRefusal.waiting(at)||retryDelayPending(at,heartbeatRetry.at)||
     retryDelayPending(at,serverRateLimitUntil)||retryDelayPending(at,localRetryAt)||
     uint32_t(now-lastSend)<(gas?1000UL:MIN_SEND_PERIOD_MS))return false;
  if(!input.flow.active&&checkpointWindowProtected(input.utc))return false;
  return gas?!lastHeartbeatAttempt||uint32_t(now-lastHeartbeatAttempt)>=1000*gasHeartbeatSeconds:
             heartbeatDue(now,lastHeartbeatAttempt);
}

void worker(void *){
  Input input{};
  // A failed LittleFS mount must not suppress authenticated presence. Archive
  // transfer stays disabled until a normal boot successfully mounts storage.
  // Acquisition can own fsMutex during boot archive recovery. A transient
  // lock contention must not permanently delete the HTTPS worker task.
  bool archiveCursorReady=!mounted;
  uint64_t cursorRetryAt=0,refusedRetryAt=0,nextArchiveCheck=0;
  Event durableEvent{};
  uint32_t observedDay=0,observedRevision=0;
  uint8_t backfillBurst=0;
  Durable lastDurable=Durable::None;
  uint8_t liveInARow=0;
  bool lastWasHeartbeat=false; // the last session that was started
  uint32_t lastPulse=0;
  uint32_t lastTrendSlot=0,lastGasLiveSampleMs=0;
  bool gasLiveSampleAttempted=false;
  // Five-minute trend: the newest point is held in RAM and stored in the
  // flash ring; older unacknowledged points are streamed from flash.
  TrendPoint trendCurrent{};
  bool trendCurrentOpen=false,trendCurrentStored=false,trendCurrentUnstorable=false;
  bool trendArchiveReady=false;
  uint32_t trendRetireSlot=0,observedTrendSlot=0; // deferred retire record
  bool trendRetireAccepted=false;
  RetryState trendRetry;
  RefusalStreak trendRefusals;
  uint64_t trendStoreRetryAt=0,trendArchiveRetryAt=0,backlogCheckAt=0;
  const bool gas=gasBinding(binding);
  auto &live=status.gasLive;
  const auto publishTrend=[&](){
    const TrendCounters c=trendArchiveCounters();
    if(c.queued==status.trendQueued&&c.oldest==status.trendBacklogOldestUTC&&
       c.dropped==status.trendBacklogDropped)return;
    status.trendQueued=c.queued;status.trendBacklogOldestUTC=c.oldest;status.trendBacklogDropped=c.dropped;
    if(statusQ)xQueueOverwrite(statusQ,&status);
  };
  // Append the retire record, or keep it for later: never inside the hourly
  // boundary hold, where core 1 reads the meter and saves the hour.
  const auto retireTrend=[&](uint32_t slot,bool accepted,uint32_t utc){
    if(!trendArchiveReady)return;
    trendRetireSlot=slot;trendRetireAccepted=accepted;
    if(flow_meter::hourWindowProtected(utc))return;
    const TrendIo result=trendArchiveRetire(slot,accepted);
    publishTrend();
    if(result==TrendIo::Busy||result==TrendIo::Failed)
      trendStoreRetryAt=uptimeMs()+(result==TrendIo::Busy?1000ULL:5000ULL);
    else trendRetireSlot=0; // written, already retired or no longer stored
  };
  // Returns false while the record must stay queued.
  const auto finishTrend=[&](uint32_t slot,TrendReply reply,uint32_t retrySeconds,bool backlog,uint32_t utc){
    if(reply==TrendReply::Rejected&&!trendRefusals.mayRetire()){
      if(!status.trendHeld)Serial.printf("[Gas trend] %u refusals in a row; keeping further records until one is accepted\n",
                                         unsigned(RefusalStreak::LIMIT));
      status.trendHeld=true;
      reply=TrendReply::Retry;
    }
    if(reply==TrendReply::Retry){
      if(lastTrendPost.deferred)return false; // nothing was sent
      if(!lastTrendPost.memory)trendRetry.failed(uptimeMs(),retrySeconds,esp_random()%1500UL);
      Serial.printf("[Gas trend] retry slot=%lu http=%d error=%s transport=0x%lx errno=%ld tls=%ld failures=%u\n",
                    (unsigned long)slot,lastTrendHttp,answerError,(unsigned long)lastTrendPost.transportError,
                    (long)lastTrendPost.socketErrno,(long)lastTrendPost.tlsError,unsigned(trendRetry.failures));
    }else{
      if(reply!=TrendReply::Accepted)
        Serial.printf("[Gas trend] rejected slot=%lu http=%d error=%s\n",
                      (unsigned long)slot,lastTrendHttp,answerError);
      trendRetry.accepted();
      if(reply==TrendReply::Accepted){
        trendRefusals.accepted();status.trendHeld=false;
        ++status.trendSent;
        if(backlog)++status.trendResent;
        if(slot>status.lastTrendUTC)status.lastTrendUTC=slot;
      }else ++status.trendDropped;
      if(backlog)trendArchiveAnswered(slot);
      // Retire only a record this point stored; a stored copy from before a
      // reboot keeps its own body and is answered through the backlog.
      if(backlog||trendCurrentStored)retireTrend(slot,reply==TrendReply::Accepted,utc);
    }
    if(statusQ)xQueueOverwrite(statusQ,&status);
    return reply!=TrendReply::Retry;
  };
  LiveDecisionObservation liveDecision;
  uint64_t lastDecisionLog[static_cast<unsigned>(LiveDecision::Count)]={};
  uint64_t lastResultLog[2]={},lastLiveStatusLog=0;
  const auto observeLive=[&](LiveDecision decision,uint32_t receivedMs,uint64_t now){
    if(!liveDecision.observe(live,decision,receivedMs))return;
    static constexpr const char *names[]={
      "no_lease","no_sample","stale","same_sample","backoff","clock","blocked","interval","selected","payload",
      "offline","profile"
    };
    const unsigned index=static_cast<unsigned>(decision);
    static_assert(sizeof(names)/sizeof(names[0])==static_cast<unsigned>(LiveDecision::Count),"live decision names");
    auto &last=lastDecisionLog[index];
    if(last&&now-last<10000)return;
    last=now;
    Serial.printf("[Gas live] decision=%s lease=%lu effective=%lu interval=%lu\n",
      names[index],(unsigned long)live.liveUntilUTC,(unsigned long)gasLiveUntil,(unsigned long)live.liveIntervalSeconds);
  };
  bool hadStation=false;
  for(;;){
    // This is a scheduler-progress marker, NOT an API heartbeat or meter
    // reading. A stalled HTTP task leaves its last pulse visibly stale.
    const uint32_t pulse=millis();
    if(!lastPulse||uint32_t(pulse-lastPulse)>=5000){
      lastPulse=pulse;
      status.workerPulseMs=pulse;
      status.heartbeatRetryAtMs=std::max(heartbeatRetry.at,heartbeatRefusal.at);
      status.readingRetryAtMs=std::max({readingRetry.at,durableRefusal.at,positionRetry.at});
      status.liveRetryAtMs=liveRetry.at;
      status.trendRetryAtMs=trendRetry.at;
      status.localRetryAtMs=std::max(localRetryAt,serverRateLimitUntil);
      if(statusQ)xQueueOverwrite(statusQ,&status);
    }
    // A timeout leaves the previous input untouched.
    xQueueReceive(incoming,&input,pdMS_TO_TICKS(gas?200:1000));
    // USB-requested reachability check: GET without bearer or payload, so it
    // writes nothing on the server. 405 proves TLS trust and routing only.
    if(probeRequested.load(std::memory_order_relaxed)&&input.station&&
       !suspendedForLoRa.load(std::memory_order_relaxed)){
      probeRequested.store(false,std::memory_order_relaxed);
      Response probeResponse{};
      const PostResult probe=request(nullptr,probeResponse,"probe");
      if(probe.deferred)Serial.println("[IoT] probe not started: memory is in use, retry shortly");
      Serial.printf("[IoT] probe endpoint=%s trust=%s http=%d transport=0x%lx errno=%ld tls=-0x%lx flags=0x%lx free_before=%lu\n",
                    siteEndpoint[0]?"usb":"compiled",siteCa[0]?"private_ca":"public_bundle",probe.http,
                    (unsigned long)probe.transportError,(long)probe.socketErrno,(unsigned long)(-probe.tlsError>0?-probe.tlsError:probe.tlsError),
                    (unsigned long)probe.tlsFlags,(unsigned long)status.freeHeapBeforeProbe);
    }
    if(input.station!=hadStation){
      hadStation=input.station;
      status.contactFailed=true;
      if(hadStation){
        lastHeartbeatAttempt=0;
        heartbeatRetry.at=readingRetry.at=liveRetry.at=0;
      }
      if(statusQ)xQueueOverwrite(statusQ,&status);
    }
    if(gas){
      if(input.flow.capturedUTC&&input.flow.queuedUTC&&
         (!live.lastGasSampleQueuedUTC||input.flow.receivedAtMs!=live.lastGasSampleReceivedMs)){
        live.lastGasSampleQueuedUTC=input.flow.queuedUTC;
        live.lastGasSampleReceivedMs=input.flow.receivedAtMs;
      }
      const uint64_t logTime=uptimeMs();
      if(logTime-lastLiveStatusLog>=60000){
        lastLiveStatusLog=logTime;
        Serial.printf("[Gas live status] uptime=%lu lease=%lu effective=%lu leaseSeen=%lu interval=%lu attempts=%lu accepted=%lu failures=%lu drops=%lu/%lu/%lu/%lu http=%ld error=%s sent=%lu captured=%lu selectedAgeMs=%lu queued=%lu sampleAgeMs=%lu\n",
          (unsigned long)(logTime/1000),(unsigned long)live.liveUntilUTC,(unsigned long)gasLiveUntil,
          (unsigned long)live.liveLeaseSeenUTC,(unsigned long)live.liveIntervalSeconds,
          (unsigned long)live.liveAttempts,(unsigned long)live.liveAccepted,(unsigned long)live.liveFailures,
          (unsigned long)live.stale,(unsigned long)live.noLease,(unsigned long)live.noSample,(unsigned long)live.sameSample,
          (long)live.liveLastHttp,live.liveLastError,(unsigned long)live.lastLiveSentUTC,(unsigned long)live.lastLiveCapturedUTC,
          (unsigned long)live.lastLiveSampleAgeMs,(unsigned long)live.lastGasSampleQueuedUTC,
          (unsigned long)(live.lastGasSampleQueuedUTC?uint32_t(millis()-live.lastGasSampleReceivedMs):0));
      }
    }
    // Warn locally even while offline. A missing/corrupt cursor is UNKNOWN,
    // not a reason to invent an ACK or advance history to today's date.
    const BackfillHealth archiveHealth=archiveCursorReady?
      (gas&&input.flow.archiveReady?backfillHealth(input.utc/86400,refusedRecords.openDay(ack.day),flow_meter::RETENTION_DAYS-1):
       !gas&&input.durable?backfillHealth(input.active.number,refusedRecords.openDay(ack.day),BACKFILL_DAYS):BackfillHealth{}):
      BackfillHealth{};
    status.backfillCursorKnown=archiveHealth.cursorKnown;
    status.backfillDaysBehind=archiveHealth.lagDays;
    status.backfillRemainingDays=archiveHealth.remainingDays;
    status.backfillNearLimit=archiveHealth.nearLimit;
    status.backfillWindowExceeded=archiveHealth.windowExceeded;
    // Discard only an old transient live retry, not an immutable checkpoint.
    // After a long outage, the next accepted sample gets a fresh event ID.
    if(hasOutstandingLive&&liveRetryExpired(uptimeMs(),outstandingCreatedAt,
                                             TELEMETRY_PERIOD_MS)){
      hasOutstandingLive=false;
      outstandingLive=Event{};
      outstandingManualUTC=0;
      ++status.expiredLiveRetries;
    }
    if(mounted&&!archiveCursorReady&&
       !retryDelayPending(uptimeMs(),cursorRetryAt)){
      if(loadCursor()){
        archiveCursorReady=true;
        cursorRetryAt=0;
        if(!strcmp(status.archiveError,"archive_lock_busy"))status.archiveError[0]=0;
        report("waiting_for_wifi_rtc",1);
      }else{
        cursorRetryAt=uptimeMs()+2000ULL;
        snprintf(status.archiveError,sizeof(status.archiveError),"%s","archive_lock_busy");
        report("archive_lock_busy",3);
      }
    }
    if(mounted&&archiveCursorReady&&!refusedKnown&&!retryDelayPending(uptimeMs(),refusedRetryAt)&&!loadRefused())
      refusedRetryAt=uptimeMs()+2000ULL;
    const char *activeProfile=input.flow.sourceReady?
      (input.flow.active?flow_meter::PROFILE_KEY:
       profiles::valid(input.profile)?profiles::get(input.profile).key:nullptr):nullptr;
    const bool profileBlocked=activeProfile&&strcmp(activeProfile,binding.profile);
    if(profileBlocked!=status.profileBlocked||
       (profileBlocked&&strcmp(status.activeProfile,activeProfile))){
      status.profileBlocked=profileBlocked;
      snprintf(status.activeProfile,sizeof(status.activeProfile),"%s",profileBlocked?activeProfile:"");
      if(statusQ)xQueueOverwrite(statusQ,&status);
    }
    if(observedClockRevision!=input.flow.clockRevision){
      observedClockRevision=input.flow.clockRevision;
      rawSkewKnown=false;
      lastHeartbeatAttempt=0;
      if(gas)gasLiveUntil=0;
      durableEvent.size=0;nextArchiveCheck=0; // chosen under the old time
    }
    if(!activeProfile||profileBlocked){
      gasLiveUntil=0;
      if(gas)observeLive(LiveDecision::Profile,0,uptimeMs());
      hasOutstandingLive=false;outstandingManualUTC=0;pendingManualUTC=0;
      if(!profileBlocked){
        if(status.phase!=4)report("waiting_for_meter_mode",1);
        continue;
      }
      // No reading of this meter belongs to the card, so no record waits for a path.
      durableEvent.size=0;nextArchiveCheck=0;
      status.durableWaiting=false;status.lastDurableMs=uptimeMs();
      const bool contact=contactDue(input);
      if(contact){
        transmitHeartbeat(input.utc);
        gasLiveUntil=0;pendingManualUTC=0; // the answer can ask for readings
      }
      if(contact||strcmp(status.error,"active_meter_profile_mismatch"))
        report("active_meter_profile_mismatch",4,status.httpStatus);
      continue;
    }
    if(status.phase==4&&!strcmp(status.error,"active_meter_profile_mismatch")){
      lastHeartbeatAttempt=lastGasLiveAttempt=0;
      report("waiting_for_wifi_rtc",1);
    }
    if(gas){
      // Capture and store trend points before any network check: a Wi-Fi or
      // TLS outage must not leave a gap. Uploads follow further down.
      const uint64_t tick=uptimeMs();
      const uint32_t clockAge=millis()-input.flow.clockSampleMs;
      const uint32_t deviceUTC=input.utc&&clockAge<5000?input.utc+clockAge/1000:0;
      if(mounted&&!trendArchiveReady&&!retryDelayPending(tick,trendArchiveRetryAt)){
        const TrendIo result=trendArchiveBegin(filesystem,fingerprint);
        trendArchiveReady=result==TrendIo::Done;
        if(!trendArchiveReady)trendArchiveRetryAt=tick+(result==TrendIo::Busy?2000ULL:30000ULL);
        publishTrend();
      }
      const uint32_t sampleAge=millis()-input.flow.receivedAtMs;
      // After the clock moved backward, slots may be captured again; the ring
      // refuses one it already holds, so an earlier capture always wins.
      if(deviceUTC&&lastTrendSlot>deviceUTC)lastTrendSlot=0;
      if(deviceUTC&&input.flow.active&&input.flow.sourceReady&&
         trendDue(deviceUTC,lastTrendSlot,input.flow.capturedUTC,sampleAge)){
        lastTrendSlot=trendSlot(input.flow.capturedUTC);
        // A previous point that was neither stored nor acknowledged is lost.
        if(trendCurrentOpen&&!trendCurrentStored)++status.trendDropped;
        trendCurrent=TrendPoint{};
        trendCurrent.slot=lastTrendSlot;
        trendCurrent.captured=input.flow.capturedUTC;
        trendCurrent.sample=input.flow.sample;
        trendCurrentOpen=trendPointValid(trendCurrent); // standard flow is required
        if(!trendCurrentOpen)++status.trendDropped;
        trendCurrentStored=trendCurrentUnstorable=false;
        trendStoreRetryAt=0;
        if(statusQ)xQueueOverwrite(statusQ,&status);
      }
      // Flash writes stay outside the hourly boundary hold (15 s before to
      // 20 s after each hour), like the hourly ACK cursor.
      if(trendArchiveReady&&deviceUTC&&!flow_meter::hourWindowProtected(deviceUTC)&&
         !retryDelayPending(tick,trendStoreRetryAt)){
        if(trendCurrentOpen&&!trendCurrentStored&&!trendCurrentUnstorable){
          const TrendIo result=trendArchiveCapture(trendCurrent);
          if(result==TrendIo::Done)trendCurrentStored=true;
          else if(result==TrendIo::Exists){
            // Stored before a reboot: that copy wins and the backlog sends it.
            trendCurrentOpen=false;
          }else if(result==TrendIo::Empty)trendCurrentUnstorable=true; // clock rollback or full day
          else trendStoreRetryAt=tick+(result==TrendIo::Busy?1000ULL:5000ULL);
          publishTrend();
        }else if(trendRetireSlot)retireTrend(trendRetireSlot,trendRetireAccepted,deviceUTC);
      }
    }
    const bool clockSafe=readingClockSafe(heartbeatAcceptedThisBoot,rawSkewKnown,rawSkew);
    if(status.readingClockSafe!=clockSafe){
      status.readingClockSafe=clockSafe;
      if(statusQ)xQueueOverwrite(statusQ,&status);
    }
    const bool clockHold=heldForClock(rawSkewKnown,clockSafe);
    if(clockHold){
      const bool waiting=status.durableWaiting;
      status.durableWaiting=false;status.lastDurableMs=uptimeMs();
      if(waiting&&statusQ)xQueueOverwrite(statusQ,&status);
    }
    // Everything above records locally and runs in every upload state.
    if(heartbeatRefusal.waiting(uptimeMs()))continue;
    const bool readingsAllowed=!readingAuthPaused&&!heartbeatRefusal.held&&clockSafe;
    if(suspendedForLoRa.load(std::memory_order_relaxed)){
      if(status.phase!=1||strcmp(status.error,"lora_transport_active"))report("lora_transport_active",1);
      continue;
    }
    // Discover the oldest eligible record even during a reading or network hold.
    // Its immutable bytes stay queued until the matching receipt and cursor write.
    const uint64_t scanTime=uptimeMs();
    const uint32_t day=gas?input.utc/86400:input.active.number;
    const uint32_t revision=gas?input.flow.archiveRevision:input.active.revision;
    if(day!=observedDay||revision!=observedRevision){
      observedDay=day;observedRevision=revision;nextArchiveCheck=0;
      if(offeringRefused)durableEvent.size=0; // the new record goes first
    }
    const bool archiveWindow=input.utc&&(gas?flow_meter::hourWindowProtected(input.utc):
                                             checkpointWindowProtected(input.utc));
    if(!durableEvent.size&&mounted&&archiveCursorReady&&!archiveWindow&&
       !retryDelayPending(scanTime,nextArchiveCheck)){
      uint32_t captured=0;
      offeringRefused=false;
      if(durableRefusal.waiting(scanTime)){ // only records set aside
      }else if(gas){
        if(input.utc&&input.flow.archiveReady)selectNextHourly(input.utc,durableEvent,captured);
      }else selectNextCheckpoint(input,durableEvent,captured);
      if(captured&&!fromFuture(captured,input.utc)){
        // A record that was refused before starts a new wait with its next request.
        status.durableWaiting=!clockHold&&!durableRefusal.held;
        status.durableSinceMs=durableWaitStart(adaptive::durableWaitSince(scanTime,input.utc,captured),status.lastDurableMs);
        if(statusQ)xQueueOverwrite(statusQ,&status);
      }else if(selectRefused(input,gas,durableEvent)){
        offeringRefused=true;status.durableWaiting=false;
      }else{
        durableEvent.size=0;status.durableWaiting=false;
        nextArchiveCheck=scanTime+15000;
      }
    }
    if(!input.station||!input.clock||!input.utc){
      if(gas)observeLive(input.station?LiveDecision::Clock:LiveDecision::Offline,0,uptimeMs());
      if(status.phase!=4)report("waiting_for_wifi_rtc",1);
      continue;
    }
    const uint64_t monotonic=uptimeMs();
    const uint32_t now=uint32_t(monotonic);
    if(retryDelayPending(monotonic,serverRateLimitUntil)||retryDelayPending(monotonic,localRetryAt)||
       uint32_t(now-lastSend)<(gas?1000UL:MIN_SEND_PERIOD_MS))continue;
    const bool storedPaused=retryDelayPending(monotonic,readingRetry.at)||retryDelayPending(monotonic,positionRetry.at);
    const bool livePaused=retryDelayPending(monotonic,liveRetry.at);
    const bool rescueMode=heap::rescueMode(siteCa[0]!=0);
    // Keep HTTPS handshakes off the five-second Modbus checkpoint window.
    if(!gas&&checkpointWindowProtected(input.utc)){
      if(status.phase!=1||strcmp(status.error,"checkpoint_window_hold"))
        report("checkpoint_window_hold",1);
      continue;
    }
    if(gas){
      const uint32_t clockAge=now-input.flow.clockSampleMs;
      if(clockAge>=5000){
        observeLive(LiveDecision::Clock,0,monotonic);
        continue;
      }
      const uint32_t utc=input.utc+clockAge/1000;
      // Newest point first. Once its slot has passed, a stored point is left
      // to the backlog; an unstored one stays here until acknowledged.
      if(trendCurrentOpen&&trendCurrentStored&&trendSlot(utc)!=trendCurrent.slot)trendCurrentOpen=false;
      // Trends have their own backoff. A failing live or hourly request does
      // not stop them, and a failing trend does not stop hourly records.
      const bool trendDueNow=trendCurrentOpen&&readingsAllowed&&!retryDelayPending(monotonic,trendRetry.at);
      // Stored records: trend backlog and hourly archive. Each answer writes to
      // flash, so both keep off the hourly hold.
      if(trendSlot(utc)!=observedTrendSlot){observedTrendSlot=trendSlot(utc);backlogCheckAt=0;}
      const bool hourOpen=flow_meter::hourWindowProtected(utc);
      const bool backlogDue=trendArchiveReady&&status.trendQueued&&!hourOpen&&
        !retryDelayPending(monotonic,trendRetry.at)&&!retryDelayPending(monotonic,backlogCheckAt);
      const bool archiveDue=durableEvent.size&&input.flow.archiveReady&&!storedPaused&&!hourOpen;
      const Durable turn=readingsAllowed?nextDurable(backlogDue,archiveDue,lastDurable):Durable::None;
      const uint32_t heartbeatSeconds=gasHeartbeatInterval(gasHeartbeatSeconds,gasLiveUntil&&!liveRetry.failures,monotonic,gasLiveAcceptedAt);
      const bool heartbeatReady=(!lastHeartbeatAttempt||uint32_t(now-lastHeartbeatAttempt)>=1000*heartbeatSeconds)&&
        !retryDelayPending(monotonic,heartbeatRetry.at);
      if(heartbeatTurn(rescueMode,heartbeatReady,trendDueNow||turn!=Durable::None,lastWasHeartbeat)){
        transmitHeartbeat(utc);
        if(!lastDeferred)lastWasHeartbeat=true;
        continue;
      }
      const uint32_t sampleAge=now-input.flow.receivedAtMs;
      if(trendDueNow){
        uint32_t retrySeconds=0;
        const TrendReply reply=transmitTrend(trendCurrent,retrySeconds);
        if(!lastDeferred)lastWasHeartbeat=false;
        if(finishTrend(trendCurrent.slot,reply,retrySeconds,false,utc))trendCurrentOpen=false;
        continue;
      }
      const uint32_t serverUTC=serverReferencedUTC(utc,status.clockSkewKnown,status.clockSkewSeconds);
      const bool leaseActive=serverUTC<gasLiveUntil;
      const bool sameSample=gasLiveSampleAttempted&&lastGasLiveSampleMs==input.flow.receivedAtMs;
      const bool intervalDue=!lastGasLiveAttempt||uint32_t(now-lastGasLiveAttempt)>=1000*gasLiveSeconds;
      const bool gasLiveDue=!livePaused&&leaseActive&&input.flow.capturedUTC&&
        !rescueMode&& // the rare sessions belong to stored records
        sampleAge<flow_meter::FRESH_MS&&!sameSample&&intervalDue;
      if(readingsAllowed&&gasLiveDue&&liveMayGo(liveInARow,turn!=Durable::None)){
        ++liveInARow;
        live.lastLiveCapturedUTC=input.flow.capturedUTC;
        live.lastLiveSampleAgeMs=sampleAge;
        Event event;
        const uint32_t previousAttempt=lastGasLiveAttempt;
        lastGasLiveAttempt=now;
        if(gasLive(input.flow.capturedUTC,input.flow.sample,input.flow.alarms,binding,event)){
          const uint32_t start=millis();
          const uint32_t startClockAge=start-input.flow.clockSampleMs;
          if(uint32_t(start-input.flow.receivedAtMs)>=GAS_LIVE_MAX_AGE_MS){
            observeLive(LiveDecision::Stale,input.flow.receivedAtMs,monotonic);
            continue;
          }
          if(startClockAge>=5000){
            observeLive(LiveDecision::Clock,0,monotonic);
            continue;
          }
          if(serverReferencedUTC(input.utc+startClockAge/1000,status.clockSkewKnown,
                                 status.clockSkewSeconds)>=gasLiveUntil){
            observeLive(LiveDecision::NoLease,input.flow.receivedAtMs,monotonic);
            continue;
          }
          gasLiveSampleAttempted=true;
          lastGasLiveSampleMs=input.flow.receivedAtMs;
          lastGasLiveAttempt=start;
          live.lastLiveSentUTC=input.utc+startClockAge/1000;
          ++live.liveAttempts;
          const Sent sent=transmit(event,false,true);
          if(sent==Sent::Deferred){
            // The same or a newer sample may go out after the local wait.
            --live.liveAttempts;gasLiveSampleAttempted=false;lastGasLiveAttempt=previousAttempt;
            continue;
          }
          const bool accepted=sent==Sent::Accepted;
          const uint32_t elapsed=millis()-start;
          live.liveLastHttp=status.httpStatus;
          if(accepted){
            ++live.liveAccepted;
            live.liveLastError[0]=0;
          }else{
            ++live.liveFailures;
            strlcpy(live.liveLastError,status.error,sizeof(live.liveLastError));
          }
          if(statusQ)xQueueOverwrite(statusQ,&status);
          const uint64_t finished=uptimeMs();
          observeLive(LiveDecision::Selected,input.flow.receivedAtMs,finished);
          auto &last=lastResultLog[accepted?1:0];
          if(!last||finished-last>=10000){
            last=finished;
            Serial.printf("[Gas live] result=%s http=%ld error=%s durationMs=%lu lease=%lu\n",
              accepted?"accepted":"failed",(long)live.liveLastHttp,live.liveLastError,
              (unsigned long)elapsed,(unsigned long)live.liveUntilUTC);
          }
        }else{
          observeLive(LiveDecision::Payload,input.flow.receivedAtMs,monotonic);
        }
        continue;
      }
      LiveDecision reason=LiveDecision::Interval;
      if(!readingsAllowed)reason=(heartbeatRefusal.held||readingAuthPaused)?LiveDecision::Blocked:LiveDecision::Clock;
      else if(livePaused||rescueMode)reason=LiveDecision::Backoff;
      else if(!leaseActive)reason=LiveDecision::NoLease;
      else if(input.flow.samplePresent&&sampleAge>=flow_meter::FRESH_MS)reason=LiveDecision::Stale;
      else if(!input.flow.capturedUTC)reason=LiveDecision::NoSample;
      else if(intervalDue&&sameSample)reason=LiveDecision::SameSample;
      observeLive(reason,input.flow.samplePresent?input.flow.receivedAtMs:0,monotonic);
      if(!livePaused)liveInARow=0; // a failed live value keeps the turn of the stored records
      // Trend backlog, oldest first, one record streamed from flash per POST.
      if(turn==Durable::Trend){
        TrendPoint point;
        const TrendIo found=trendArchiveNext(utc,trendSlot(utc),point);
        publishTrend();
        if(found==TrendIo::Done){
          uint32_t retrySeconds=0;
          const TrendReply reply=transmitTrend(point,retrySeconds);
          finishTrend(point.slot,reply,retrySeconds,true,utc);
          if(!lastTrendPost.deferred){lastDurable=Durable::Trend;lastWasHeartbeat=false;}
          continue;
        }
        backlogCheckAt=monotonic+(found==TrendIo::Empty?60000ULL:found==TrendIo::Busy?2000ULL:30000ULL);
      }
      if(turn==Durable::Hourly){
        const Sent sent=transmit(durableEvent,true);
        if(sent!=Sent::Deferred){lastDurable=Durable::Hourly;lastWasHeartbeat=false;}
        finishStored(sent,durableEvent);
      }
      if(heartbeatAcceptedThisBoot&&!clockSafe&&(gasLiveDue||archiveDue))
        reportClockHold();
      continue;
    }
    // Due real-time traffic must not wait behind hundreds of historic
    // checkpoint uploads after a long Wi-Fi outage.
    const bool requested=manualRefreshDue(pendingManualUTC,servedManualUTC,
                                         input.liveCapturedUTC,input.utc,
                                         status.clockSkewKnown?status.clockSkewSeconds:0);
    const bool periodic=!lastLive||uint32_t(now-lastLive)>=TELEMETRY_PERIOD_MS;
    const bool liveDue=!livePaused&&!rescueMode&&mounted&&input.live&&profiles::valid(input.profile)&&
      !strcmp(profiles::get(input.profile).key,binding.profile)&&
      powerLiveDue(periodic,requested,pendingManualUTC,refusedManualUTC);
    const bool heartbeatReady=heartbeatDue(now,lastHeartbeatAttempt)&&
      !retryDelayPending(monotonic,heartbeatRetry.at);
    const bool archiveDue=durableEvent.size&&input.durable&&!storedPaused;
    if(readingsAllowed&&archiveDue&&
       !yieldBackfill(backfillBurst,(hasOutstandingLive&&!rescueMode)||liveDue,heartbeatReady)){
      finishStored(transmit(durableEvent,true),durableEvent);
      if(backfillBurst<BACKFILL_BURST_LIMIT)++backfillBurst;
      continue;
    }
    // Presence uses the same authenticated HTTPS route as readings.
    if(readingsAllowed&&!hasOutstandingLive&&liveDue){
      ++liveSequence;
      if(!liveSequence)++liveSequence;
      if(telemetry(input.liveCapturedUTC,input.liveEnergy,binding,bootId,liveSequence,outstandingLive,
                   input.currentValid,input.liveCurrentA)){
        hasOutstandingLive=true;
        outstandingCreatedAt=uptimeMs();
        outstandingManualUTC=requested?pendingManualUTC:0;
      }
    }
    // A queued reading always has priority; heartbeat cannot starve backlog.
    // Both use the same request spacing, verified TLS and quiet-window guard.
    if(readingsAllowed&&hasOutstandingLive&&!livePaused&&!rescueMode){
      backfillBurst=0;
      const Sent sent=transmit(outstandingLive,false);
      if(sent==Sent::Accepted||sent==Sent::Refused){
        hasOutstandingLive=false;lastLive=millis();
        if(outstandingManualUTC&&sent==Sent::Accepted){
          servedManualUTC=outstandingManualUTC;
          status.lastManualServedUTC=servedManualUTC;
          if(pendingManualUTC==servedManualUTC)pendingManualUTC=0;
        }
        // Not reported as served: the website still waits for a reading.
        if(outstandingManualUTC&&sent==Sent::Refused)refusedManualUTC=outstandingManualUTC;
        outstandingManualUTC=0;
      }
      continue;
    }
    if(heartbeatReady){
      backfillBurst=0;
      transmitHeartbeat(input.utc);
      continue;
    }
    if(heartbeatAcceptedThisBoot&&!clockSafe&&
       ((archiveDue&&input.active.number&&input.durable)||liveDue||(hasOutstandingLive&&!livePaused)))
      reportClockHold();
    if(status.phase==1){
      // Keep a failed heartbeat visible until the next genuine signed ACK.
      const char *reason=status.heartbeatError[0]?status.heartbeatError:
        !status.heartbeatAccepted?"waiting_for_heartbeat":
        !mounted?"heartbeat_accepted_storage_unavailable":
        !input.live?"heartbeat_accepted_waiting_for_meter":"heartbeat_accepted";
      if(strcmp(status.error,reason))report(reason,1);
    }
  }
}
} // namespace
// The TLS library reads and writes its socket through these two functions. The
// linker puts them in front of the originals (tools/pio_tls_wrap.py).
extern "C" int __real_mbedtls_net_recv(void *socket,unsigned char *bytes,size_t size);
extern "C" int __real_mbedtls_net_send(void *socket,const unsigned char *bytes,size_t size);
extern "C" int __wrap_mbedtls_net_recv(void *socket,unsigned char *bytes,size_t size){
  if(xTaskGetCurrentTaskHandle()==requestTask){
    const uint64_t now=uptimeMs();
    if(!requestClock.mayGoOn(now))return MBEDTLS_ERR_NET_RECV_FAILED;
    requestClock.reading(now);
  }
  return __real_mbedtls_net_recv(socket,bytes,size);
}
extern "C" int __wrap_mbedtls_net_send(void *socket,const unsigned char *bytes,size_t size){
  const bool ours=xTaskGetCurrentTaskHandle()==requestTask;
  if(ours){
    const uint64_t now=uptimeMs();
    if(!requestClock.mayGoOn(now))return MBEDTLS_ERR_NET_SEND_FAILED;
    requestClock.writing(now);
  }
  const int sent=__real_mbedtls_net_send(socket,bytes,size);
  if(ours&&sent>0)requestClock.wrote(uptimeMs());
  return sent;
}

constexpr char SITE_NAMESPACE[]="iotsite",SITE_KEY[]="rec";
constexpr size_t SITE_HEADER=9,SITE_RECORD_MAX=SITE_HEADER+255+SITE_CA_MAX+2;
// Every certificate must parse and be a CA: the website server's own leaf
// rotates (Caddy: 12 h), so only its root is a stable trust anchor.
bool validSiteCa(const char *pem,size_t length){
  if(!length)return true;
  if(length>SITE_CA_MAX||!strstr(pem,"-----BEGIN CERTIFICATE-----")||strstr(pem,"PRIVATE KEY"))return false;
  mbedtls_x509_crt crt;mbedtls_x509_crt_init(&crt);
  bool ok=mbedtls_x509_crt_parse(&crt,reinterpret_cast<const unsigned char*>(pem),length+1)==0;
  unsigned count=0;
  for(const mbedtls_x509_crt *c=&crt;ok&&c&&c->version;c=c->next){++count;if(mbedtls_x509_crt_get_ca_istrue(c)!=1)ok=false;}
  mbedtls_x509_crt_free(&crt);
  return ok&&count>0&&count<=3;
}
void loadSiteOverride(){
  Preferences store;
  if(!store.begin(SITE_NAMESPACE,true))return;
  const size_t size=store.getBytesLength(SITE_KEY);
  if(!size){store.end();return;}
  uint8_t *bytes=static_cast<uint8_t*>(malloc(SITE_RECORD_MAX));
  bool ok=bytes&&size>=SITE_HEADER+2&&size<=SITE_RECORD_MAX&&store.getBytes(SITE_KEY,bytes,size)==size;
  store.end();
  size_t urlLength=0,caLength=0;
  if(ok){
    urlLength=bytes[5]|(size_t(bytes[6])<<8);caLength=bytes[7]|(size_t(bytes[8])<<8);
    ok=!memcmp(bytes,"SITE",4)&&bytes[4]==1&&urlLength&&urlLength<sizeof(siteEndpoint)&&
       caLength<=SITE_CA_MAX&&size==SITE_HEADER+urlLength+caLength+2&&
       crc16(bytes,size-2)==(uint16_t(bytes[size-2])|(uint16_t(bytes[size-1])<<8));
  }
  if(ok){
    memcpy(siteEndpoint,bytes+SITE_HEADER,urlLength);siteEndpoint[urlLength]=0;
    memcpy(siteCa,bytes+SITE_HEADER+urlLength,caLength);siteCa[caLength]=0;
    ok=strlen(siteEndpoint)==urlLength&&strlen(siteCa)==caLength&&validSiteCa(siteCa,caLength);
  }
  free(bytes);
  if(ok){
    endpoint=siteEndpoint;
    Serial.printf("[IoT] website endpoint set over USB, trust=%s\n",siteCa[0]?"private CA":"public CA bundle");
  }else{
    memset(siteEndpoint,0,sizeof(siteEndpoint));memset(siteCa,0,sizeof(siteCa));
    Serial.println("[IoT] stored website endpoint is invalid; using the compiled endpoint");
  }
}
bool start(SemaphoreHandle_t filesystemMutex,bool filesystemMounted){
  binding=Binding{};
  snprintf(binding.device,sizeof(binding.device),"%s",deviceId);
  snprintf(binding.meter,sizeof(binding.meter),"%s",meterId);
  snprintf(binding.profile,sizeof(binding.profile),"%s",meterProfile);
  status=Status{};status.localHeaderPresent=IOT_LOCAL_HEADER_PRESENT!=0;
  loadSiteOverride();
#if defined(CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC) && CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC
  status.tlsAllocatorPsram=true;
#endif
  const char *issue=provisionIssue();status.configured=issue==nullptr;
  if(!IOT_DEV_ENABLED){status.phase=0;return true;}
  if(issue){report(issue,4);return false;}
  snprintf(status.bindingProfile,sizeof(status.bindingProfile),"%s",binding.profile);
  filesystem=filesystemMutex;mounted=filesystemMounted;
  if(!filesystem){report("filesystem_mutex_unavailable",4);return false;}
  fingerprint=bindingFingerprint(binding);
  // Top bit clear: the Adaptive-LoRa path sets it, so live_<boot>_<seq> never repeats across paths.
  bootId=adaptive::httpsBootId(esp_random());
  incoming=xQueueCreate(1,sizeof(Input));statusQ=xQueueCreate(1,sizeof(Status));
  if(!incoming||!statusQ){report("queue_allocation_failed",4);return false;}
  status.enabled=true;status.archiveReady=mounted;
  if(!mounted){
    snprintf(status.archiveError,sizeof(status.archiveError),"%s","filesystem_unavailable");
    report("filesystem_unavailable_heartbeat_only",1);
  }else report("waiting_for_wifi_rtc",1);
  if(xTaskCreatePinnedToCore(worker,"iot-https-uplink",13312,nullptr,1,&uplinkTask,0)!=pdPASS){
    status.enabled=false;report("task_allocation_failed",4);return false;
  }
  ready=true;return true;
}
void update(const CaptureDay &active,const CaptureDay &previous,
            bool captureDurable,bool stationOnline,bool clockValid,uint32_t utc,
            uint32_t liveCapturedUTC,bool telemetryValid,double telemetryKWh,uint8_t profile,
            bool currentValid,double currentA,const FlowInput &flow){
  if(!ready)return;
  Input input{};
  input.active=active;input.previous=previous;input.durable=captureDurable;
  input.station=stationOnline;input.clock=clockValid;input.utc=utc;
  input.liveCapturedUTC=liveCapturedUTC;
  input.live=telemetryValid;input.liveEnergy=telemetryKWh;input.profile=profile;
  input.currentValid=currentValid;input.liveCurrentA=currentA;
  input.flow=flow;
  xQueueOverwrite(incoming,&input);
}
TaskHandle_t uplinkTaskHandle(){return uplinkTask;}
Status readStatus(){
  // The worker owns mutable state. Web/loop consumers read only the queued copy.
  Status out{};
  if(statusQ)xQueuePeek(statusQ,&out,0);
  else out=status; // startup/disabled state, before a worker exists
  return out;
}
void setSuspended(bool loraTransport){suspendedForLoRa.store(loraTransport,std::memory_order_relaxed);}
uint32_t deviceFingerprint(){
  static const uint32_t value=IOT_LOCAL_HEADER_PRESENT?lora_app::deviceFingerprint(deviceId):0;
  return value;
}
bool websiteHeaderPresent(){return IOT_LOCAL_HEADER_PRESENT!=0;}
const char *storeSiteOverride(const char *url,const char *caPem){
  const size_t urlLength=strnlen(url,256),caLength=strnlen(caPem,SITE_CA_MAX+1);
  if(urlLength>=sizeof(siteEndpoint))return "endpoint_too_long";
  Binding probe{};
  snprintf(probe.device,sizeof(probe.device),"%s",deviceId);
  snprintf(probe.meter,sizeof(probe.meter),"%s",meterId);
  snprintf(probe.profile,sizeof(probe.profile),"%s",meterProfile);
  if(const char *issue=validateProvision(true,probe,token,url,true))return issue;
  if(!validSiteCa(caPem,caLength))return "website_ca_invalid";
  const size_t size=SITE_HEADER+urlLength+caLength+2;
  uint8_t *bytes=static_cast<uint8_t*>(malloc(size));
  if(!bytes)return "low_memory";
  memcpy(bytes,"SITE",4);bytes[4]=1;
  bytes[5]=uint8_t(urlLength);bytes[6]=uint8_t(urlLength>>8);bytes[7]=uint8_t(caLength);bytes[8]=uint8_t(caLength>>8);
  memcpy(bytes+SITE_HEADER,url,urlLength);memcpy(bytes+SITE_HEADER+urlLength,caPem,caLength);
  const uint16_t crc=crc16(bytes,size-2);bytes[size-2]=uint8_t(crc);bytes[size-1]=uint8_t(crc>>8);
  Preferences store;bool ok=store.begin(SITE_NAMESPACE,false);
  if(ok)ok=store.putBytes(SITE_KEY,bytes,size)==size;
  if(ok){
    uint8_t *verify=static_cast<uint8_t*>(malloc(size));
    ok=verify&&store.getBytesLength(SITE_KEY)==size&&store.getBytes(SITE_KEY,verify,size)==size&&!memcmp(bytes,verify,size);
    free(verify);
  }
  store.end();free(bytes);
  return ok?"":"website_storage_failed";
}
void requestProbe(){probeRequested.store(true,std::memory_order_relaxed);}
bool clearSiteOverride(){
  Preferences store;
  if(!store.begin(SITE_NAMESPACE,false))return false;
  const bool ok=!store.isKey(SITE_KEY)||store.remove(SITE_KEY);
  store.end();return ok;
}
const char *compiledMeterProfile(){
  return IOT_LOCAL_HEADER_PRESENT&&meterProfile[0]?meterProfile:nullptr;
}
} } // namespace fort::iot
