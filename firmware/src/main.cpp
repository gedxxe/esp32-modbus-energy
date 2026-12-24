#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include "station_nvs.h"
#include <LittleFS.h>
#include <Adafruit_SSD1306.h>
#include <RTClib.h>
#include <ArduinoJson.h>
#include <esp_task_wdt.h>
#include <esp_system.h>
#include <esp_mac.h>
#include <esp_partition.h>
#include <esp_littlefs.h>
#include <esp_core_dump.h>
#include <esp_app_desc.h>
#include <esp_attr.h>
#include <nvs.h>
#ifndef CONFIG_ESP_BROWNOUT_DET
#error "Brownout detection must remain enabled for the physical logger"
#endif
#include <esp_flash_encrypt.h>
#include <esp_wifi.h>
#include <esp_netif_sntp.h>
#include <lwip/sockets.h>
#include <errno.h>
#include <sys/time.h>
#include <atomic>
#include <memory>
#include <new>
#include "board.h"
#include "device_identity.h"
#include "energy.h"
#include "energy_gate.h"
#include "checkpoint_log.h"
#include "debounce.h"
#include "web_ui.h"
#include "storage_recovery_page.h"
#include "storage_probe.h"
#include "storage_inspect.h"
#include "version.h"
#include "recovery.h"
#include "verified_record.h"
#include "settings_bank.h"
#include "capture_archive.h"
#include "station_files.h"
#include "archive_retention.h"
#include "capture_recovery_scan.h"
#include <esp_timer.h>
#include "lora_service.h"
#include "lora_web.h"
#include "iot_uplink.h"
#include "iot_status_web.h"
#include "iot_contract.h"
#include "scan.h"
#include "meter_config.h"
#include "meter_registry_store.h"
#include "meter_lab_web.h"
#include "led.h"
#include "host_header.h"
#include "heap_gate.h"
#include "uplink_cursor.h"
#include "uplink_policy.h"
#include "uart_history.h"
#include "flow_meter.h"
#include "meter_mode.h"
#include "ntp_carry.h"
#include "ntp_server.h"
#include "esp_rtc_time.h"
#include "flow_alarms.h"
#include "flow_archive.h"
#include "adaptive_lora_link.h"
#include "adaptive_lora_sender.h"
#include "adaptive_lora_web.h"
#include "adaptive_lora_profile.h"
#include "web_fonts.h"
#include "iot_archive_path.h"
#include "process_monitor.h"
#include <FortDiagnostics.h>
#include <MeterReadings.h>
#include "clock_guard.h"
#include "clock_source.h"
#include "rtc_bus_policy.h"
#include "rtc_repair.h"
#include "command_policy.h"
#include "bounded_web_server.h"
#include "network_settings.h"
#include "network_attempt.h"
#include "wifi_scan_radio.h"
#include "wifi_bench_scan.h"
#include "crash_report.h"
#include "json_text.h"
#include "enterprise_wifi.h"
#include "press_approval.h"
#include "clock_trust.h"
#include "build_clock.h"
#include <esp_heap_caps.h>
#include "screen_saver.h"
#include "buzzer.h"
#include "oled_frames.h"

SET_LOOP_TASK_STACK_SIZE(16384);
using namespace fort;
static_assert(ARDUINO_RUNNING_CORE==0,"UI must run on core 0");
HardwareSerial bus(1);
Adafruit_SSD1306 oled(128,64,&Wire1,PIN_OLED_RESET);
void serviceHTTP();
#if defined(STATION_STRESS)
void startStressHarness(); // bench-only, src/stress_harness.cpp
#endif
BoundedWebServer server(80,serviceHTTP);
extern crash::Summary crashSummary;
void addCrashJSON(JsonObject d,bool history);
bool requestFromProtectedAP();
void recordBootHistory();
SemaphoreHandle_t i2cMutex,fsMutex;
QueueHandle_t snapshotQueue,commandQueue,networkQueue;
bool oledOK=false,apOK=false;
DeviceIdentity unitIdentity;
String apiToken;
IdleScreen idleScreen;uint16_t lastIdleFrame=0xffff;

// Wi-Fi driver calls stay on core 0. Only core 1 writes the credential record.
struct NetworkUpdate {NetworkSettings settings{};PeerStorage peer{};bool stored=true,deferred=false;};
NetworkSettings activeNetwork{},pendingNetwork{};
PeerStorage activePeer{},pendingPeer{};
NetworkPolicy networkPolicy;
QueueHandle_t networkCAQueue,networkEventQueue;
QueueHandle_t peerSaveQueue,peerResultQueue;
struct PeerSave {char ssid[33]={};PeerCertificate previous{},candidate{};};
struct PeerSaveResult {PeerStorage peer{};bool saved=false;};
bool peerSavePending=false;
// One question at a time. The subject is the number of the connection attempt whose
// certificate is on the OLED, or DUMP_SUBJECT for the download of the core dump.
PressApproval approval;
bool approvesDump=false;
constexpr uint32_t DUMP_SUBJECT=1;
ApprovedDownload dumpDownload;
const char *peerError="";
QueueHandle_t ntpClockQueue;
struct NetworkCAInput {uint32_t token=0;char pem[NETWORK_CA_MAX+1]={};};
// The mailbox carries an owning pointer, so its 4 KB exist only while a
// certificate is being provisioned.
std::unique_ptr<NetworkCAInput> takeNetworkCA(){
  NetworkCAInput *staged=nullptr;
  if(xQueueReceive(networkCAQueue,&staged,0)!=pdTRUE)staged=nullptr;
  return std::unique_ptr<NetworkCAInput>(staged);
}
struct NetworkEvent {WiFiEvent_t type;uint32_t at=0;uint16_t reason=0;char ssid[33]={};};
std::atomic<uint32_t> networkEventDrops{0};
uint32_t networkEventOverflowCount=0; // Core-0 aggregate of callback queue overflow.
NetworkAttempt networkAttempt;
EnterpriseWiFi stationDriver;
// Core-0 clock copy comes only from the existing core-1 snapshot queue.
struct NetworkClockCopy {uint32_t utc=0,sampled=0,revision=0;bool valid=false;};
NetworkClockCopy networkClockCopy;
uint32_t systemClockRevision=UINT32_MAX;
// Allocated by the first login with an uploaded CA and then kept, because the
// EAP client holds the pointer for as long as the login exists.
char *stationCA=nullptr;uint32_t networkCAToken=0;
bool networkClock(uint32_t &utc);
void syncSystemClock();
void tickSntp();
void writePeerView(JsonObject view,const PeerCertificate &certificate){
  char digest[65];
  formatCAHash(certificate.hash,digest);
  view["fingerprint"]=String(digest);
  view["commonName"]=String(certificate.commonName);
  view["issuer"]=String(certificate.issuer);
}
void startStation(){
  if(activeNetwork.mode==NETWORK_AP)return;
  networkAttempt.prepare(millis(),activeNetwork.auth==NETWORK_PEAP);
  stationDriver.authenticationPaused=false;peerError="";
  // Cancel association without waiting on Arduino's cached WL_CONNECTED flag.
  // A station with no current association needs no DISCONNECTED event.
  esp_err_t code=esp_wifi_disconnect();
  if(code!=ESP_OK&&code!=ESP_ERR_WIFI_NOT_CONNECT){
    networkAttempt.fail(millis(),"station_config_failed",0,code);
    Serial.printf("[WiFi] attempt=%lu step=disconnect code=%ld\n",(unsigned long)networkAttempt.id,(long)code);
  }
}
// Without DS3231 or SNTP time, raise only the TLS system clock to the build
// date so PEAP can check certificate dates. syncSystemClock() replaces it
// with the real time once a trusted source exists; records never read it.
constexpr size_t PEAP_MIN_LARGEST_BLOCK=18432,PEAP_MIN_FREE_HEAP=40960;
bool raiseTlsClockFloor(){
  if(time(nullptr)>=time_t(BUILD_DATE_FLOOR_UTC))return true;
  timeval floor{time_t(BUILD_DATE_FLOOR_UTC),0};
  if(settimeofday(&floor,nullptr)!=0)return false;
  systemClockRevision=UINT32_MAX;
  Serial.println("[WiFi] no trusted clock yet: PEAP certificate dates checked against the build date");
  return true;
}
void beginStation(){
  networkAttempt.connecting(millis());
  if(activeNetwork.pinServer&&!activePeer.healthy){
    peerError="enterprise_peer_storage";
    stationDriver.authenticationPaused=true;
    networkAttempt.fail(millis(),"enterprise_authentication_rejected");
    return;
  }
  bool certificate=true;
  const bool customCA=activeNetwork.auth==NETWORK_PEAP&&hasCustomNetworkCA(activeNetwork);
  if(customCA&&!stationCA)stationCA=static_cast<char*>(malloc(NETWORK_CA_MAX+1));
  if(stationCA)memset(stationCA,0,NETWORK_CA_MAX+1);
  if(customCA&&!stationCA){networkAttempt.fail(millis(),"enterprise_heap_wait");return;}
  if(customCA){certificate=false;if(xSemaphoreTake(fsMutex,pdMS_TO_TICKS(100))==pdTRUE){certificate=loadNetworkCA(LittleFS,activeNetwork.caHash,stationCA);xSemaphoreGive(fsMutex);}}
  // PEAP runs a TLS handshake inside EAP: a 16.7 KB record buffer plus about
  // 28 KB in total (Gateway bench on Midea: 73.5 KB free, 45.5 KB minimum).
  // A LoRa turn also holds the Adaptive runtime and its stack (docs/REFERENCE.md).
  // A handshake started with too little heap failed at the AP (reasons 8, 8,
  // 23) and drove the heap to 384 bytes. Defer without contacting RADIUS instead, so
  // a memory shortfall can never count as a rejected login.
  if(activeNetwork.auth==NETWORK_PEAP){
    const uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    const size_t freeBytes=heap_caps_get_free_size(caps),largest=heap_caps_get_largest_free_block(caps);
    if(largest<PEAP_MIN_LARGEST_BLOCK||freeBytes<PEAP_MIN_FREE_HEAP){
      networkAttempt.fail(millis(),"enterprise_heap_wait");
      Serial.printf("[WiFi] attempt=%lu auth=peap result=enterprise_heap_wait free=%u largest=%u\n",
                    (unsigned long)networkAttempt.id,unsigned(freeBytes),unsigned(largest));
      return;
    }
  }
  uint32_t utc=0;bool clock=networkClock(utc);
  if(!clock&&activeNetwork.auth==NETWORK_PEAP&&raiseTlsClockFloor()){utc=BUILD_DATE_FLOOR_UTC;clock=true;}
  const PeerCertificate *peer=activeNetwork.pinServer?&activePeer.certificate:nullptr;
  bool started=stationDriver.begin(activeNetwork,certificate&&stationCA?stationCA:nullptr,clock,utc,peer,networkAttempt.id);
  if(!started)networkAttempt.fail(millis(),stationDriver.error,0,stationDriver.apiCode);
  Serial.printf("[WiFi] attempt=%lu auth=%s result=%s step=%s code=%ld\n",(unsigned long)networkAttempt.id,networkAuthName(activeNetwork.auth),started?"started":stationDriver.error,stationDriver.apiStep,(long)stationDriver.apiCode);
}

bool networkStored=true,networkPending=false,networkAwaitingSave=false;
uint32_t networkPendingAt=0,networkCommand=0,lastNetworkTick=0,apAddress=0xC0A80401,lastAPTry=0;
uint32_t ipv4(const IPAddress &ip){return (uint32_t(ip[0])<<24)|(uint32_t(ip[1])<<16)|(uint32_t(ip[2])<<8)|ip[3];}
IPAddress ipv4Address(uint32_t value){return IPAddress(value>>24,(value>>16)&255,(value>>8)&255,value&255);}
bool stationHasAddress(){return WiFi.status()==WL_CONNECTED&&WiFi.SSID()==activeNetwork.ssid&&ipv4(WiFi.localIP())!=0;}
bool stationReady(){return activeNetwork.mode!=NETWORK_AP&&networkAttempt.stage==NetworkAttempt::ONLINE&&stationHasAddress();}
bool startAP(uint32_t address){
  lastAPTry=millis();if(!address)return false;
  if(!WiFi.enableAP(true))return false;
  IPAddress ip=ipv4Address(address),mask(255,255,255,0);
  bool ready=WiFi.softAPConfig(ip,ip,mask)&&WiFi.softAP(unitIdentity.apSSID,AP_PASSWORD,6,false,4);
  if(ready)apAddress=address;else Serial.println("[WiFi] AP start failed. Retrying without stopping acquisition");return ready;
}
void applyNetwork(const NetworkSettings &settings,const PeerStorage &peer={}){
  networkAttempt.idle();activeNetwork=settings;activePeer=peer;peerError="";
  networkPolicy.begin(settings.mode,millis(),settings.auth==NETWORK_PEAP?60000:NETWORK_RETRY_MS,esp_random()|1UL);
  if(settings.mode!=NETWORK_AP&&!settings.pinServer&&!peapServerNameConfigured(settings))
    Serial.println("[WiFi] SECURITY WARNING: PEAP RADIUS certificate server-name check is not configured; contact IT for the exact trusted server name");
  WiFi.setAutoReconnect(false);if(WiFi.getMode()&WIFI_MODE_STA)WiFi.disconnectAsync(false,false);
  // Disable the active EAP client while the station interface still exists.
  // Switching to AP-only first can leave an Enterprise session uncleared.
  if(settings.mode==NETWORK_AP&&!stationDriver.reset())
    Serial.printf("[WiFi] EAP cleanup step=%s code=%ld\n",stationDriver.apiStep,(long)stationDriver.apiCode);
  WiFi.mode(settings.mode==NETWORK_AP?WIFI_AP:WIFI_AP_STA);WiFi.setSleep(false);
  apOK=startAP(settings.apIP);
  if(settings.mode!=NETWORK_AP)startStation();
}
void networkNotice(const char *message){Serial.printf("[WiFi] %s\n",message);}
void syncNetworkCommandResult();
void tickWiFiScan();
bool wifiScanRunning();
bool resumeStationAfterScan=false;
void confirmStationOnline(){
  networkAttempt.online();stationDriver.online();
  static bool first=true;
  if(first){first=false;heap::bootStage("station connected");}
  Serial.printf("[WiFi] attempt=%lu result=online ip=%s\n",(unsigned long)networkAttempt.id,WiFi.localIP().toString().c_str());
}
void failStationPeer(const char *error){
  peerError=error;stationDriver.authenticationPaused=true;
  networkAttempt.fail(millis(),"enterprise_authentication_rejected");
  WiFi.disconnectAsync(false,false);
  Serial.printf("[WiFi] attempt=%lu result=%s\n",(unsigned long)networkAttempt.id,error);
}
// The certificate that waits for an operator, or an empty one. An attempt never changes it.
PeerCertificate peerCandidate(){
  if(activeNetwork.mode==NETWORK_AP||!activeNetwork.pinServer||peerSavePending||networkAwaitingSave||networkPending||
     (strcmp(peerError,"enterprise_peer_changed")&&strcmp(peerError,"enterprise_peer_new")))return {};
  const auto candidate=enterprisePeerObservation(networkAttempt.id).changed;
  return peerSaveAllowed(activePeer,activePeer.certificate,candidate)?candidate:PeerCertificate{};
}
bool queuePeerSave(const PeerCertificate &candidate){
  if(!candidate.present())return false;
  PeerSave request;
  strlcpy(request.ssid,activeNetwork.ssid,sizeof(request.ssid));
  request.previous=activePeer.certificate;
  request.candidate=candidate;
  if(xQueueSend(peerSaveQueue,&request,0)!=pdTRUE)return false;
  peerSavePending=true;peerError="";
  return true;
}
void tickPeerResult(){
  PeerSaveResult result;
  if(xQueueReceive(peerResultQueue,&result,0)!=pdTRUE)return;
  peerSavePending=false;
  activePeer=result.peer;
  if(!result.saved){
    failStationPeer("enterprise_peer_storage");
    return;
  }
  Serial.println("[WiFi] RADIUS leaf fingerprint approved with USER and saved");
  startStation();
}
void failUnknownPeer(){failStationPeer(activePeer.certificate.present()?"enterprise_peer_changed":"enterprise_peer_new");}
void tickNetwork(){
  syncNetworkCommandResult();tickWiFiScan();syncSystemClock();
  tickPeerResult();
  if(activeNetwork.pinServer&&!peerSavePending&&!peerError[0]&&
     networkAttempt.stage!=NetworkAttempt::IDLE&&networkAttempt.stage!=NetworkAttempt::PREPARING&&
     enterprisePeerObservation(networkAttempt.id).changed.present())
    failUnknownPeer();
  NetworkEvent event;
  while(xQueueReceive(networkEventQueue,&event,0)==pdTRUE){
    if(activeNetwork.mode==NETWORK_AP||!networkAttempt.accepts(event.at))continue;
    // A delayed DISCONNECTED callback for the old SSID must not abort the new
    // connection attempt. A prior LOST_IP cannot belong to a still-addressing
    // attempt; the latter already has a bounded DHCP timeout.
    if((event.type==ARDUINO_EVENT_WIFI_STA_CONNECTED||
        event.type==ARDUINO_EVENT_WIFI_STA_DISCONNECTED)&&
       !wifiEventMatchesSSID(activeNetwork.ssid,event.ssid))continue;
    if(event.type==ARDUINO_EVENT_WIFI_STA_LOST_IP&&networkAttempt.stage!=NetworkAttempt::ONLINE)continue;
    if(event.type==ARDUINO_EVENT_WIFI_STA_CONNECTED){
      if(strcmp(event.ssid,activeNetwork.ssid)||networkAttempt.stage!=NetworkAttempt::CONNECTING)continue;
      if(activeNetwork.pinServer){
        const auto observation=enterprisePeerObservation(networkAttempt.id);
        if(observation.changed.present()){failUnknownPeer();continue;}
        if(!observation.accepted.present()||!samePeer(activePeer.certificate,observation.accepted)){
          failStationPeer("enterprise_peer_no_leaf");continue;
        }
      }
      networkAttempt.associated(event.at);
    }else if(event.type==ARDUINO_EVENT_WIFI_STA_GOT_IP){
      if((networkAttempt.stage==NetworkAttempt::ADDRESSING||networkAttempt.stage==NetworkAttempt::ONLINE)&&stationHasAddress())
        confirmStationOnline();
    }else{
      stationDriver.disconnected(event.reason);
      const char *error=event.type==ARDUINO_EVENT_WIFI_STA_LOST_IP?"dhcp_timeout":stationDriver.error[0]?stationDriver.error:"link_lost";
      networkAttempt.fail(event.at,error,event.reason,stationDriver.apiCode);
      Serial.printf("[WiFi] attempt=%lu result=%s reason=%u code=%ld\n",(unsigned long)networkAttempt.id,error,event.reason,(long)stationDriver.apiCode);
    }
  }
  uint32_t now=millis();NetworkUpdate update;
  if(networkAttempt.stage==NetworkAttempt::ONLINE&&!stationReady())networkAttempt.fail(now,"link_lost");
  const uint32_t dropped=networkEventDrops.exchange(0);
  networkEventOverflowCount+=dropped;
  if(dropped&&activeNetwork.mode!=NETWORK_AP){networkAttempt.fail(now,"network_event_overflow");WiFi.disconnectAsync(false,false);}
  if(xQueueReceive(networkQueue,&update,0)==pdTRUE){
    networkStored=update.stored;networkAwaitingSave=false;
    if(update.deferred){pendingNetwork=update.settings;pendingPeer=update.peer;networkPending=true;networkPendingAt=now;}
    else if(!sameNetwork(activeNetwork,update.settings))applyNetwork(update.settings,update.peer);
  }
  if(networkPending&&uint32_t(now-networkPendingAt)>=NETWORK_APPLY_DELAY_MS){networkPending=false;applyNetwork(pendingNetwork,pendingPeer);}
  now=millis(); // applyNetwork() creates a newer attempt timestamp than this tick's initial now.
  // Reconcile actual association before evaluating the preparation deadline.
  // HTTP service can delay this tick beyond the former two-second window.
  if(networkAttempt.stage==NetworkAttempt::PREPARING&&uint32_t(now-networkAttempt.changed)>=250&&!wifiScanRunning()){
    wifi_ap_record_t previous{};esp_err_t code=esp_wifi_sta_get_ap_info(&previous);
    if(code==ESP_ERR_WIFI_NOT_CONNECT)beginStation();
    else if(code!=ESP_OK)networkAttempt.fail(now,"station_config_failed",0,code);
  }
  now=millis();
  const char *expired=networkAttempt.expired(now);
  if(expired[0]){networkAttempt.fail(now,expired);WiFi.disconnectAsync(false,false);Serial.printf("[WiFi] attempt=%lu result=%s\n",(unsigned long)networkAttempt.id,expired);}
  if(uint32_t(now-lastNetworkTick)<250)return;
  lastNetworkTick=now;bool ready=stationReady();
  tickSntp();
  bool retry=networkPolicy.update(now,ready,networkAttempt.retryAllowed(now));
  uint32_t usableUTC=0;if(activeNetwork.auth==NETWORK_PEAP&&!ready&&!wifiScanRunning()&&!networkPending&&!networkAttempt.active()&&strcmp(networkAttempt.error,"enterprise_clock_required")==0&&networkClock(usableUTC))retry=true;
  if(networkPolicy.apWanted(now)){
    uint32_t address=ready?chooseAPAddress(ipv4(WiFi.localIP()),ipv4(WiFi.subnetMask()),activeNetwork.apIP):apAddress;
    if((!apOK||address!=apAddress)&&uint32_t(now-lastAPTry)>=3000)apOK=startAP(address);
  }else if(apOK&&WiFi.enableAP(false)){apOK=false;}
  if(stationDriver.authenticationPaused)resumeStationAfterScan=false;
  if((retry||resumeStationAfterScan)&&!wifiScanRunning()&&!stationDriver.authenticationPaused&&!peerSavePending){resumeStationAfterScan=false;startStation();}
  else if(stationDriver.authenticationPaused&&!wifiScanRunning()&&peerCandidate().present()&&
          peerRetryDue(enterprisePeerObservation(networkAttempt.id),approval.holdsButton(),now,networkAttempt.failedAt)){
    Serial.println("[WiFi] refused certificate: next attempt");
    startStation();
  }
}
struct WiFiEntry {char ssid[33]={};int32_t rssi=0;uint8_t auth=0,channel=0;};
struct WiFiScanView:WiFiScanPolicy {WiFiEntry rows[16]{};uint8_t count=0;uint32_t generation=0;int32_t driverCode=0;};
WiFiScanView wifiScan;
std::atomic<bool> wifiBenchRequested{false};
// Bench RF scan target: "Midea" for wifi-scan-midea, the saved SSID for wifi-scan-ssid.
char wifiBenchSsid[33]="Midea";
std::atomic<bool> wifiBenchSaved{false};
WiFiBenchScan wifiBench(wifiBenchSsid);
bool wifiBenchRunning=false; // Core 0, only for an explicit serial scan.
struct WiFiScanDone {uint32_t status=0,atMs=0;};
QueueHandle_t wifiScanDoneQueue;
bool wifiScanRunning(){return wifiScan.running;}
bool supportedWiFiAuth(uint8_t auth){return auth==WIFI_AUTH_WPA2_ENTERPRISE||auth==WIFI_AUTH_WPA_PSK||auth==WIFI_AUTH_OPEN||auth==WIFI_AUTH_WPA2_PSK||auth==WIFI_AUTH_WPA_WPA2_PSK||auth==WIFI_AUTH_WPA3_PSK||auth==WIFI_AUTH_WPA2_WPA3_PSK;}
void finishWiFiScan(bool ok,const char *error=""){
  if(wifiBenchRunning){
    wifiBench.stop();
    Serial.printf("[WiFi bench] result=%s matches=%u\n",ok?"ready":error,wifiBench.matches());
    wifiBenchRunning=false;
  }
  wifiScan.finish(millis(),ok,error);
  if(activeNetwork.mode==NETWORK_AP)WiFi.enableSTA(false);
  Serial.printf("[WiFi scan] generation=%lu attempts=%u result=%s code=%ld networks=%u\n",(unsigned long)wifiScan.generation,wifiScan.attempts,ok?"ready":error,(long)wifiScan.driverCode,wifiScan.count);
}
bool startWiFiScan(){
  if(networkPending||networkAwaitingSave||peerSavePending||!wifiScan.begin(millis()))return false;
  ++wifiScan.generation;wifiScan.driverCode=0;
  // Stop an unfinished association, while preserving an established client link.
  bool connected=stationReady();
  if(!WiFi.enableSTA(true)){finishWiFiScan(false,"radio_enable");return true;}
  if(!connected){networkAttempt.idle();WiFi.disconnectAsync(false,false);resumeStationAfterScan=activeNetwork.mode!=NETWORK_AP;}
  clearWiFiScanRadio();xQueueReset(wifiScanDoneQueue);
  return true;
}
void tickWiFiScan(){
  if(wifiBenchRequested.exchange(false)){
    const bool saved=wifiBenchSaved.exchange(false);
    // The promiscuous observer reads wifiBenchSsid: change it only while idle.
    if(!wifiBenchRunning)strlcpy(wifiBenchSsid,saved?activeNetwork.ssid:"Midea",sizeof(wifiBenchSsid));
    if(!wifiBenchSsid[0]||wifiBenchRunning){
      Serial.println("[WiFi bench] result=unavailable");
    }else if(wifiScan.running||!startWiFiScan()||!wifiScan.running){
      Serial.println("[WiFi bench] result=unavailable");
    }else{
      wifiBenchRunning=true;
      wifi_country_t country{};
      if(esp_wifi_get_country(&country)==ESP_OK)
        Serial.printf("[WiFi bench] channels=%u-%u\n",country.schan,country.schan+country.nchan-1);
      const auto code=wifiBench.start();
      if(code!=ESP_OK)Serial.printf("[WiFi bench] observer=%s\n",esp_err_to_name(code));
    }
  }
  if(!wifiScan.running)return;uint32_t now=millis();WiFiScanDone completion;
  bool completed=wifiScan.radio&&xQueueReceive(wifiScanDoneQueue,&completion,0)==pdTRUE;
  // Judge completion by callback time, even when HTTP briefly delayed this loop.
  if((completed&&(uint32_t(completion.atMs-wifiScan.changed)>=WiFiScanPolicy::RADIO_MS||uint32_t(completion.atMs-wifiScan.started)>=WiFiScanPolicy::TOTAL_MS))||
     (!completed&&wifiScan.expired(now))){
    clearWiFiScanRadio();finishWiFiScan(false,"radio_timeout");return;
  }
  if(wifiScan.due(now)){
    // An HTTPS session keeps the heap to itself for a moment. New sessions
    // already wait for this scan.
    if(heap::tlsActive()&&uint32_t(now-wifiScan.started)<3000)return;
    xQueueReset(wifiScanDoneQueue);
    wifiScan.driverCode=startWiFiScanRadio();wifiScan.attempt(now,wifiScan.driverCode==ESP_OK);
    if(!wifiScan.running)finishWiFiScan(false,"radio_start");
    return;
  }
  if(!completed)return;
  if(completion.status){wifiScan.driverCode=int32_t(completion.status);clearWiFiScanRadio();wifiScan.retry(now,"radio_failed");if(!wifiScan.running)finishWiFiScan(false,"radio_failed");return;}
  WiFiEntry rows[16]{};
  uint8_t count=0;
  wifiScan.driverCode=readWiFiScanRecords([&](const wifi_ap_record_t &record){
    if(wifiBenchRunning)wifiBench.report(record);
    size_t length=strnlen(reinterpret_cast<const char*>(record.ssid),sizeof(record.ssid));
    if(!validNetworkName(reinterpret_cast<const char*>(record.ssid),length))return;
    WiFiEntry entry;memcpy(entry.ssid,record.ssid,length);entry.rssi=record.rssi;entry.auth=record.authmode;entry.channel=record.primary;
    bool duplicate=false;for(uint8_t j=0;j<count;++j)if(!strcmp(entry.ssid,rows[j].ssid)&&entry.auth==rows[j].auth){if(entry.rssi>rows[j].rssi)rows[j]=entry;duplicate=true;break;}
    if(!duplicate){if(count<16)rows[count++]=entry;
      else if(entry.rssi>rows[count-1].rssi)rows[count-1]=entry;}
    for(unsigned a=0;a<count;++a)for(unsigned b=a+1;b<count;++b)if(rows[b].rssi>rows[a].rssi){WiFiEntry swap=rows[a];rows[a]=rows[b];rows[b]=swap;}
  },[&](){
    // Copying records is fast. Do not re-enter the HTTP server from here.
    return uint32_t(millis()-now)<1000;
  });
  if(wifiScan.driverCode!=ESP_OK){finishWiFiScan(false,"radio_failed");return;}
  memcpy(wifiScan.rows,rows,sizeof(rows));wifiScan.count=count;
  finishWiFiScan(true);
}
String preferredAddress(){return stationReady()?WiFi.localIP().toString():apOK?WiFi.softAPIP().toString():String();}

struct Command { adaptive::StackSettings stack{};uint8_t adaptiveDevice[adaptive::PROFILE_SIZE]={};uint8_t adaptiveRecord[adaptive::BOUND_SIZE]={};uint32_t caToken=0,radioRevision=0;MeterLabRequest lab{};CommandType type; uint32_t epoch=0,id=0,queuedAt=0,modeRevision=0; Settings config{}; LedSettings led{}; NetworkSettings network{}; lora::Settings radio{}; DisplaySettings display{}; flow_meter::Settings source{}; uint8_t first=1,last=247; uint16_t address=meter::CURRENT_A;uint8_t words=2;bool currentOnly=false,startupSoundSupplied=false; };
constexpr uint8_t COMMAND_QUEUE_DEPTH=4; // one Command is 1.3 KB; a full queue answers queue_busy
struct CommandResult { uint32_t id=0;char error[80]={}; };
constexpr uint8_t COMMAND_RESULTS=8;
uint32_t acceptedCommand=0; // Core 0 only. Results are core 1 queue copies.
uint32_t pendingStorageFormat=0; // Core 0 only. Reserve before the owner starts formatting.
uint32_t restartRequestedAt=0;
bool restartRequested=false; // Core 0: dashboard restart, executed after the reply is sent.
std::atomic<bool> transportRestartPending{false}; // Core 1 publishes after writing the RTC handoff.
struct Snapshot {
  adaptive::AdaptiveStatus adaptive{};
  flow_meter::Settings source{};
  flow_meter::Live gas{};
  flow_meter::HourlyHistory gasHistory{};
  uint32_t gasHistoryRevision=0;
  uint8_t gasAlarms=0;
  bool gasHourPending=false; // read from the meter, not yet in flash
  bool gasArchiveOK=false,gasArchiveUsable=false; // usable: storage works, although a day may be damaged
  bool sourceReady=false,sourceDegraded=false;
  bool meterConfigured=false,meterSettingsDegraded=false,networkSettingsDegraded=false;uint32_t meterConfigGeneration=0,networkConfigGeneration=0;
  uint32_t modeRevision=0,completedCommand=0,rejectedCommand=0;
  char commandError[80]={};
  CommandResult commandResults[COMMAND_RESULTS]={};uint8_t commandResultNext=0;
  uint32_t storageRetryAttempts=0;bool storageRetrySucceeded=false,storageFormatting=false;char storageRetryResult[32]="not_requested";
  char captureRecovery[16]="none";bool captureNVSVerified=false;
  CaptureDay captures{},capturePending{};bool captureDurable=false,captureArchiveOK=false,captureBacklog=false;
  Day day{}; Settings config{}; ScanProgress scan{}; LedSettings led{}; bool diagnosticActive=false,diagnosticManual=true; uint16_t scanAddress=meter::CURRENT_A;uint8_t scanWords=2;bool scanException=false;
  bool ledStored=false,ledStorageOK=false;DisplaySettings display{};bool displayStored=false,displayStorageOK=false,displaySettingsLoaded=false;
  uint32_t acquisitionCycleMs=0,utc=0,lastGoodMs=0,lastEnergyUTC=0,crcErrors=0,timeouts=0,rejected=0,busBusy=0;
  double energy=0,power=NAN,ratio=0,meterEnergy=NAN,currentA=NAN,voltageA=NAN,frequency=NAN,powerFactor=NAN,reactiveEnergy=NAN;
  ReadingQuality readingQuality{};bool profileReady=true;
  uint32_t lastContactMs=0,lastMeterMs=0,lastCurrentMs=0,utcSampleMs=0,clockRevision=0;uint8_t modbusStatus=0xE2;
  bool rtc=false,storage=false,ratios=false,haveEnergy=false,online=false,muted=false,discoveryRunning=false;uint16_t savedMeterId=0;char meterName[32]={};
  // Physical RTC read and protected archived calendar are separate conditions.
  bool rtcReadable=false;uint32_t rtcRawUTC=0,rtcRetainedDay=0;
  ClockSource clockSource=ClockSource::NONE;
  NtpSync lastNtp{},ntpCandidate{};
  char rtcIssue[32]="not_checked";
  RtcBusPolicy rtcBus{};
  char error[64]="Waiting for a response";
  char errorCode[32]="waiting_for_meter";
};
LedSettings defaultLed() {
  LedSettings s{};s.brightness=RGB_LED_DEFAULT_BRIGHTNESS;s.periodMs=RGB_LED_DEFAULT_PERIOD_MS;return s;
}
// Core 0 owns playback and the Rev.5 passive module's PWM output.
bool buzzerReady=false;
void setBuzzerTone(uint16_t hz){
  static uint16_t playing=0;
  if(!buzzerReady||hz==playing)return;
  // With the inverted channel, duty 0 holds the active-low input HIGH (silent).
  if(hz)ledcWriteTone(PIN_BUZZER,hz);
  else ledcWrite(PIN_BUZZER,0);
  playing=hz;
}
void serviceHTTP(){esp_task_wdt_reset();vTaskDelay(1);}
constexpr size_t DIAGNOSTIC_LOG_SIZE=8192;
DiagnosticEngine normalReader(bus),diagnostic(bus);
MeterRegistryStore meterRegistry;
// One shared view. Core 1 replaces it under the lock and never waits. Core 0
// holds the lock only while it copies fields out, never while it sends.
MeterLabSnapshot meterLabView{};SemaphoreHandle_t meterLabMutex;
char meterLabError[sizeof(MeterLabSnapshot::error)]={}; // Core 1 only.
bool meterLabActive=false;uint16_t selectedMeterId=0;std::atomic<uint32_t> meterLabStopRun{0};
void publishMeterLab(){
  if(xSemaphoreTake(meterLabMutex,0)!=pdTRUE)return; // publish() runs at least every 50 ms
  meterLabView.discovery=normalReader.discovery;meterLabView.registry=meterRegistry.registry;
  meterLabView.activeId=selectedMeterId;meterLabView.storageOK=meterRegistry.healthy;meterLabView.ready=true;
  memcpy(meterLabView.error,meterLabError,sizeof(meterLabView.error));
  xSemaphoreGive(meterLabMutex);
}
const MeterLabSnapshot &lockMeterLab(){xSemaphoreTake(meterLabMutex,portMAX_DELAY);return meterLabView;}
void unlockMeterLab(){xSemaphoreGive(meterLabMutex);}

struct DiagnosticInput { uint32_t generation=0;char line[96]={}; };
struct DiagnosticStop { uint32_t generation=0;uint8_t action=0; };
uint32_t diagnosticInputGeneration=0; // Core 0 writer; copied in each message.
uint32_t diagnosticActiveGeneration=0; // Core 1 only.
struct DiagnosticView {
  uint32_t generation=0,discarded=0;bool active=false,busy=false;
  DiagnosticEngine::Evidence evidence{};
  DiagnosticEngine::Link link{};DiagnosticEngine::DebugOptions options{};uint8_t status=0xE2;
};
QueueHandle_t diagnosticInputQueue,diagnosticStopQueue,diagnosticViewQueue;
DiagnosticView diagnosticView{}; // Core 1 writer; core 0 reads queue copies only.
// One shared log copy instead of one per view, queue slot and HTTP handler.
// Core 1 writes it with the queue update under diagnosticViewMutex and never
// waits; core 0 holds the lock only while ArduinoJson copies the text.
SemaphoreHandle_t diagnosticViewMutex;
// The engine log and its copy are allocated by the first diagnostic command
// and then kept until reboot, so a station that never opens diagnostics has
// this 16 KB as heap. Either core may reserve; only core 1 attaches.
char *diagnosticLog=nullptr,*diagnosticLogView=nullptr;
bool reserveDiagnosticLog(){
  if(xSemaphoreTake(diagnosticViewMutex,pdMS_TO_TICKS(100))!=pdTRUE)return false;
  if(!diagnosticLogView){
    char *log=static_cast<char*>(calloc(DIAGNOSTIC_LOG_SIZE,1));
    char *copy=static_cast<char*>(calloc(DIAGNOSTIC_LOG_SIZE+1,1));
    if(log&&copy){
      diagnosticLog=log;diagnosticLogView=copy;
      Serial.printf("[Heap] diagnostic log allocated, %u bytes until the next restart\n",unsigned(2*DIAGNOSTIC_LOG_SIZE+1));
    }else{free(log);free(copy);}
  }
  const bool reserved=diagnosticLogView!=nullptr;
  xSemaphoreGive(diagnosticViewMutex);
  return reserved;
}
// Core 1 only.
bool attachDiagnosticLog(){
  if(diagnostic.logStorage)return true;
  if(!reserveDiagnosticLog())return false;
  diagnostic.attachLog(diagnosticLog,DIAGNOSTIC_LOG_SIZE);
  return true;
}
bool diagnosticPublishDue=false; // Core 1 only: a publish skipped while core 0 held the lock.
bool diagnosticActive=false,resumeRequested=false,entryRequested=false;
uint32_t lastDiagnosticPublish=0,lastFlowPublish=0;
void serviceDiagnostic();
void uartEvent(uint8_t,const DiagnosticEngine::Link &,uint16_t,uint8_t,const uint8_t *,const uint8_t *,size_t,bool);
Snapshot state{}; // UI reads queue copies. Only acquisition task mutates state.
// The loopTask owns this queue copy. HTTP handlers use it during synchronous
// dispatch, then loop() refreshes it before using it for the rest of the cycle.
Snapshot webRequestSnapshot{};
portMUX_TYPE uartHistoryMux=portMUX_INITIALIZER_UNLOCKED;
struct UartHistoryLock {
  UartHistoryLock(){portENTER_CRITICAL(&uartHistoryMux);}
  ~UartHistoryLock(){portEXIT_CRITICAL(&uartHistoryMux);}
};
UartHistory<UartHistoryLock> uartHistory; // written by core 1, copied entry by entry on core 0
Tracker tracker;
CaptureTracker captureLog;
CaptureDay capturePending{};
flow_meter::HourGate gasHourGate;
flow_meter::Alarms gasAlarmTracker;
flow_meter::PendingHours gasHours; // read from the meter, not yet in flash
uint32_t lastGasStorageTry=0,gasLatestCapturedHour=0;
bool legacySourceDegraded=false,gasArchiveIndexed=false;
bool captureNVSOK=false,captureFSOK=false,captureBacklog=false;
const char *captureRecoverySource="none";
uint32_t lastCaptureSave=0,lastCaptureAdvanceTry=0,blockedCaptureDay=0;
uint32_t captureUnreadDay=0; // its file exists but could not be read yet
uint32_t captureNVSDate=0,captureNVSRevision=0,captureNVSGeneration=0;
uint32_t captureFSDate=0,captureFSRevision=0,captureFSGeneration=0;
void interruptRecording(bool keepHour=false){tracker.interrupt();captureLog.interrupt();if(!keepHour)gasHourGate.interrupt();state.gas.capturedUTC=0;}
uint32_t retainedDay(){
  uint32_t day=fmax(tracker.day.number,fmax(captureLog.day.number,capturePending.number));
  if(state.sourceReady&&state.source.source==flow_meter::FLOW&&gasLatestCapturedHour){
    const uint32_t gasDay=(gasLatestCapturedHour+LOCAL_OFFSET)/86400;
    if(gasDay>day)day=gasDay;
  }
  return day;
}
ScanController scanner;
StationNvs prefs;
void EspNvs::pause(){vTaskDelay(pdMS_TO_TICKS(20));}
NetworkSettings ownerNetwork{};
lora::SettingsStore radioSettingsStore;
SettingsBank<METER_CONFIG_BYTES> meterSettingsBank;
SettingsBank<flow_meter::SETTINGS_BYTES> sourceBank;
SettingsBank<NETWORK_RECORD_SIZE> networkSettingsBank;
bool configMissing=true;
bool fsOK=false,nvsOK=false,archiveOK=true,checkpointOK=true,configOK=false;
CaptureScanState captureScan; // acquisition only, a partial scan is never complete
const char *storageBootAction="not_checked"; // core 0 at boot, immutable thereafter.
bool storageNoSuperblock=false; // core 0 at boot, immutable thereafter.
uint32_t ct=0,ptNum=0,ptDen=0,lastSave=0,lastRatio=0,lastPoll=0,lastGood=0,lastRatioTry=0,lastContactTry=0;
bool haveSample=false,muted=false;
EnergyGate energyGate;
bool clockKnown=false;
uint32_t lastClockMono=0,lastClockUTC=0;
uint64_t lastClockMs=0; // does not wrap while the station waits for a clock
NtpFilter ntpFilter; // acquisition only
std::atomic<bool> ntpAskAgain{false};

struct Checkpoint { uint32_t magic=0x46524432; Day day{}; uint16_t crc=0; };

void setError(const char *s,const char *code) { strlcpy(state.error,s,sizeof(state.error));strlcpy(state.errorCode,code,sizeof(state.errorCode)); }
PeerStorage loadPeer(const NetworkSettings &settings){
  PeerStorage peer;
  if(!settings.pinServer)return peer;
  char key[16];
  if(!nvsOK||!enterprisePeerStorageKey(settings.ssid,key)){peer.healthy=false;return peer;}
  if(!prefs.isKey(key))return peer;
  uint8_t bytes[PEER_RECORD_SIZE];
  peer.healthy=prefs.getBytesLength(key)==sizeof(bytes)&&prefs.getBytes(key,bytes,sizeof(bytes))==sizeof(bytes)&&
               decodePeer(bytes,sizeof(bytes),settings.ssid,peer.certificate);
  return peer;
}
void servicePeerSave(){
  PeerSave request;
  if(xQueueReceive(peerSaveQueue,&request,0)!=pdTRUE)return;
  PeerSaveResult result;
  result.peer=loadPeer(ownerNetwork);
  char key[16];
  if(ownerNetwork.mode!=NETWORK_AP&&ownerNetwork.auth==NETWORK_PEAP&&ownerNetwork.pinServer&&
     !strcmp(ownerNetwork.ssid,request.ssid)&&
     peerSaveAllowed(result.peer,request.previous,request.candidate)&&enterprisePeerStorageKey(request.ssid,key)){
    uint8_t bytes[PEER_RECORD_SIZE],verify[PEER_RECORD_SIZE];
    encodePeer(request.ssid,request.candidate,bytes);
    result.saved=verifiedPut(prefs,key,bytes,verify,sizeof(bytes));
    if(result.saved)result.peer.certificate=request.candidate;
    else result.peer.healthy=false;
  }
  xQueueOverwrite(peerResultQueue,&result);
}
bool readSnapshot(Snapshot &s) {if(xQueuePeek(snapshotQueue,&s,0)!=pdTRUE)return false;networkClockCopy.utc=s.utc;networkClockCopy.sampled=s.utcSampleMs;networkClockCopy.revision=s.clockRevision;networkClockCopy.valid=s.rtc;return true;}
void syncNetworkCommandResult(){
  if(!networkAwaitingSave||!networkCommand)return;
  // loop() refreshes this copy directly before tickNetwork(), the only caller.
  const Snapshot &snapshot=webRequestSnapshot;if(int32_t(snapshot.completedCommand-networkCommand)<0)return;
  for(const auto &result:snapshot.commandResults)if(result.id==networkCommand&&result.error[0]){networkAwaitingSave=false;networkNotice("Wi-Fi save failed");}
}

DiagnosticEngine::Link diagnosticLink(const Settings &settings){DiagnosticEngine::Link link;link.id=settings.slave;link.baud=settings.baud;link.parity=settings.parity;return link;}
void startBusFor(const Settings &config){normalReader.options.rx=PIN_RX;normalReader.options.tx=PIN_TX;normalReader.options.dir=PIN_RS485_DE;normalReader.options.manualDirection=config.direction==DIRECTION_MANUAL;normalReader.openLink(diagnosticLink(config));}
bool powerReader(const Snapshot &status){
  return status.sourceReady&&status.source.source==flow_meter::POWER;
}
bool flowReader(const Snapshot &status){
  return status.sourceReady&&status.source.source==flow_meter::FLOW;
}
bool storageMaintenanceWindow(const Snapshot &status){
  if(!status.rtc)return false;
  return flowReader(status)?flow_meter::hourWindowProtected(status.utc):iot::checkpointWindowProtected(status.utc);
}
const esp_partition_t *storagePartition(){
  // Match LittleFS.begin(false)'s label lookup, then require the station subtype.
  const auto *partition=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_ANY,storage::PARTITION_LABEL);
  return partition&&partition->subtype==ESP_PARTITION_SUBTYPE_DATA_SPIFFS?partition:nullptr;
}
struct StorageFormatWatchdog {
  const bool suspended=esp_task_wdt_delete(nullptr)==ESP_OK;
  ~StorageFormatWatchdog(){
    if(suspended&&esp_task_wdt_add(nullptr)!=ESP_OK)
      Serial.println("[Storage] Could not restore the acquisition watchdog");
  }
};
bool formatStoragePartition(const esp_partition_t *partition){
  // Retain the Arduino format wrapper's idle watchdog handling.
  const bool restoreIdleWatchdog=disableCore0WDT();
  const bool formatted=esp_littlefs_format_partition(partition)==ESP_OK;
  if(restoreIdleWatchdog)enableCore0WDT();
  return formatted;
}
Settings flowSerial(const flow_meter::Settings &flow){
  Settings settings{};
  settings.slave=flow.slave;settings.baud=flow.baud;
  settings.parity='N';settings.direction=DIRECTION_MANUAL;
  return settings;
}
void startBus(){
  if(!state.sourceReady)return;
  const bool flow=flowReader(state);
  const Settings settings=flow?flowSerial(state.source):state.config;
  normalReader.selectProfile(settings.profile);
  normalReader.options.responseMs=flow?flow_meter::RESPONSE_MS:DiagnosticEngine::DebugOptions{}.responseMs;
  startBusFor(settings);
}
uint8_t currentAttempt=1;bool readingNormally=true;
const char *observedProfileKey(uint8_t profile){
  if(profile==flow_meter::TRACE_PROFILE)return flow_meter::PROFILE_KEY;
  return profiles::valid(profile)?profiles::get(profile).key:"unknown";
}
void uartEvent(uint8_t kind,const DiagnosticEngine::Link &link,uint16_t address,uint8_t words,const uint8_t *tx,const uint8_t *rx,size_t size,bool overflow){
  uint8_t observedProfile=flowReader(state)?flow_meter::TRACE_PROFILE:(meterLabActive||(diagnosticActive&&(diagnostic.discovery.running()||diagnostic.discovery.inFlight)))?UNKNOWN_PROFILE:diagnosticActive?diagnostic.options.profile:state.config.profile;
  TraceResult result=kind==6?TRACE_TIMEOUT:TRACE_INVALID;
  if(kind==4&&tx)result=inspectTrace(tx,rx,size,overflow,link.id,words);
  if(kind==4||kind==5||kind==6){
    if(tx&&uartHistory.tracing())uartHistory.add(TraceFrame::make(tx,rx,size,overflow,millis(),link.baud,link.parity,link.id,address,words,currentAttempt,scanner.running(),diagnosticActive,kind==5,link.stops,meterLabActive,observedProfile));
  }
  uartHistory.add(FlowEvent::make(kind,micros(),link.baud,link.parity,link.id,address,words,kind==1?tx:rx,kind==1?8:size,overflow,diagnosticActive,result,diagnosticActive?diagnostic.options.rx:normalReader.options.rx,diagnosticActive?diagnostic.options.tx:normalReader.options.tx,diagnosticActive?(diagnostic.options.manualDirection?diagnostic.options.dir:-1):(normalReader.options.manualDirection?normalReader.options.dir:-1),observedProfile,link.stops));
}
// Production polling and diagnostics use the identical strict FC03 transport.
// Echoes and extra bytes remain visible and are rejected within a transaction.
bool readWordsFor(const Settings &config,uint16_t address,uint8_t count,uint8_t *out,uint8_t attempts=1,bool normal=true,size_t capacity=6){
  if(count<1||count>MAX_FC03_WORDS||size_t(count)*2>capacity||uint32_t(address)+count>65536UL)return false;
  readingNormally=normal;
  for(uint8_t attempt=0;attempt<attempts;++attempt){
    currentAttempt=attempt+1;normalReader.abortRequested=false;
    const auto before=normalReader.evidence;
    normalReader.options.manualDirection=config.direction==DIRECTION_MANUAL;
    bool ok=normalReader.readRegisters(diagnosticLink(config),address,count,out,capacity);state.modbusStatus=normalReader.lastStatus;
    uint32_t badCRC=normalReader.evidence.crcBad-before.crcBad;
    uint32_t busy=normalReader.evidence.busBusy-before.busBusy;
    uint32_t rejected=(normalReader.evidence.echoes-before.echoes)+(normalReader.evidence.wrongFrames-before.wrongFrames)+(normalReader.evidence.overflows-before.overflows)+busy;
    uint32_t timeouts=normalReader.evidence.timeouts-before.timeouts;
    if(normal){state.crcErrors+=badCRC;state.rejected+=rejected;state.timeouts+=timeouts;state.busBusy+=busy;}
    else{scanner.progress.crcErrors+=badCRC;scanner.progress.rejected+=rejected;scanner.progress.timeouts+=timeouts;scanner.progress.busBusy+=busy;}
    if(ok){if(normal)state.lastContactMs=millis();return true;}
    if(normalReader.lastReply==DiagnosticEngine::REPLY_EXCEPTION){
      if(normal)state.lastContactMs=millis();
      if(normal)setError("Modbus exception. Register not read","modbus_exception");else ++scanner.progress.exceptions;
      return false;
    }
    if(busy){if(normal)setError("RX did not become quiet. Request not transmitted","bus_not_quiet");}
    else if(normalReader.evidence.txErrors!=before.txErrors){if(normal)setError("Local UART initialization or write failed","local_uart_error");else ++scanner.progress.rejected;}
    else if(normalReader.evidence.timeouts!=before.timeouts){if(normal)setError("Modbus response timeout","modbus_timeout");}
    else if(normalReader.evidence.crcBad!=before.crcBad){if(normal)setError("Response CRC mismatch","crc_mismatch");}
    else if(normalReader.evidence.shortFrames!=before.shortFrames){if(normal)setError("Incomplete Modbus response","invalid_frame");}
    else{if(!rejected){if(normal)++state.rejected;else ++scanner.progress.rejected;}if(normal)setError("RX did not contain an accepted response","invalid_frame");}
    if(attempt+1<attempts)vTaskDelay(pdMS_TO_TICKS(30*(attempt+1)));
  }
  return false;
}
bool readWords(uint16_t address,uint8_t count,uint8_t *out){return readWordsFor(state.config,address,count,out);}
bool rtcRead(uint32_t &utc,const char **issue=nullptr,bool *present=nullptr);
bool readActiveClock(uint32_t &utc);

void publishGasAlarms(){
  const uint8_t before=state.gasAlarms;
  state.gasAlarms=gasAlarmTracker.active;
  for(unsigned i=0;i<flow_meter::ALARM_COUNT;++i){
    const uint8_t mask=1u<<i;
    if((before^state.gasAlarms)&mask)
      Serial.printf("[Gas alarm] %s %s\n",flow_meter::ALARM_NAMES[i],state.gasAlarms&mask?"active":"cleared");
  }
}

void updateGasAlarms(const flow_meter::Sample *sample,bool failed){
  gasAlarmTracker.update(millis(),state.source.alarms,sample,failed);
  publishGasAlarms();
}

uint32_t gasHourFailedAtMs=0;
bool gasHourRetryWait=false;
void pollFlowMeter(uint32_t utc){
  if(gasHourRetryWait&&uint32_t(millis()-gasHourFailedAtMs)>=flow_meter::HOUR_RETRY_GAP_MS)
    gasHourRetryWait=false;
  const bool hourDue=gasHourGate.due(utc)&&!gasHourRetryWait;
  if(!hourDue&&!state.gas.due(millis(),state.source.pollMs)){
    updateGasAlarms(nullptr,false);
    return;
  }
  uint32_t started=0;
  uint32_t hour=0;
  const auto waitForRetry=[](){gasHourFailedAtMs=millis();gasHourRetryWait=true;};
  if(hourDue){
    if(readActiveClock(started))hour=gasHourGate.begin(started);
    else waitForRetry(); // the main loop decides whether the clock is lost
  }
  const uint32_t startedMs=millis();
  uint8_t bytes[flow_meter::WORD_COUNT*2];
  const auto retryHour=[&](){
    if(!hour)return;
    gasHourGate.retry(hour);
    waitForRetry();
  };
  if(!readWordsFor(flowSerial(state.source),flow_meter::ADDRESS,flow_meter::WORD_COUNT,bytes,1,true,sizeof(bytes))){
    retryHour();
    state.gas.reject(startedMs);updateGasAlarms(nullptr,true);return;
  }
  flow_meter::Sample sample;
  if(!flow_meter::decodeSample(bytes,sample)){
    retryHour();
    state.gas.reject(startedMs);updateGasAlarms(nullptr,true);++state.rejected;
    setError("Flow register block failed value validation","invalid_flow_sample");
    return;
  }
  const uint32_t received=millis();
  uint32_t captured=0;
  if(utc&&!readActiveClock(captured))captured=0;
  state.gas.accept(sample,received,startedMs,captured);
  updateGasAlarms(&sample,false);
  setError("Reading valid","acquisition_ok");
  const bool hourRead=gasHourGate.finish(hour,started,captured);
  if(hour&&!captured)waitForRetry();
  if(hour>gasLatestCapturedHour&&hourRead&&
      uint32_t(received-startedMs)<=flow_meter::REQUEST_WINDOW_SECONDS*1000){
    flow_meter::HourlyRecord record;
    record.started=started;record.captured=captured;record.sample=sample;
    const uint32_t lost=gasHours.lost();
    if(gasHours.push(hour,record))lastGasStorageTry=0;
    if(gasHours.lost()!=lost)Serial.printf("[Gas history] flash still fails; the oldest unsaved hour is lost, total=%lu\n",(unsigned long)gasHours.lost());
  }
}

// Its own frame: the status copy must not add to the stack of the flash write.
// The website offset counts only for the clock setting it was measured with.
__attribute__((noinline)) bool gasHourAhead(uint32_t hour,uint32_t utc){
  uint32_t networkUTC=0;
  // A single answer that is the active clock itself is no second source.
  if((state.clockSource==ClockSource::NTP&&!ntpFilter.confirmed())||!state.lastNtp.read(esp_timer_get_time()/1000,LOCAL_OFFSET,0,networkUTC))networkUTC=0;
  const auto cloud=iot::readStatus();
  return flow_meter::hourAhead(hour,utc,networkUTC,
    cloud.rawClockSkewKnown&&cloud.clockSkewRevision==state.clockRevision,cloud.rawClockSkewSeconds);
}
void serviceGasArchive(uint32_t utc){
  if(!fsOK)return;
  const uint32_t end=flow_meter::wholeHour(utc);
  if(gasHours.empty()&&state.gasArchiveOK&&(!utc||state.gasHistory.end==end))return;
  constexpr uint32_t retryMs=2000;
  const uint32_t now=millis();
  if(lastGasStorageTry&&uint32_t(now-lastGasStorageTry)<retryMs)return;
  lastGasStorageTry=now;
  if(!gasArchiveIndexed){
    gasArchiveIndexed=flow_meter::recoverHourlyArchive(fsMutex,&gasLatestCapturedHour);
    if(!gasArchiveIndexed)return;
  }
  static bool newestChecked=false;
  if(utc&&!newestChecked){
    newestChecked=true;
    if(gasLatestCapturedHour>utc+flow_meter::CAPTURE_WINDOW_SECONDS)
      Serial.printf("[Gas history] newest stored hour %lu is ahead of the clock %lu; no hour is captured until then\n",
                    (unsigned long)gasLatestCapturedHour,(unsigned long)utc);
  }
  gasHours.skipArchived(gasLatestCapturedHour);
  bool durable;
  if(gasHours.empty())durable=flow_meter::recoverHourlyArchive(fsMutex);
  else{
    const uint32_t hour=gasHours.hour();
    const auto saved=gasHourAhead(hour,utc)?flow_meter::HourlySave::Refused:
      flow_meter::saveHourlyRecord(fsMutex,hour,gasHours.record());
    durable=saved==flow_meter::HourlySave::Saved;
    if(!gasHours.result(saved))
      Serial.printf("[Gas history] UTC hour %lu cannot be stored (%s), lost=%lu\n",(unsigned long)hour,
        saved==flow_meter::HourlySave::Unreadable?"day file unreadable":"clock or archive conflict",(unsigned long)gasHours.lost());
    if(durable){
      Serial.printf("[Gas history] saved UTC hour %lu\n",(unsigned long)hour);
      gasLatestCapturedHour=hour;
      ++state.gasHistoryRevision;
    }
  }
  // One damaged day makes the history incomplete. It must not stop uploads.
  state.gasArchiveUsable=durable;
  state.gasArchiveOK=durable&&(!utc||flow_meter::loadHourlyHistory(fsMutex,end,state.source.rollover,state.gasHistory));
}
void restoreAfterScan() {
  ++state.modeRevision;startBus();state.ratios=false;haveSample=false;energyGate.reset();state.power=NAN;
  lastRatio=0;lastPoll=millis();
  setError(scanner.progress.phase==SCAN_FOUND?"Scan finished. Result not applied":scanner.progress.phase==SCAN_CANCELLED?"Scan cancelled. Previous settings restored":"Scan finished without a match",
    scanner.progress.phase==SCAN_FOUND?"scan_result_pending":scanner.progress.phase==SCAN_CANCELLED?"scan_was_cancelled":"scan_no_meter");
}
void scanStep() {
  const Settings candidate=scanner.progress.candidate;
  startBusFor(candidate);uint8_t data[6];
  bool dataRead=readWordsFor(candidate,state.scanAddress,state.scanWords,data,1,false);
  bool found=dataRead||normalReader.lastReply==DiagnosticEngine::REPLY_EXCEPTION;
  if(found){bool exception=!dataRead;bool confirmed=readWordsFor(candidate,state.scanAddress,state.scanWords,data,1,false);found=confirmed||normalReader.lastReply==DiagnosticEngine::REPLY_EXCEPTION;state.scanException=exception||!confirmed;}
  scanner.completeProbe(found,millis());
  if(!scanner.running())restoreAfterScan();
}

// Only the acquisition task owns Wire and the RTC bus policy.
bool wireReady=false;
constexpr uint8_t RTC_ADDRESS=0x68;
constexpr uint16_t RTC_I2C_TIMEOUT_MS=40;

const char *rtcBusIssue(RtcBusOutcome outcome) {
  switch(outcome) {
    case RtcBusOutcome::Nack: return "rtc_not_responding";
    case RtcBusOutcome::ReadFailed: return "i2c_read_failed";
    case RtcBusOutcome::BusUnavailable: return "i2c_bus_unavailable";
    case RtcBusOutcome::Ok: return "ok";
  }
  return "not_checked";
}

void recordRtcBusOutcome(RtcBusOutcome outcome) {
  const uint32_t now=millis();
  if(!state.rtcBus.record(now,outcome))return;
  if(outcome==RtcBusOutcome::Ok) {
    Serial.println("[RTC] DS3231 register reads restored at 0x68.");
  }else{
    Serial.printf("[RTC] %s at 0x68. Next probe in %lu s. Check 3.3 V VCC, GND, SDA=GPIO%d, SCL=GPIO%d and pull-ups.\n",
        rtcBusIssue(outcome),(unsigned long)(state.rtcBus.nextProbeInMs(now)/1000),PIN_SDA,PIN_SCL);
  }
}

void startRtcBus() {
  wireReady=Wire.begin(PIN_SDA,PIN_SCL,100000);
  if(wireReady)Wire.setTimeOut(RTC_I2C_TIMEOUT_MS);
  else recordRtcBusOutcome(RtcBusOutcome::BusUnavailable);
}

// Arduino-ESP32 maps a zero-byte write to i2c_master_probe with verbose-only logging.
bool rtcAcknowledges() {
  if(!wireReady)return false;
  Wire.beginTransmission(RTC_ADDRESS);
  return Wire.endTransmission(true)==0;
}

// Check every I2C transaction, OSF, BCD range and calendar round trip.
bool rtcRead(uint32_t &utc,const char **issue,bool *present) {
  if(present)*present=false;
  if(issue)*issue="not_checked";
  if(!state.rtcBus.probeDue(millis())){
    if(issue)*issue=rtcBusIssue(state.rtcBus.lastOutcome);
    return false;
  }
  if(xSemaphoreTake(i2cMutex,pdMS_TO_TICKS(80))!=pdTRUE){
    if(issue)*issue="i2c_mutex_busy";return false;
  }
  if(!wireReady)startRtcBus();
  if(!wireReady){
    xSemaphoreGive(i2cMutex);
    if(issue)*issue=rtcBusIssue(RtcBusOutcome::BusUnavailable);
    return false;
  }
  if(!rtcAcknowledges()) {
    xSemaphoreGive(i2cMutex);
    recordRtcBusOutcome(RtcBusOutcome::Nack);
    if(issue)*issue=rtcBusIssue(RtcBusOutcome::Nack);
    return false;
  }
  uint8_t b[7]={},status=0;bool ok=false;
  Wire.beginTransmission(RTC_ADDRESS);Wire.write(0x0f);
  if(Wire.endTransmission(false)==0&&Wire.requestFrom(RTC_ADDRESS,uint8_t(1))==1) {
    status=Wire.read();Wire.beginTransmission(RTC_ADDRESS);Wire.write(0);
    if(Wire.endTransmission(false)==0&&Wire.requestFrom(RTC_ADDRESS,uint8_t(7))==7) {
      for(auto &v:b)v=Wire.read();ok=true;
    }
  }
  xSemaphoreGive(i2cMutex);
  const RtcBusOutcome outcome=ok?RtcBusOutcome::Ok:RtcBusOutcome::ReadFailed;
  recordRtcBusOutcome(outcome);
  if(!ok){if(issue)*issue=rtcBusIssue(outcome);return false;}
  if(present)*present=true;
  if(status&0x80){if(issue)*issue="oscillator_stop_flag";return false;}
  if(b[2]&0x40){if(issue)*issue="rtc_12h_mode";return false;}
  if(b[5]&0x80){if(issue)*issue="rtc_century_flag";return false;}
  auto dec=[](uint8_t v)->int{return (v>>4)*10+(v&15);};
  for(int i: {0,1,2,4,5,6}) if((b[i]&15)>9||(b[i]>>4)>9){if(issue)*issue="rtc_invalid_bcd";return false;}
  int sec=dec(b[0]),min=dec(b[1]),hour=dec(b[2]),d=dec(b[4]),m=dec(b[5]),y=2000+dec(b[6]);
  if(sec>59||min>59||hour>23||d<1||d>31||m<1||m>12||y<2024||y>2099){if(issue)*issue="rtc_invalid_range";return false;}
  DateTime dt(y,m,d,hour,min,sec);if(!dt.isValid()){if(issue)*issue="rtc_invalid_date";return false;}
  utc=dt.unixtime();if(issue)*issue="ok";return true;
}
bool readActiveClock(uint32_t &utc){
  const uint32_t day=retainedDay();
  if(state.clockSource==ClockSource::RTC)
    return rtcRead(utc)&&protectsRecordedDay(utc,LOCAL_OFFSET,day);
  if(state.clockSource==ClockSource::NTP)
    return state.lastNtp.read(esp_timer_get_time()/1000,LOCAL_OFFSET,day,utc);
  return false;
}
bool rtcWrite(uint32_t utc) {
  if(!wireReady||!state.rtcBus.probeDue(millis()))return false;
  if(utc<1704067200UL||utc>4102444799UL)return false;
  DateTime d(utc); auto bcd=[](uint8_t v){return uint8_t((v/10)*16+v%10);};
  if(xSemaphoreTake(i2cMutex,pdMS_TO_TICKS(100))!=pdTRUE)return false;
  if(!rtcAcknowledges()) {
    xSemaphoreGive(i2cMutex);
    recordRtcBusOutcome(RtcBusOutcome::Nack);
    return false;
  }
  Wire.beginTransmission(RTC_ADDRESS);Wire.write(0);
  uint8_t data[]={bcd(d.second()),bcd(d.minute()),bcd(d.hour()),bcd(d.dayOfTheWeek()+1),bcd(d.day()),bcd(d.month()),bcd(d.year()-2000)};
  Wire.write(data,sizeof(data));bool ok=Wire.endTransmission()==0;
  Wire.beginTransmission(RTC_ADDRESS);Wire.write(0x0f);
  if(Wire.endTransmission(false)!=0||Wire.requestFrom(RTC_ADDRESS,uint8_t(1))!=1)ok=false;
  else { uint8_t v=Wire.read()&~0x80;Wire.beginTransmission(RTC_ADDRESS);Wire.write(0x0f);Wire.write(v);ok=Wire.endTransmission()==0&&ok; }
  xSemaphoreGive(i2cMutex);uint32_t check=0;
  return ok&&rtcRead(check)&&check>=utc&&check-utc<=2;
}

String dateForDay(uint32_t n) { DateTime d(n*86400);char s[16];snprintf(s,sizeof(s),"%04u-%02u-%02u",d.year(),d.month(),d.day());return String(s); }
String dayPath(uint32_t n) {return "/d"+String(n)+".csv";}
String csvDay(const Day &d) {
  String s="date,shift,start_wib,end_wib,start_kwh,end_kwh,consumption_kwh,quality\r\n";
  for(int i=0;i<SLOT_COUNT;++i) {
    const Slot &x=d.slots[i];int a=START_MIN[i],b=a+30;char t[40];
    snprintf(t,sizeof(t),",%s,%02d:%02d,%02d:%02d,",i<6?"morning":"evening",a/60,a%60,b/60,b%60);
    s+=dateForDay(d.number)+t;
    if(x.hasStart)s+=String(x.start,6);s+=',';
    if(x.hasEnd)s+=String(x.end,6);s+=',';
    if(x.quality==COMPLETE&&x.end>=x.start)s+=String(x.end-x.start,6);
    s+=',';s+=qualityCode(x.quality);s+="\r\n";
  }return s;
}
void saveArchive() {
  // The same boot-recovery fail-closed rule applies to legacy CSV exports:
  // an incomplete binary archive index must not permit unrelated filesystem
  // writes or legacy retention cleanup while operator recovery is pending.
  if(!captureScan.complete()||!fsOK||!tracker.day.number){archiveOK=false;return;}
  if(xSemaphoreTake(fsMutex,pdMS_TO_TICKS(200))!=pdTRUE){archiveOK=false;return;}
  String path=dayPath(tracker.day.number),temp="/pending.csv",backup=path+".bak",csv=csvDay(tracker.day);
  // Verify the canonical bytes before performing another five-minute write.
  // A damaged/missing or truncated file always goes through the established
  // staging+backup promotion path. This avoids needless identical flash writes
  // while retaining periodic detection and repair of on-disk corruption.
  File current=LittleFS.open(path,"r");
  bool ok=current&&verifiedFileMatches(current,csv.c_str(),csv.length());
  if(current)current.close();
  // A leftover staging file still needs reconciliation; never skip it merely
  // because the canonical record happens to match the current RAM view.
  StationFiles files; // a failed look must not make a file look absent
  if(files.exists(temp))ok=false;
  if(!ok){
    File f=LittleFS.open(temp,"w");ok=bool(f);
    if(ok){ok=f.print(csv)==csv.length();f.flush();f.close();}
    if(ok){
      // Do not promote an unverified short/corrupt temporary CSV. If readback
      // fails, leave the previous canonical+backup untouched for recovery.
      File staged=LittleFS.open(temp,"r");
      ok=staged&&verifiedFileMatches(staged,csv.c_str(),csv.length());
      if(staged)staged.close();
    }
    // Keep old copy if power is lost before the replacement is installed.
    if(ok)ok=installArchive(files,temp,path,backup);
  }
  // Retire just two known paths on the exact expired day, with no directory scan.
  // A multi-year RTC jump must not sweep historical or quarantined records.
  if(ok){
    const uint32_t expired=expiredProductionDay(tracker.day.number);
    if(expired)retireProductionCopies(LittleFS,dayPath(expired));
  }
  xSemaphoreGive(fsMutex);archiveOK=ok;
}

String capturePath(uint32_t day){return "/c"+String(day)+".bin";}
// Acquisition-only archive scratch. HTTP uses readCaptureFile() with its own buffers.
static uint8_t captureArchiveReadBytes[CAPTURE_RECORD_SIZE];
static uint8_t captureArchiveWriteBytes[CAPTURE_RECORD_SIZE];
static CaptureDay captureArchiveStaged;

// Caller owns fsMutex. Callers validate the decoded day against their expected day.
StationFiles stationFiles;
FileRead readCapturePathLocked(const String &path,CaptureDay &day){
  return readArchiveFile(stationFiles,path,captureArchiveReadBytes,[](size_t size){return captureRecordSize(size);},
    [&](const uint8_t *bytes,size_t size){return decodeCaptureDay(bytes,size,day);});
}
// For displays, from both cores. False also when the day cannot be read now.
bool readCaptureFile(uint32_t day,CaptureDay &out){
  if(!fsOK||!day||xSemaphoreTake(fsMutex,pdMS_TO_TICKS(100))!=pdTRUE)return false;
  uint8_t bytes[CAPTURE_RECORD_SIZE];
  const FileRead result=readCaptureArchive(stationFiles,day,bytes,out);
  xSemaphoreGive(fsMutex);return result==FileRead::Valid;
}
// Acquisition only. Unreadable, also while the lock is busy: ask again.
FileRead readCaptureDay(uint32_t day,CaptureDay &out){
  if(!fsOK)return FileRead::Absent; // the day is then kept in NVS
  if(xSemaphoreTake(fsMutex,pdMS_TO_TICKS(250))!=pdTRUE)return FileRead::Unreadable;
  const FileRead result=readCaptureCopies(stationFiles,day,captureArchiveReadBytes,captureArchiveStaged,out);
  xSemaphoreGive(fsMutex);return result;
}
void noteUnreadCapture(uint32_t day){
  if(captureUnreadDay!=day)Serial.printf("[Capture] file of day %lu cannot be read now, trying again\n",(unsigned long)day);
  captureUnreadDay=day;
}
// `day` gets the points that only the flash holds.
bool writeCaptureFile(CaptureDay &day){
  // An incomplete directory recovery is not permission to create or retire
  // files: the NVS owner can retain verified captures for supervised recovery.
  if(!captureScan.complete()||!fsOK||!day.number||
     xSemaphoreTake(fsMutex,pdMS_TO_TICKS(200))!=pdTRUE)return false;
  const bool ok=storeCapture(stationFiles,day,captureArchiveStaged,captureArchiveWriteBytes,captureArchiveReadBytes);
  if(ok){
    const uint32_t expired=expiredProductionDay(day.number);
    if(expired)retireProductionCopies(LittleFS,capturePath(expired));
  }
  xSemaphoreGive(fsMutex);return ok;
}
bool writeCaptureNVS(const char *key,const CaptureDay &day){
  if(!nvsOK||!day.number)return false;
  uint8_t bytes[CAPTURE_RECORD_SIZE],verify[CAPTURE_RECORD_SIZE];encodeCaptureDay(day,bytes);
  return verifiedPut(prefs,key,bytes,verify,sizeof(bytes));
}
bool readCaptureNVS(const char *key,CaptureDay &day){
  if(!nvsOK||!prefs.isKey(key))return false;size_t size=prefs.getBytesLength(key);if(!captureRecordSize(size))return false;
  uint8_t bytes[CAPTURE_RECORD_SIZE];return prefs.getBytes(key,bytes,size)==size&&decodeCaptureDay(bytes,size,day);
}
void retryCaptureBacklog(){
  if(capturePending.number&&writeCaptureFile(capturePending)){
    if(!nvsOK||prefs.remove("capture_prev")){capturePending=CaptureDay{};capturePending.number=0;}
  }
  captureBacklog=capturePending.number!=0;
}
void saveCaptures(){
  if(!captureLog.day.number)return;
  bool alreadySaved=captureNVSDate==captureLog.day.number&&captureNVSRevision==captureLog.day.revision&&captureNVSGeneration==captureLog.day.generation;
  captureNVSOK=nvsOK&&(alreadySaved||writeCaptureNVS("captures",captureLog.day));
  if(captureNVSOK){captureNVSDate=captureLog.day.number;captureNVSRevision=captureLog.day.revision;captureNVSGeneration=captureLog.day.generation;}
  bool alreadyArchived=captureFSDate==captureLog.day.number&&captureFSRevision==captureLog.day.revision&&captureFSGeneration==captureLog.day.generation;
  captureFSOK=fsOK&&(alreadyArchived||writeCaptureFile(captureLog.day));
  if(captureFSOK){captureFSDate=captureLog.day.number;captureFSRevision=captureLog.day.revision;captureFSGeneration=captureLog.day.generation;}
  lastCaptureSave=millis();
}
void captureScanError(){
  if(captureScan.result==CaptureScan::Limit)
    setError("Too many files in flash. Checkpoints stopped, inspect storage","capture_recovery_scan_limit");
  else
    setError("Archive folder not read yet. Checkpoints wait, trying again","capture_recovery_scan_busy");
}
// The newest archived day, for the acquisition task only. Its own frame: the
// index must not add to the stack of the main loop.
__attribute__((noinline)) FileRead findLatestCapture(uint32_t waitMs,CaptureDay &archived,uint32_t &archivedDay){
  CaptureRecoveryIndex index;
  CaptureScan result=CaptureScan::Failed;
  esp_task_wdt_reset();
  if(xSemaphoreTake(fsMutex,pdMS_TO_TICKS(waitMs))==pdTRUE){
    // Bounded cooperative scan on the acquisition core.
    result=scanCaptureDays(stationFiles,index,[]{esp_task_wdt_reset();vTaskDelay(1);});
    xSemaphoreGive(fsMutex);
  }
  esp_task_wdt_reset();
  captureScan.finish(result,millis());
  if(!captureScan.complete())captureScanError();
  if(result==CaptureScan::Failed){archivedDay=0;return FileRead::Absent;}
  return latestCaptureDay(index.days,index.count,readCaptureDay,archived,archivedDay);
}
// Once for each recorded day and after a start. Also when writing fails, because
// a full flash needs it. Its own frame, as above.
__attribute__((noinline)) void cleanLeftoverDays(){
  static uint32_t cleanedDay=0,lastTry=0;
  const uint32_t today=captureLog.day.number;
  if(!fsOK||!today||today==cleanedDay||!captureScan.complete()||storageMaintenanceWindow(state)||
     (lastTry&&uint32_t(millis()-lastTry)<5000))return;
  lastTry=millis();if(!lastTry)lastTry=1;
  if(xSemaphoreTake(fsMutex,pdMS_TO_TICKS(100))!=pdTRUE)return;
  esp_task_wdt_reset();
  if(retireLeftoverDays(stationFiles,today,capturePath,dayPath))cleanedDay=today;
  xSemaphoreGive(fsMutex);
}
// Save the current day before another one takes its place.
bool keepCaptureDay(){
  saveCaptures();
  if(captureFSOK)return true;
  // One previous day can remain in NVS during a filesystem failure. Never overwrite it.
  if(!canRetainCaptureBeforeRollover(captureLog.day.number,capturePending.number,false,nvsOK))return false;
  if(!writeCaptureNVS("capture_prev",captureLog.day))return false;
  capturePending=captureLog.day;captureBacklog=true;return true;
}
// Repeat a failed scan of the start until it is complete. Its own frame, as above.
__attribute__((noinline)) void retryCaptureScan(){
  if(!fsOK||!captureScan.due(millis(),storageMaintenanceWindow(state)))return;
  CaptureDay archived;uint32_t archivedDay=0;
  const FileRead latest=findLatestCapture(250,archived,archivedDay);
  if(!captureScan.complete())return;
  retryCaptureBacklog();
  if(!adoptLatestCapture(captureLog,latest,archived,keepCaptureDay)){
    captureScan.finish(CaptureScan::Failed,millis());captureScanError();return;
  }
  if(latest==FileRead::Unreadable&&!captureUnreadDay)noteUnreadCapture(archivedDay);
  if(!strncmp(state.errorCode,"capture_recovery_scan_",22))setError("Waiting for a response","waiting_for_meter");
  Serial.println("[Capture] archive folder read, checkpoints continue");
}
void loadCaptures(){
  CaptureDay saved;bool found=readCaptureNVS("captures",saved);captureNVSOK=found;captureRecoverySource=found?"nvs":"none";
  // Also recover the latest complete on-flash record if NVS lagged or was damaged.
  if(fsOK){
   // Startup cursor reads and an active archive recovery can briefly own
   // fsMutex. Allow a bounded boot handoff. retryCaptureScan() repeats a failed scan.
   CaptureDay archived;uint32_t archivedDay=0;
   const FileRead latest=findLatestCapture(1000,archived,archivedDay);
   if(latest==FileRead::Valid&&(!found||newerCaptureDay(archived,saved))){
     saved=archived;found=true;captureRecoverySource="filesystem";
   }
   if(latest==FileRead::Unreadable)noteUnreadCapture(archivedDay);
  }
  // A flushed temporary record can survive power loss before its final rename.
  if(fsOK&&xSemaphoreTake(fsMutex,pdMS_TO_TICKS(100))==pdTRUE){
    auto &pendingFile=captureArchiveStaged;
    const FileRead staging=readCapturePathLocked("/capture.pending",pendingFile);
    xSemaphoreGive(fsMutex);
    if(staging==FileRead::Unreadable&&found&&!captureUnreadDay)noteUnreadCapture(saved.number); // it may hold more of this day
    if(staging==FileRead::Valid&&(!found||newerCaptureDay(pendingFile,saved))){saved=pendingFile;found=true;captureRecoverySource="staging";}
  }
  bool hasPending=readCaptureNVS("capture_prev",capturePending);
  if(hasPending&&(!found||newerCaptureDay(capturePending,saved))){saved=capturePending;found=true;captureRecoverySource="previous-day";}
  if(found){
    // Until the scan is complete, a fuller copy of this day may exist.
    if(captureScan.result==CaptureScan::Failed)noteUnreadCapture(saved.number);
    captureLog.restore(saved);
  }
  if(hasPending)retryCaptureBacklog();
}
// Recover only empty, future-dated records, keeping original archives under
// /q*. An archive with actual meter captures or damaged CRC blocks recovery.
// Filesystem changes occur ONLY after an explicit browser clock-sync command.
struct ClockQuarantinePath {char from[36]={},to[36]={};};
const char *quarantineEmptyFutureCaptures(uint32_t wantedDay){
  if(!fsOK)return "rtc_recovery_fs_unavailable";
  // 5 KB, needed only by this rare browser clock-recovery command: borrow it
  // from the heap instead of holding it in static RAM for the whole run.
  std::unique_ptr<ClockQuarantinePath[]> candidateStore(new (std::nothrow) ClockQuarantinePath[72]);
  if(!candidateStore)return "rtc_recovery_low_memory";
  ClockQuarantinePath *candidates=candidateStore.get();
  size_t count=0,inspected=0;
  if(xSemaphoreTake(fsMutex,pdMS_TO_TICKS(250))!=pdTRUE)return "rtc_recovery_fs_busy";
  const char *issue=nullptr;
  File root=LittleFS.open("/");
  if(!root){xSemaphoreGive(fsMutex);return "rtc_recovery_fs_root_failed";}
  File item=root.openNextFile();
  while(item){
    if(++inspected>256){issue="rtc_recovery_scan_limit";item.close();break;}
    String name=item.name();item.close();
    if(!name.startsWith("/"))name="/"+name;
    uint32_t day=0;
    bool candidate=clockRecoveryCaptureFilename(name.c_str(),day)&&day>wantedDay;
    if(name=="/capture.pending"){
      CaptureDay staged{};
      if(!fileValid(readCapturePathLocked(name,staged))){issue="rtc_recovery_pending_corrupt";break;}
      if(staged.number>wantedDay){
        if(!clockRecoveryEmptyCapture(staged,wantedDay)){issue="rtc_recovery_pending_has_reading";break;}
        candidate=true;day=staged.number;
      }
    }
    if(candidate){
      if(count>=72){issue="rtc_recovery_too_many_archives";break;}
      CaptureDay archived{};
      if(!fileValid(readCapturePathLocked(name,archived))||archived.number!=day){
        issue="rtc_recovery_archive_invalid";break;
      }
      if(!clockRecoveryEmptyCapture(archived,wantedDay)){
        issue="rtc_recovery_archive_has_reading";break;
      }
      String target=name=="/capture.pending"?"/qcapture-pending-"+String(day)+".bin":
                    "/q"+name.substring(1);
      // A power loss may leave a previous backup while NVS later recreates
      // the original. Preserve another copy, never overwrite either version.
      for(unsigned copy=2;copy<=9&&LittleFS.exists(target);++copy){
        target=name=="/capture.pending"?"/q"+String(copy)+"capture-pending-"+String(day)+".bin":
               "/q"+String(copy)+name.substring(1);
      }
      if(name.length()>=sizeof(candidates[count].from)||
         target.length()>=sizeof(candidates[count].to)||LittleFS.exists(target)){
        issue="rtc_recovery_backup_conflict";break;
      }
      name.toCharArray(candidates[count].from,sizeof(candidates[count].from));
      target.toCharArray(candidates[count].to,sizeof(candidates[count].to));
      ++count;
    }
    esp_task_wdt_reset();
    item=root.openNextFile();
  }
  root.close();
  if(!issue&&captureLog.day.number>wantedDay){
    // Back up the verified in-RAM/NVS day, even if its FS archive lagged.
    char path[40];
    snprintf(path,sizeof(path),"/qnvsc%lu.bin",(unsigned long)captureLog.day.number);
    uint8_t bytes[CAPTURE_RECORD_SIZE],verify[CAPTURE_RECORD_SIZE];
    encodeCaptureDay(captureLog.day,bytes);
    const bool created=!LittleFS.exists(path);
    if(created){
      File out=LittleFS.open(path,"w");bool ok=bool(out);
      if(ok){ok=out.write(bytes,sizeof(bytes))==sizeof(bytes);out.flush();out.close();}
      if(!ok)issue="rtc_recovery_nvs_backup_failed";
    }
    if(!issue){
      File copy=LittleFS.open(path,"r");
      bool ok=copy&&copy.size()==sizeof(bytes)&&
              copy.read(verify,sizeof(verify))==sizeof(verify);
      if(copy)copy.close();
      CaptureDay recovered{};
      // Restoring NVS after a reboot increments the in-RAM generation.
      // An older verified empty backup remains safe and must not deadlock retry.
      if(!ok||!decodeCaptureDay(verify,sizeof(verify),recovered)||
         recovered.number!=captureLog.day.number||
         !clockRecoveryEmptyCapture(recovered,wantedDay)||
         (created&&memcmp(bytes,verify,sizeof(bytes))))
        issue="rtc_recovery_nvs_backup_mismatch";
    }
  }
  if(!issue){
    for(size_t i=0;i<count;++i){
      if(!LittleFS.rename(candidates[i].from,candidates[i].to)){
        issue="rtc_recovery_archive_quarantine_failed";break;
      }
      CaptureDay checked{};
      if(!fileValid(readCapturePathLocked(String(candidates[i].to),checked))||
         !clockRecoveryEmptyCapture(checked,wantedDay)){
        issue="rtc_recovery_quarantine_verify_failed";break;
      }
      esp_task_wdt_reset();
    }
  }
  xSemaphoreGive(fsMutex);
  if(!issue)Serial.printf("[RTC] preserved %u future archives under /q*.\n",
                          unsigned(count));
  return issue;
}

// A valid already-recorded target day must survive clock recovery; invalid
// existing target archives fail closed rather than being overwritten.
const char *readClockRecoveryTarget(uint32_t wantedDay,CaptureDay &existing,bool &hasExisting){
  const FileRead result=readCaptureDay(wantedDay,existing);
  hasExisting=result==FileRead::Valid;
  return result==FileRead::Unreadable?"rtc_recovery_fs_busy":
    result==FileRead::Invalid?"rtc_recovery_target_archive_invalid":nullptr;
}
// The old current-day CSV can have legitimate historical intervals. Preserve
// both copies before writing a replacement; never delete or truncate them.
const char *quarantineTargetLegacyDay(uint32_t wantedDay){
  if(xSemaphoreTake(fsMutex,pdMS_TO_TICKS(250))!=pdTRUE)return "rtc_recovery_fs_busy";
  const String base=dayPath(wantedDay);
  const String candidates[2]={base,base+".bak"};
  const char *issue=nullptr;
  for(const String &oldPath:candidates){
    if(!LittleFS.exists(oldPath))continue;
    const String backup="/qprev-"+oldPath.substring(1);
    if(LittleFS.exists(backup)){issue="rtc_recovery_legacy_backup_conflict";break;}
    File source=LittleFS.open(oldPath,"r");
    const size_t oldSize=source?source.size():0;
    if(source)source.close();
    if(!oldSize||!LittleFS.rename(oldPath,backup)){
      issue="rtc_recovery_legacy_backup_failed";break;
    }
    File preserved=LittleFS.open(backup,"r");
    bool ok=preserved&&preserved.size()==oldSize;
    if(preserved)preserved.close();
    if(!ok){issue="rtc_recovery_legacy_backup_verify_failed";break;}
    esp_task_wdt_reset();
  }
  xSemaphoreGive(fsMutex);
  return issue;
}

bool advanceCaptureDay(uint32_t number){
  if(!captureScan.complete())return false;
  if(captureLog.day.number==number){
    if(captureUnreadDay==number&&uint32_t(millis()-lastCaptureAdvanceTry)>=1000){
      lastCaptureAdvanceTry=millis();CaptureDay saved;
      if(openCaptureDay(captureLog,number,readCaptureDay(number,saved),saved))captureUnreadDay=0;
    }
    return true;
  }
  if(captureLog.day.number>number||!validCaptureDayNumber(number))return false;
  if(blockedCaptureDay==number&&uint32_t(millis()-lastCaptureAdvanceTry)<5000)return false;
  blockedCaptureDay=number;lastCaptureAdvanceTry=millis();
  retryCaptureBacklog();
  if(captureLog.day.number){
    captureLog.tick(captureTarget(captureLog.day.number,CAPTURE_COUNT-1)+CAPTURE_WINDOW+1);
    if(!keepCaptureDay())return false;
  }
  CaptureDay saved;
  if(!openCaptureDay(captureLog,number,readCaptureDay(number,saved),saved)){noteUnreadCapture(number);return false;}
  captureUnreadDay=0;saveCaptures();blockedCaptureDay=0;return true;
}
void addCaptureJSON(JsonObject d,const CaptureDay &day,bool durable,bool archived,bool backlog){
  d["day"]=day.number;d["date"]=day.number?dateForDay(day.number):"";d["windowSeconds"]=CAPTURE_WINDOW;
  d["revision"]=day.revision;d["durable"]=durable;d["archived"]=archived;d["backlog"]=backlog;
  JsonArray rows=d["rows"].to<JsonArray>();
  for(unsigned i=0;i<CAPTURE_COUNT;++i){const auto &p=day.points[i];JsonObject row=rows.add<JsonObject>();
    row["minute"]=CAPTURE_MINUTES[i];row["status"]=captureStatusCode(p.status);row["kwh"]=nullptr;row["startedUTC"]=nullptr;row["capturedUTC"]=nullptr;row["delaySeconds"]=nullptr;row["difference"]=nullptr;
    if(p.status==CAPTURE_RECORDED){row["meterId"]=p.source.meterId;row["profile"]=profiles::get(p.source.profile).key;row["kwh"]=p.energy;row["startedUTC"]=p.startedUTC;row["capturedUTC"]=p.capturedUTC;row["delaySeconds"]=p.capturedUTC-captureTarget(day.number,i);row["raw"]=p.raw;row["slave"]=p.source.slave;row["ptNum"]=p.source.ptNum;row["ptDen"]=p.source.ptDen;row["ct"]=p.source.ct;double delta=0;if(i&&captureDifference(day,i-1,delta))row["difference"]=delta;}
  }
}
String captureClock(uint32_t utc){DateTime d(utc+LOCAL_OFFSET);char out[12];snprintf(out,sizeof(out),"%02u:%02u:%02u",d.hour(),d.minute(),d.second());return String(out);}
String csvCaptures(const CaptureDay &day){
  String csv="date,shift,scheduled_wib,read_started_wib,captured_wib,delay_seconds,cumulative_kwh,register_raw,pt_num,pt_den,ct,slave_id,baud,parity,meter_profile,saved_meter_id,status,consumption_since_previous_kwh\r\n";
  for(unsigned i=0;i<CAPTURE_COUNT;++i){const auto &p=day.points[i];char clock[8];snprintf(clock,sizeof(clock),"%02u:%02u",CAPTURE_MINUTES[i]/60,CAPTURE_MINUTES[i]%60);
    csv+=dateForDay(day.number)+","+(i<5?"morning":"evening")+","+clock+",";
    if(p.status==CAPTURE_RECORDED){csv+=captureClock(p.startedUTC)+","+captureClock(p.capturedUTC)+","+String(p.capturedUTC-captureTarget(day.number,i))+","+String(p.energy,6)+","+String(p.raw)+","+String(p.source.ptNum)+","+String(p.source.ptDen)+","+String(p.source.ct)+","+String(p.source.slave)+","+String(p.source.baud)+","+String(p.source.parity)+","+profiles::get(p.source.profile).key+","+String(p.source.meterId)+",";}else csv+=",,,,,,,,,,,,,";
    csv+=captureStatusCode(p.status);csv+=",";double delta=0;if(i&&captureDifference(day,i-1,delta))csv+=String(delta,6);csv+="\r\n";
  }
  return csv;
}

void saveCheckpoint(bool archive) {
  // Only the acquisition task calls this. Retain the large buffers off its stack.
  static Checkpoint c{},verify{};
  if(tracker.day.number&&nvsOK) {
    c.day=tracker.day;c.crc=crc16(reinterpret_cast<const uint8_t*>(&c),offsetof(Checkpoint,crc));
    checkpointOK=verifiedPutIfChanged(prefs,"day",&c,&verify,sizeof(c));
  }else checkpointOK=false;
  esp_task_wdt_reset();
  if(archive)saveArchive();
  esp_task_wdt_reset();
  saveCaptures();lastSave=millis();
}
// ---------------------------------------------------------------------------
// Adaptive-LoRa wire-v7 client, core-1 side: stack record, credential storage,
// durable delivery cursor and record selection. Core 0 owns the radio task.
adaptive::StackStore loraStackStore;
adaptive::Sender adaptiveSender;
adaptive::Cursor adaptiveCursor;
bool adaptiveCursorKnown=false;
uint8_t adaptiveCursorBank=0,adaptiveStream=0;
bool adaptiveCursorLoaded=false;
uint32_t adaptiveCursorTry=0; // last attempt to load it, 0 to try at once
uint32_t adaptiveScanDay=0;
uint32_t adaptiveBootId=0,adaptiveSequence=0,adaptiveLastScan=0,adaptiveObservedRevision=0,adaptiveObservedDay=0,adaptiveObservedClock=0;
uint32_t adaptiveLastTelemetry=0;bool adaptiveTelemetryEver=false;
// Identity of the credential the radio task runs with. A credential stored or
// erased later applies after reset, so the cursor keeps this boot's identity.
uint32_t adaptiveBootIdentity=0;
const char *adaptiveDeliveryError="";

lora::Settings effectiveV1(const lora::Settings &settings){
  lora::Settings applied=settings;
  if(state.adaptive.bootStack==adaptive::STACK_ADAPTIVE)applied.enabled=false; // one radio owner only
  return applied;
}
void setAdaptiveCredentialError(const char *error){strlcpy(state.adaptive.credentialError,error?error:"",sizeof(state.adaptive.credentialError));}
void applyAdaptiveCredential(const adaptive::Credential &c){
  state.adaptive.credentialStored=true;
  state.adaptive.network=c.network;state.adaptive.gateway=c.gateway;state.adaptive.node=c.node;
  state.adaptive.clients=c.clients;state.adaptive.tag=c.tag;setAdaptiveCredentialError("");
}
// Core 1 keeps the boot binding even when a replacement is saved for reboot.
constexpr char FLOOR_KEY[]="floor4";
uint8_t adaptiveFloorRecord[adaptive::FLOOR_SIZE]={};
uint32_t savedFloor=0;

const char *loadAdaptiveCredential(adaptive::Credential &out){
  StationNvs store;
  if(!store.begin(adaptive::CREDENTIAL_NAMESPACE,true))return "credential_absent";
  if(!store.isKey(adaptive::EXPERIMENT_KEY)){
    const bool legacy=store.isKey(adaptive::CREDENTIAL_KEY);
    store.end();
    return legacy?"rf_profile_required":"credential_absent";
  }
  adaptive::ProfilePair pair;
  const bool read=store.getBytes(adaptive::EXPERIMENT_KEY,&pair,sizeof(pair))==sizeof(pair);
  const char *error=read?adaptive::validateCredential(pair.device,sizeof(pair.device),
    pair.record,sizeof(pair.record),out):"adaptive_storage_failed";
  if(!error)error=adaptive::validateProfile(out);
  if(!error){
    applyAdaptiveCredential(out);
    adaptive::bindSessionFloor(adaptiveFloorRecord,out.record);
    if(store.isKey(FLOOR_KEY)){
      uint8_t bytes[adaptive::FLOOR_SIZE];
      const size_t size=store.getBytesLength(FLOOR_KEY);
      if((size!=adaptive::LEGACY_FLOOR_SIZE&&size!=sizeof(bytes))||
          store.getBytes(FLOOR_KEY,bytes,size)!=size)error="session_floor_unreadable";
      else savedFloor=adaptive::readSessionFloor(bytes,size,out.record);
    }
  }
  store.end();
  memset(pair.record,0,sizeof(pair.record));
  return error;
}

void serviceAdaptiveFloor(uint32_t now){
  static uint32_t attempt=0;
  const uint32_t floor=adaptive::requestedFloor();
  if(floor<=savedFloor||(attempt&&uint32_t(now-attempt)<5000))return;
  attempt=now;
  uint8_t verify[sizeof(adaptiveFloorRecord)];
  lora::put32(adaptiveFloorRecord+adaptive::GENERATION_BYTES,floor);
  StationNvs store;
  if(store.begin(adaptive::CREDENTIAL_NAMESPACE,false)){
    if(verifiedPut(store,FLOOR_KEY,adaptiveFloorRecord,verify,sizeof(verify)))savedFloor=floor;
    store.end();
  }
  if(savedFloor<floor)Serial.println("[Adaptive] session floor write failed");
}

void readAdaptiveAirtime(adaptive::BootConfig &boot){
  using namespace airtime_ledger;
  nvs_handle_t handle;
  esp_err_t result=nvs_open(kNamespace,NVS_READONLY,&handle);
  if(result==ESP_OK){
    size_t size=boot.airtime.bytes.size();
    result=nvs_get_blob(handle,kKey,boot.airtime.bytes.data(),&size);
    nvs_close(handle);
    if(result==ESP_OK&&size==boot.airtime.bytes.size()){
      boot.airtimeRead=Restore::RESTORED;
      return;
    }
  }
  boot.airtimeRead=result==ESP_ERR_NVS_NOT_FOUND?Restore::MISSING:Restore::UNREADABLE;
}

void serviceAdaptiveAirtime(){
  using namespace airtime_ledger;
  const Record *record=adaptive::claimAirtimeWrite();
  if(!record)return;
  StationNvs store;Record readback;
  const bool ok=store.begin(kNamespace,false)&&
    verifiedPut(store,kKey,record->bytes.data(),readback.bytes.data(),record->bytes.size());
  adaptive::finishAirtimeWrite(ok);
}

const char *storeAdaptiveCredential(const uint8_t *device,const uint8_t *record){
  adaptive::Credential parsed;
  if(const char *error=adaptive::validateCredential(device,adaptive::PROFILE_SIZE,
      record,adaptive::BOUND_SIZE,parsed))return error;
  if(const char *error=adaptive::validateProfile(parsed))return error;
  StationNvs store;
  if(!nvsOK||!store.begin(adaptive::CREDENTIAL_NAMESPACE,false))return "adaptive_storage_failed";
  adaptive::ProfilePair pair;
  uint8_t verify[sizeof(pair)];
  // Bind a legacy floor to its current owner before replacing the credential.
  // A power cut between these writes leaves the old floor valid for that owner.
  if(store.getBytesLength(FLOOR_KEY)==adaptive::LEGACY_FLOOR_SIZE){
    uint8_t bytes[adaptive::FLOOR_SIZE];
    const bool read=store.getBytes(FLOOR_KEY,bytes,adaptive::LEGACY_FLOOR_SIZE)==adaptive::LEGACY_FLOOR_SIZE;
    const bool owned=read&&store.getBytes(adaptive::EXPERIMENT_KEY,&pair,sizeof(pair))==sizeof(pair)&&
        !memcmp(bytes,pair.record+12,adaptive::GENERATION_BYTES);
    const bool wouldInherit=read&&!memcmp(bytes,record+12,adaptive::GENERATION_BYTES);
    if(owned)adaptive::bindSessionFloor(bytes,pair.record);
    const bool safe=read&&(owned?verifiedPut(store,FLOOR_KEY,bytes,verify,sizeof(bytes)):!wouldInherit);
    if(!safe){
      store.end();
      memset(pair.record,0,sizeof(pair.record));memset(parsed.record,0,sizeof(parsed.record));
      return "session_floor_unreadable";
    }
  }
  memcpy(pair.device,device,sizeof(pair.device));
  memcpy(pair.record,record,sizeof(pair.record));
  const bool ok=verifiedPut(store,adaptive::EXPERIMENT_KEY,reinterpret_cast<const uint8_t *>(&pair),verify,sizeof(pair));
  store.end();
  memset(verify,0,sizeof(verify));memset(pair.record,0,sizeof(pair.record));
  if(ok)applyAdaptiveCredential(parsed);
  memset(parsed.record,0,sizeof(parsed.record));
  if(!ok)return "adaptive_storage_failed";
  state.adaptive.credentialChanged=true;
  return nullptr;
}
const char *eraseAdaptiveCredential(){
  if(loraStackStore.settings.stack!=adaptive::STACK_V1)return "select_wire_v1_first";
  if(state.adaptive.bootStack!=adaptive::STACK_V1)return "restart_wire_v1_first";
  if(!nvsOK)return "adaptive_storage_failed";
  StationNvs store;bool ok=true;
  auto removeKey=[&](const char *key){
    if(store.isKey(key)&&(!store.remove(key)||store.isKey(key)))ok=false;
  };
  if(!store.begin(adaptive::CREDENTIAL_NAMESPACE,false))return "adaptive_storage_failed";
  removeKey(adaptive::EXPERIMENT_KEY);
  if(ok)removeKey(FLOOR_KEY);
  removeKey(adaptive::CREDENTIAL_KEY);
  store.end();
  if(!store.begin(adaptive::CONFIG_NAMESPACE,false))return "adaptive_storage_failed";
  removeKey(adaptive::CONFIG_KEY);
  store.end();
  if(!ok)return "adaptive_storage_failed";
  state.adaptive.credentialStored=false;
  state.adaptive.network=state.adaptive.gateway=state.adaptive.node=0;state.adaptive.clients=0;state.adaptive.tag=0;
  setAdaptiveCredentialError("credential_absent");
  state.adaptive.credentialChanged=true;
  return nullptr;
}

// Delivery cursor, two LittleFS banks per stream. The caller does not hold fsMutex.
const char *adaptiveCursorPath(uint8_t stream,uint8_t bank){
  if(stream==adaptive::STREAM_GAS)return bank?"/alora_ack_gas_b.bin":"/alora_ack_gas_a.bin";
  return bank?"/alora_ack_power_b.bin":"/alora_ack_power_a.bin";
}
// A cursor for another credential, or a damaged one, means "nothing confirmed
// yet": durable records are offered again and the website keeps one copy per
// event ID. False: a file cannot be read now, ask again.
bool loadAdaptiveCursor(uint8_t stream){
  adaptiveCursorKnown=false;adaptiveCursor=adaptive::Cursor{};adaptiveCursorBank=0;
  if(!fsOK||xSemaphoreTake(fsMutex,0)!=pdTRUE)return false;
  const char *const paths[2]={adaptiveCursorPath(stream,0),adaptiveCursorPath(stream,1)};
  adaptive::Cursor banks[2];FileRead result[2];
  const bool readable=readCursorBanks<adaptive::CURSOR_SIZE>(stationFiles,paths,[stream](const uint8_t *bytes,adaptive::Cursor &out){
    return adaptive::decodeCursor(bytes,adaptive::CURSOR_SIZE,stream,adaptiveBootIdentity,out);},banks,result);
  xSemaphoreGive(fsMutex);
  if(!readable)return false;
  const adaptive::Cursor &a=banks[0],&b=banks[1];
  const bool hasA=result[0]==FileRead::Valid,hasB=result[1]==FileRead::Valid;
  if(hasA&&(!hasB||int32_t(a.sequence-b.sequence)>=0)){adaptiveCursor=a;adaptiveCursorBank=0;adaptiveCursorKnown=true;}
  else if(hasB){adaptiveCursor=b;adaptiveCursorBank=1;adaptiveCursorKnown=true;}
  return true;
}
bool saveAdaptiveCursor(uint8_t stream,uint32_t day,uint8_t index){
  adaptive::Cursor next;next.stream=stream;next.day=day;next.index=index;next.identity=adaptiveBootIdentity;
  next.sequence=adaptiveCursorKnown?adaptiveCursor.sequence+1:1;if(!next.sequence)next.sequence=1;
  const uint8_t bank=adaptiveCursorKnown?uint8_t(adaptiveCursorBank^1):0;
  uint8_t bytes[adaptive::CURSOR_SIZE],verify[adaptive::CURSOR_SIZE];
  if(!adaptive::encodeCursor(next,bytes)||!fsOK||xSemaphoreTake(fsMutex,pdMS_TO_TICKS(200))!=pdTRUE)return false;
  const char *path=adaptiveCursorPath(stream,bank);
  const bool ok=writeChecked(stationFiles,FilePath(path),bytes,verify,sizeof(bytes));
  xSemaphoreGive(fsMutex);
  if(!ok)return false;
  adaptiveCursor=next;adaptiveCursorBank=bank;adaptiveCursorKnown=true;
  return true;
}

// Unlike readCaptureFile(), a busy lock or an unreadable existing file is never
// mistaken for "no captures that day".
FileRead readAdaptiveCaptureDay(uint32_t day,CaptureDay &out){
  if(day==captureLog.day.number&&(captureNVSOK||captureFSOK)){out=captureLog.day;return FileRead::Valid;}
  if(day==capturePending.number&&capturePending.number){out=capturePending;return FileRead::Valid;}
  if(!fsOK||xSemaphoreTake(fsMutex,pdMS_TO_TICKS(100))!=pdTRUE)return FileRead::Unreadable;
  const FileRead result=readCaptureArchive(stationFiles,day,captureArchiveReadBytes,out);
  xSemaphoreGive(fsMutex);
  return result;
}

struct AdaptiveDurable {
  uint64_t sinceMs=0;
  uint32_t day=0,clockRevision=0;
  uint8_t index=0,length=0;
  uint8_t bytes[lora_app::MAX_BYTES]={};
} adaptiveDurable;
uint64_t monotonicMs(){return uint64_t(esp_timer_get_time()/1000);}
uint64_t adaptiveProgressMs=0; // last durable record accepted over LoRa on this boot
constexpr uint32_t ADAPTIVE_POWER_WINDOW_DAYS=30; // same backfill window as the HTTPS uploader
constexpr uint32_t ADAPTIVE_IDLE_SCAN_MS=15000;
iot::UnreadableDays adaptiveUnreadable;
// False: nothing to send from this day in this call. A damaged file stays in
// place, and later days continue after repeated scans.
bool useAdaptiveDay(FileRead result,uint32_t day,uint32_t latest,const char *absent,const char *damaged){
  bool skipped=false;
  const iot::DayStep step=iot::dayStep(result,day,adaptiveUnreadable,skipped);
  if(skipped)Serial.printf("[Adaptive] archive day %lu is damaged; kept for review, later days continue, total=%lu\n",
                         (unsigned long)day,(unsigned long)adaptiveUnreadable.count);
  if(step==iot::DayStep::Use)return true;
  adaptiveDeliveryError=result==FileRead::Absent?absent:result==FileRead::Unreadable?"archive_read_retry":damaged;
  if(step==iot::DayStep::Next)adaptiveScanDay=iot::nextScanDay(day,latest);
  return false;
}
// Kept out of the scan, because the status copy is large.
__attribute__((noinline)) iot::Position httpsPosition(){
  const iot::Status uplink=iot::readStatus();
  const char *profile=iot::compiledMeterProfile();
  iot::Position p;
  p.day=uplink.lastAckDay;p.index=uplink.lastAckSlot;
  p.known=profile&&uplink.cursorVerified;p.gas=profile&&!strcmp(profile,flow_meter::PROFILE_KEY);
  return p;
}
// Find the oldest durable record even while a status offer is awaiting a Grant.
// Only the existing sender owns the on-air offer and advances the cursor.
void selectAdaptiveDurable(){
  if(!state.utc)return; // without a clock a record from the future is not recognised
  auto &recordOffer=adaptiveDurable;
  recordOffer.clockRevision=state.clockRevision;
  const char *boundProfile=iot::compiledMeterProfile();
  iot::Position own;
  own.day=adaptiveCursor.day;own.index=adaptiveCursor.index;
  own.known=adaptiveCursorKnown;own.gas=adaptiveStream==adaptive::STREAM_GAS;
  const iot::Position from=iot::loraStart(own,httpsPosition());
  if(adaptiveStream==adaptive::STREAM_POWER){
    const uint32_t latest=captureLog.day.number;
    if(!latest)return;
    const uint32_t retained=latest>ADAPTIVE_POWER_WINDOW_DAYS?latest-ADAPTIVE_POWER_WINDOW_DAYS:1;
    const uint32_t earliest=from.known?std::max(from.day,retained):retained;
    const char *windowError=from.known&&from.day<retained?"archive_window_exceeded":"";
    const uint32_t day=adaptiveScanDay>=earliest&&adaptiveScanDay<=latest?adaptiveScanDay:earliest;
    adaptiveScanDay=0;
    {
      CaptureDay record;
      if(!useAdaptiveDay(readAdaptiveCaptureDay(day,record),day,latest,windowError,"archive_corrupt_needs_review"))return;
      for(unsigned i=0;i<CAPTURE_COUNT;++i){
        const auto pick=iot::loraPick(from,day,uint8_t(i),record.points[i].capturedUTC,state.utc);
        if(pick==iot::LoraPick::Next)continue;
        const auto candidate=iot::checkpointUpload(record,i,boundProfile);
        if(candidate==iot::CheckpointUpload::Skip)continue;
        if(candidate==iot::CheckpointUpload::Blocked){++state.adaptive.skippedInvalid;continue;} // the website rejects it permanently
        if(pick==iot::LoraPick::Wait){adaptiveDeliveryError="record_time_in_future";return;}
        const MeterCapture &p=record.points[i];
        lora_app::Record r;r.kind=lora_app::POWER_CHECKPOINT;r.profile=p.source.profile;r.index=uint8_t(i);
        r.key=day;r.started=p.startedUTC;r.captured=p.capturedUTC;r.energy=p.energy;
        const size_t length=lora_app::encode(r,recordOffer.bytes);
        if(!length){++state.adaptive.skippedInvalid;continue;}
        recordOffer.day=day;recordOffer.index=uint8_t(i);recordOffer.length=uint8_t(length);
        recordOffer.sinceMs=iot::durableWaitStart(adaptive::durableWaitSince(monotonicMs(),state.utc,p.capturedUTC),adaptiveProgressMs);
        adaptiveDeliveryError=windowError;return;
      }
    }
    adaptiveScanDay=iot::nextScanDay(day,latest);
    adaptiveDeliveryError=windowError;
    return;
  }else if(adaptiveStream==adaptive::STREAM_GAS){
    if(boundProfile&&strcmp(boundProfile,flow_meter::PROFILE_KEY))return;
    const uint32_t latest=state.utc/86400,retained=latest-flow_meter::RETENTION_DAYS+1;
    const uint32_t earliest=from.known&&from.day>retained?from.day:retained;
    const uint32_t day=adaptiveScanDay>=earliest&&adaptiveScanDay<=latest?adaptiveScanDay:earliest;
    adaptiveScanDay=0;
    {
      flow_meter::HourlyDay record;
      if(!useAdaptiveDay(flow_meter::readHourlyDay(fsMutex,day,record),day,latest,"","gas_archive_corrupt_needs_review"))return;
      for(unsigned i=0;i<flow_meter::HOURS_PER_DAY;++i){
        const auto &h=record.records[i];
        const auto pick=iot::loraPick(from,day,uint8_t(i),h.captured,state.utc);
        if(pick==iot::LoraPick::Next)continue;
        if(pick==iot::LoraPick::Wait){adaptiveDeliveryError="record_time_in_future";return;}
        lora_app::Record r;r.kind=lora_app::GAS_HOURLY;r.profile=lora_app::GAS_PROFILE;r.index=uint8_t(i);
        r.key=day;r.started=h.started;r.captured=h.captured;r.gas=h.sample;
        const size_t length=lora_app::encode(r,recordOffer.bytes);
        if(!length){++state.adaptive.skippedInvalid;continue;}
        recordOffer.day=day;recordOffer.index=uint8_t(i);recordOffer.length=uint8_t(length);
        recordOffer.sinceMs=iot::durableWaitStart(adaptive::durableWaitSince(monotonicMs(),state.utc,h.captured),adaptiveProgressMs);
        adaptiveDeliveryError="";return;
      }
    }
    adaptiveScanDay=iot::nextScanDay(day,latest);
  }
  adaptiveDeliveryError="";
}
void selectAdaptiveTelemetry(bool enabled){
  if(adaptiveStream!=adaptive::STREAM_POWER)return;
  const uint32_t now=millis();
  const bool fresh=state.haveEnergy&&state.profileReady&&state.online&&!diagnosticActive&&!meterLabActive&&!scanner.running()&&
    isfinite(state.energy)&&state.lastEnergyUTC&&uint32_t(now-state.lastGoodMs)<=15000;
  if(!adaptive::telemetryDue(enabled,fresh,now,
                             adaptiveTelemetryEver,adaptiveLastTelemetry,loraStackStore.settings.minutes))return;
  const char *boundProfile=iot::compiledMeterProfile();
  if(boundProfile&&strcmp(boundProfile,profiles::get(state.config.profile).key))return;
  adaptiveTelemetryEver=true;adaptiveLastTelemetry=now;
  lora_app::Record r;r.kind=lora_app::POWER_TELEMETRY;r.profile=state.config.profile;
  if(!++adaptiveSequence)adaptiveSequence=1;
  r.key=adaptiveBootId;r.sequence=adaptiveSequence;r.captured=state.lastEnergyUTC;r.energy=state.energy;
  r.currentPresent=iot::freshCurrent(true,state.config.profile,state.currentA,state.lastCurrentMs,now);
  r.currentA=r.currentPresent?state.currentA:0;
  uint8_t bytes[lora_app::MAX_BYTES];
  const size_t length=lora_app::encode(r,bytes);
  if(length)adaptiveSender.begin(adaptive::KIND_TELEMETRY,adaptiveStream,0,0,bytes,length);
}
const char *adaptiveSenderError(){
  if(adaptiveSender.stop==adaptive::STOP_NOT_ADMITTED)return "payload_not_admitted";
  if(adaptiveSender.stop==adaptive::STOP_TOO_LARGE)return "payload_too_large";
  return "";
}
// Link heartbeat. Sent while the station is synchronised and has nothing else
// queued, so the Gateway lists it without a meter reading or a valid clock.
constexpr uint32_t ADAPTIVE_STATUS_MS=2UL*60000UL;
uint32_t adaptiveLastStatus=0;
bool adaptiveStatusEver=false,adaptiveStatusConfirmed=false;
adaptive::StationIdentity adaptiveIdentity; // of this start
void selectAdaptiveStatus(uint32_t now,const adaptive::LinkView &link){
  if(!adaptiveSender.idle()||adaptiveSender.held())return;
  if(link.phase!=adaptive::LINK_ONLINE)return;
  if(adaptiveStatusEver&&uint32_t(now-adaptiveLastStatus)<(adaptiveStatusConfirmed?ADAPTIVE_STATUS_MS:30000UL))return;
  const bool flow=state.sourceReady&&flowReader(state);
  lora_app::Record r;r.kind=lora_app::STATION_STATUS;
  r.profile=!state.sourceReady?0:flow?lora_app::GAS_PROFILE:state.config.profile;
  if(r.profile&&r.profile!=lora_app::GAS_PROFILE&&!profiles::valid(r.profile))r.profile=0;
  r.index=(state.online?lora_app::STATUS_METER_ONLINE:0)|
          (flow?(state.gas.fresh(now)?lora_app::STATUS_READING_FRESH:0):
                (state.haveEnergy&&uint32_t(now-state.lastGoodMs)<=15000?lora_app::STATUS_READING_FRESH:0))|
          (state.utc?lora_app::STATUS_CLOCK_VALID:0)|(link.httpsHealthy?lora_app::STATUS_HTTPS_ONLINE:0);
  if(!++adaptiveSequence)adaptiveSequence=1;
  r.key=adaptiveBootId;r.sequence=adaptiveSequence;
  r.deviceFingerprint=iot::deviceFingerprint();
  uint8_t bytes[lora_app::MAX_BYTES];
  const size_t length=lora_app::encode(r,bytes);
  if(length&&adaptiveSender.begin(adaptive::KIND_TELEMETRY,adaptiveStream,0,0,bytes,length)){
    adaptiveStatusEver=true;adaptiveLastStatus=now;
    Serial.printf("[Adaptive] status heartbeat seq=%lu flags=0x%02x\n",(unsigned long)r.sequence,unsigned(r.index));
  }
}
void publishAdaptiveStatus(){
  auto &a=state.adaptive;
  a.storedStack=loraStackStore.settings.stack;a.policy=loraStackStore.settings.policy;a.minutes=loraStackStore.settings.minutes;
  a.stackGeneration=loraStackStore.generation;a.stackCorrupt=loraStackStore.corrupt;
  a.floorPending=a.active&&adaptive::requestedFloor()>savedFloor;
  a.stream=adaptiveStream;a.cursorKnown=adaptiveCursorKnown;a.cursorDay=adaptiveCursor.day;a.cursorIndex=adaptiveCursor.index;
  const auto &p=adaptiveSender.pending;
  a.pending=p.active;a.waiting=p.waiting;a.pendingKind=p.kind;a.pendingDay=p.day;a.pendingIndex=p.index;
  a.durableWaiting=adaptiveDurable.length||(p.active&&p.kind==adaptive::KIND_DURABLE&&!p.saving);
  a.durableSinceMs=adaptiveDurable.sinceMs;
  a.offered=adaptiveSender.offered;a.accepted=adaptiveSender.accepted;a.retried=adaptiveSender.retried;
  a.droppedTelemetry=adaptiveSender.droppedTelemetry;a.lastResult=adaptiveSender.lastResult;
  a.deliveryStopped=adaptiveSender.stop!=adaptive::STOP_NONE;
  const char *bootError=a.bootStack==adaptive::STACK_ADAPTIVE&&!a.active?a.credentialError:"";
  const char *senderError=adaptiveSenderError();
  strlcpy(a.deliveryError,*senderError?senderError:*bootError?bootError:*adaptiveDeliveryError?adaptiveDeliveryError:
    adaptiveIdentity.unconfirmed()?"station_status_not_accepted":"",sizeof(a.deliveryError));
}
// Core 1 owns both the active trial and the RTC handoff. Only a software restart reuses it.
RTC_NOINIT_ATTR uint32_t transportMagic,transportMode;
RTC_NOINIT_ATTR ntp_carry::Record ntpCandidateCarry; // the same for the answer that waits for its repetition
RTC_NOINIT_ATTR ntp_carry::Record ntpCarry; // core 0: written before a controlled restart, read once in setup()
RTC_NOINIT_ATTR adaptive::OfflineBackoff transportBackoff;
bool transportSucceeded=false;
bool transportStartupFallback=false;

bool transportWifiCapable(){
  return iot::websiteHeaderPresent()&&ownerNetwork.mode!=NETWORK_AP&&ownerNetwork.ssid[0];
}
void retainTransport(adaptive::Transport mode){
  transportMode=uint32_t(adaptive::retainedTransport(mode,transportWifiCapable()));
  transportMagic=adaptive::TRANSPORT_MAGIC;
}
void fallbackFromLoRaStartup(){
  transportStartupFallback=true;
  transportBackoff=adaptive::finishTransportTurn(transportBackoff,adaptive::Transport::LoRa,false);
  retainTransport(adaptive::Transport::Https);
  iot::setSuspended(false);
}
// Called once per acquisition cycle. Cheap when idle; archive scans are rate limited.
void serviceAdaptiveLoRa(){
  if(!state.adaptive.active)return;
  const uint32_t now=millis();
  const adaptive::LinkView link=adaptive::readAdaptiveView();
  if(link.startupFailed){
    state.adaptive.active=false;
    adaptiveDeliveryError="adaptive_start_failed";
    fallbackFromLoRaStartup();
    return;
  }
  const bool synced=link.phase==adaptive::LINK_ONLINE;
  const auto preferred=adaptive::preferredTransport(true,link.httpsHealthy,synced);
  const bool telemetryEnabled=adaptive::loraTelemetryEnabled(loraStackStore.settings.policy,preferred,synced);
  if(!telemetryEnabled)adaptiveTelemetryEver=false;
  const bool flow=flowReader(state);
  const bool window=flow?(state.utc&&flow_meter::hourWindowProtected(state.utc)):
                        (state.rtc&&captureLog.urgent(state.utc));
  // Floor and archive writes have the wider upload hold. A radio lease
  // only needs to avoid the short on-time meter capture window.
  const uint32_t intoHour=state.utc%flow_meter::HOUR_SECONDS;
  const bool leaseHold=flow&&state.utc?
      (intoHour<=flow_meter::CAPTURE_WINDOW_SECONDS||intoHour>=flow_meter::HOUR_SECONDS-2):window;
  if(!leaseHold)serviceAdaptiveAirtime();
  if(!window&&state.adaptive.credentialStored)serviceAdaptiveFloor(now);
  adaptiveSender.tick(now);
  adaptive::Result result;
  while(adaptive::takeAdaptiveResult(result)){
    const bool alreadyStopped=adaptiveSender.stop!=adaptive::STOP_NONE;
    const auto &pending=adaptiveSender.pending;
    const bool statusResult=pending.waiting&&pending.id==result.id&&pending.bytes[2]==lora_app::STATION_STATUS;
    const auto event=adaptiveSender.onResult(result.id,result.outcome,now);
    if(statusResult){
      adaptiveLastStatus=now;
      adaptiveStatusConfirmed=event==adaptive::EVENT_TELEMETRY_SENT;
      const bool opened=adaptiveIdentity.open();
      adaptiveIdentity.result(result.outcome);
      if(!opened&&adaptiveIdentity.unconfirmed())
        Serial.printf("[Adaptive] the Gateway accepted none of %u station statuses; records go without it\n",unsigned(adaptive::StationIdentity::LIMIT));
    }
    if(event!=adaptive::EVENT_NONE)state.adaptive.lastAcceptedMs=uint64_t(esp_timer_get_time()/1000);
    if(event==adaptive::EVENT_TELEMETRY_SENT)++state.adaptive.telemetrySent;
    if(!alreadyStopped&&adaptiveSender.stop)
      Serial.printf("[Adaptive] %s; one offer every %lu min until one is admitted\n",adaptiveSenderError(),(unsigned long)(adaptive::STOP_RETRY_MS/60000UL));
    if(alreadyStopped&&!adaptiveSender.stop)Serial.println("[Adaptive] an offer was admitted; normal delivery");
  }
  if(!window&&adaptiveSender.cursorSaveDue(now)){
    const auto &p=adaptiveSender.pending;
    if(saveAdaptiveCursor(p.stream,p.day,p.index)){adaptiveSender.cursorSaved();adaptiveProgressMs=monotonicMs();++state.adaptive.cursorWrites;adaptiveLastScan=0;}
    else{adaptiveSender.cursorSaveFailed(now);++state.adaptive.cursorWriteFailures;}
  }
  // Follow the active meter mode. An unaccepted record is abandoned, not lost:
  // its cursor never advanced, so it is selected again in its own mode.
  const uint8_t stream=state.sourceReady?(flowReader(state)?adaptive::STREAM_GAS:adaptive::STREAM_POWER):0;
  if(stream!=adaptiveStream){
    adaptiveSender.abandon();
    if(!adaptiveSender.idle())return;
    adaptiveStream=stream;
    adaptiveDurable.length=0;
    adaptiveCursorLoaded=false;adaptiveCursorKnown=false;adaptiveCursorTry=0;
    adaptiveLastScan=adaptiveScanDay=0;
    adaptiveDeliveryError="";
  }
  // Choose again after a clock change. The cursor did not advance, so nothing is lost.
  if(adaptiveSender.chosenUnderOtherClock(state.clockRevision))adaptiveSender.abandon();
  if(adaptiveObservedClock!=state.clockRevision){
    adaptiveObservedClock=state.clockRevision;
    adaptiveDurable.length=0;adaptiveLastScan=adaptiveScanDay=0;
  }
  if(!adaptiveStream||diagnosticActive||meterLabActive){
    if(!diagnosticActive&&!meterLabActive)selectAdaptiveStatus(now,link);
    if(adaptiveSender.readyToOffer(now)){
      const auto &p=adaptiveSender.pending;
      adaptive::Offer offer;offer.id=p.id;
      offer.length=p.length;memcpy(offer.bytes,p.bytes,p.length);
      if(adaptive::offerAdaptive(offer))adaptiveSender.offeredNow();
    }
    return;
  }
  // Keep archive reads away from the capture windows, as the HTTPS uploader does.
  if(preferred==adaptive::Transport::Https)adaptiveLastScan=adaptiveScanDay=0;
  if(!window&&fsOK&&!adaptiveCursorLoaded&&(!adaptiveCursorTry||uint32_t(now-adaptiveCursorTry)>=1000)){
    adaptiveCursorTry=now?now:1;
    adaptiveCursorLoaded=loadAdaptiveCursor(adaptiveStream);
    adaptiveDeliveryError=adaptiveCursorLoaded?"":"cursor_read_retry";
  }
  const uint32_t revision=adaptiveStream==adaptive::STREAM_POWER?captureLog.day.revision:state.gasHistoryRevision;
  const uint32_t day=adaptiveStream==adaptive::STREAM_POWER?captureLog.day.number:state.utc/86400;
  if(revision!=adaptiveObservedRevision||day!=adaptiveObservedDay){adaptiveObservedRevision=revision;adaptiveObservedDay=day;adaptiveLastScan=adaptiveScanDay=0;}
  // Give a due identity heartbeat first use of an idle sender. Once offered
  // it keeps its turn, while ordinary telemetry can yield to a checkpoint.
  const auto &p=adaptiveSender.pending;
  if(p.active&&!p.waiting&&!p.saving&&
     ((p.kind==adaptive::KIND_DURABLE&&preferred==adaptive::Transport::Https)||
      (p.bytes[2]==lora_app::POWER_TELEMETRY&&!telemetryEnabled))){
    // An unaccepted archive remains available from its own cursor. A turn
    // already handed to the radio can finish and save a genuine receipt.
    adaptiveSender.abandon();
  }
  if(!window)selectAdaptiveStatus(now,link);
  const bool statusPending=p.active&&p.bytes[2]==lora_app::STATION_STATUS;
  // At most one archive day per acquisition cycle, even after an outage.
  if(preferred==adaptive::Transport::LoRa&&!adaptiveDurable.length&&
     (!p.active||p.kind==adaptive::KIND_TELEMETRY)&&!window&&fsOK&&adaptiveCursorLoaded&&
     (adaptiveScanDay||!adaptiveLastScan||uint32_t(now-adaptiveLastScan)>=ADAPTIVE_IDLE_SCAN_MS)){
    adaptiveLastScan=now;if(!adaptiveLastScan)adaptiveLastScan=1;
    selectAdaptiveDurable();
  }
  if(preferred==adaptive::Transport::LoRa&&!statusPending&&adaptiveIdentity.open()&&!window&&adaptiveDurable.length&&
     adaptiveSender.begin(adaptive::KIND_DURABLE,adaptiveStream,adaptiveDurable.day,
                          adaptiveDurable.index,adaptiveDurable.bytes,adaptiveDurable.length,adaptiveDurable.clockRevision))
    adaptiveDurable.length=0;
  if(!statusPending&&adaptiveIdentity.open()&&!adaptiveDurable.length&&adaptiveSender.canSelect()&&!adaptiveSender.held()&&!adaptiveScanDay&&!window)
    selectAdaptiveTelemetry(telemetryEnabled);
  if(synced&&adaptiveSender.readyToOffer(now)){
    adaptive::Offer offer;offer.id=p.id;
    offer.length=p.length;memcpy(offer.bytes,p.bytes,p.length);
    if(adaptive::offerAdaptive(offer))adaptiveSender.offeredNow();
  }
}
void switchTransport(adaptive::Transport turn,adaptive::Transport next,const char *reason){
  transportBackoff=adaptive::finishTransportTurn(transportBackoff,turn,transportSucceeded);
  retainTransport(next);
  Serial.printf("[Transport] switching to %s: %s; controlled restart\n",next==adaptive::Transport::Https?"Wi-Fi":"LoRa",reason);
  transportRestartPending.store(true,std::memory_order_release);
}
// v1 settings are handed to its service.
void loadAdaptiveBoot(){
  auto &a=state.adaptive;
  if(nvsOK)loraStackStore.load(prefs);
  if(loraStackStore.corrupt)Serial.println("[Adaptive] stack record corrupt, save stack again");
  a.bootStack=loraStackStore.settings.stack;
  adaptive::Credential credential;
  const char *error=nvsOK?loadAdaptiveCredential(credential):"adaptive_storage_failed";
  if(error)setAdaptiveCredentialError(error);
  adaptive::BootConfig boot;
  const bool websiteHeader=iot::websiteHeaderPresent();
  const bool stationConfigured=ownerNetwork.mode!=NETWORK_AP&&ownerNetwork.ssid[0];
  const bool useRetained=esp_reset_reason()==ESP_RST_SW&&transportMagic==adaptive::TRANSPORT_MAGIC;
  if(!useRetained)transportBackoff={};
  const auto turn=adaptive::bootTransport(websiteHeader,stationConfigured,useRetained,
      useRetained?transportMagic:0,useRetained?transportMode:0);
  a.wifiTurn=websiteHeader&&turn==adaptive::Transport::Https;
  const bool loraTurn=a.bootStack==adaptive::STACK_ADAPTIVE&&!a.wifiTurn;
  boot.httpsFallback=websiteHeader;
  if(loraTurn&&!error){
    boot.floor=savedFloor;memcpy(boot.device,credential.device,sizeof(boot.device));
    readAdaptiveAirtime(boot);
    memcpy(boot.record,credential.record,sizeof(boot.record));
    adaptiveBootId=adaptive::loraBootId(esp_random());
    adaptiveBootIdentity=credential.identity;
    a.active=adaptive::configureAdaptiveLoRa(boot);
    if(!a.active)adaptiveDeliveryError="adaptive_start_failed";
  }else if(a.bootStack==adaptive::STACK_ADAPTIVE&&error){
    Serial.printf("[Adaptive] %s\n",error);
  }
  if(loraTurn&&!a.active)fallbackFromLoRaStartup();
  else retainTransport(turn);
  iot::setSuspended(adaptive::suspendHttps(websiteHeader,a.active));
  if(a.bootStack==adaptive::STACK_ADAPTIVE&&!error&&websiteHeader)
    Serial.printf("[Transport] boot mode=%s\n",a.active?"LoRa (HTTPS paused this boot)":"Wi-Fi");
  memset(boot.record,0,sizeof(boot.record));memset(credential.record,0,sizeof(credential.record));
  publishAdaptiveStatus();
}

void publish() {
  state.meterConfigured=configOK&&meterSettingsBank.bank>=0;state.meterSettingsDegraded=meterSettingsBank.degraded;state.networkSettingsDegraded=networkSettingsBank.degraded;
  state.meterConfigGeneration=meterSettingsBank.generation;state.networkConfigGeneration=networkSettingsBank.generation;
  scanner.refresh(millis());state.scan=scanner.progress;state.profileReady=configOK&&productionProfileReady(state.config,selectedMeterId,meterRegistry.registry);
  state.discoveryRunning=meterLabActive;state.savedMeterId=selectedMeterId;const auto *saved=meterRegistry.registry.find(selectedMeterId);strlcpy(state.meterName,saved?saved->name:"",sizeof(state.meterName));
  normalReader.discovery.refresh(millis());publishMeterLab();
  strlcpy(state.captureRecovery,captureRecoverySource,sizeof(state.captureRecovery));state.captureNVSVerified=captureNVSOK;
  const uint32_t now=millis();const bool power=powerReader(state);
  state.sourceDegraded=sourceBank.degraded||legacySourceDegraded;
  state.lastGoodMs=lastGood;state.haveEnergy=power&&haveSample;
  state.online=flowReader(state)?state.gas.fresh(now):power&&state.lastContactMs&&uint32_t(now-state.lastContactMs)<=15000;
  static uint32_t lastRadioSample=0;
  static bool radioWasPower=false;
  if(radioWasPower!=power||uint32_t(now-lastRadioSample)>=1000){
    lastRadioSample=now;radioWasPower=power;LoRaTelemetry packet;
    const bool loraRtc=state.clockSource==ClockSource::RTC;
    packet.utc=loraRtc?state.utc:0;packet.ageMs=state.haveEnergy?uint32_t(now-lastGood):UINT32_MAX;
    packet.kwh=power?state.energy:0;packet.meterId=selectedMeterId;packet.profile=state.config.profile;
    packet.day=captureLog.day.number;packet.revision=captureLog.day.revision;
    packet.flags=(state.haveEnergy&&isfinite(state.energy)&&packet.ageMs<=15000?1:0)|
      (loraRtc?2:0)|((captureNVSOK||captureFSOK)?4:0)|(power&&state.online?8:0)|
      ((diagnosticActive||meterLabActive||scanner.running())?16:0);
    publishLoRaTelemetry(packet);
  }
  state.captures=captureLog.day;state.capturePending=capturePending;state.captureDurable=captureNVSOK||captureFSOK;state.captureArchiveOK=captureFSOK;state.captureBacklog=captureBacklog;
  state.diagnosticManual=diagnostic.options.manualDirection;state.day=tracker.day;state.muted=muted;
  state.storage=fsOK&&nvsOK&&state.sourceReady&&(flowReader(state)?state.gasArchiveOK:
      archiveOK&&checkpointOK&&configOK&&(!captureLog.day.number||(state.captureDurable&&!captureBacklog)));
  publishAdaptiveStatus();
  state.gasHourPending=fsOK&&!gasHours.empty(); // without a mounted flash a wait saves nothing
  xQueueOverwrite(snapshotQueue,&state);
}

void publishDiagnostic(){
  if(xSemaphoreTake(diagnosticViewMutex,0)!=pdTRUE){diagnosticPublishDue=true;return;}
  diagnosticPublishDue=false;
  diagnosticView.active=diagnosticActive;diagnosticView.busy=diagnostic.busy();diagnosticView.evidence=diagnostic.evidence;
  diagnosticView.link=diagnosticActive?diagnostic.current:diagnosticLink(state.config);diagnosticView.options=diagnosticActive?diagnostic.options:normalReader.options;diagnosticView.status=diagnosticActive?diagnostic.lastStatus:normalReader.lastStatus;
  diagnosticView.discarded=diagnostic.logDiscarded;if(diagnosticLogView&&diagnostic.logStorage)diagnostic.copyLog(diagnosticLogView,DIAGNOSTIC_LOG_SIZE+1);
  xQueueOverwrite(diagnosticViewQueue,&diagnosticView);xSemaphoreGive(diagnosticViewMutex);lastDiagnosticPublish=millis();
}
void serviceDiagnosticStop(){
  if(meterLabActive&&meterLabStopRun.load(std::memory_order_relaxed)==normalReader.discovery.run){normalReader.abortRequested=true;normalReader.discovery.cancel();}
  DiagnosticStop stop;
  if(xQueueReceive(diagnosticStopQueue,&stop,0)==pdTRUE){if(meterLabActive){normalReader.abortRequested=true;normalReader.discovery.cancel();}diagnosticActiveGeneration=stop.generation;diagnostic.emergencyStop();if(stop.action==2){resumeRequested=true;entryRequested=false;}}
}
void serviceDiagnostic(){
  esp_task_wdt_reset();diagnostic.drainSerial();serviceDiagnosticStop();
  if(uint32_t(millis()-lastFlowPublish)>=50){publish();lastFlowPublish=millis();}
  if(diagnosticActive&&!resumeRequested){
    DiagnosticInput input;
    for(uint8_t n=0;n<4&&diagnostic.consoleCount<DiagnosticEngine::CONSOLE_CAPACITY&&xQueueReceive(diagnosticInputQueue,&input,0)==pdTRUE;++n){
      if(input.generation!=diagnosticActiveGeneration)continue;
      if(!strcmp(input.line,"resume")){resumeRequested=true;diagnostic.emergencyStop();}
      else if(!diagnostic.submit(input.line))diagnostic.logf("[CONSOLE_FULL] command refused. Wait for queued work\n");
    }
    if(uint32_t(millis()-lastDiagnosticPublish)>=100){publishDiagnostic();publish();}
  }
  if(diagnosticPublishDue)publishDiagnostic();
}
void enterDiagnostic(){
  if(!powerReader(state)||diagnosticActive||meterLabActive||scanner.running()||uxQueueMessagesWaiting(commandQueue))return;
  if(!attachDiagnosticLog()){entryRequested=false;Serial.println("[Diagnostic] not enough memory for the log. Close dashboard tabs and retry.");return;}
  ++state.modeRevision;diagnosticActive=true;state.diagnosticActive=true;publish();
  interruptRecording();saveCheckpoint(true);haveSample=false;energyGate.reset();state.lastContactMs=0;state.ratios=false;state.power=NAN;
  currentAttempt=1;entryRequested=false;resumeRequested=false;diagnostic.activeBaud=0;
  // Normal reader retains shared library defaults and register plans.
  diagnostic.options=normalReader.options;diagnostic.options.rx=PIN_RX;diagnostic.options.tx=PIN_TX;diagnostic.options.dir=PIN_RS485_DE;diagnostic.options.manualDirection=state.config.direction==DIRECTION_MANUAL;
  memcpy(diagnostic.auditPlan,normalReader.auditPlan,sizeof(diagnostic.auditPlan));diagnostic.auditCount=normalReader.auditCount;
  memcpy(diagnostic.BAUDS,normalReader.BAUDS,sizeof(diagnostic.BAUDS));memcpy(diagnostic.PARITIES,normalReader.PARITIES,sizeof(diagnostic.PARITIES));
  diagnostic.baudCount=normalReader.baudCount;diagnostic.parityCount=normalReader.parityCount;diagnostic.firstID=normalReader.firstID;diagnostic.lastID=normalReader.lastID;
  diagnostic.connectedCapture=DiagnosticEngine::Capture{};diagnostic.isolatedCapture=DiagnosticEngine::Capture{};
  diagnostic.current=diagnosticLink(state.config);diagnostic.evidence=DiagnosticEngine::Evidence{};diagnostic.clearLog();
  diagnostic.parityErrors.store(0);diagnostic.frameErrors.store(0);diagnostic.fifoErrors.store(0);diagnostic.bufferErrors.store(0);diagnostic.breakErrors.store(0);
  diagnostic.serialInputEnabled=true;diagnostic.serialOutput=true;++diagnosticView.generation;
  diagnostic.logf("[MAINTENANCE] Scheduled recording interrupted. Test settings RAM-only. Type resume or choose Resume measurement when finished.\n");diagnostic.help();diagnostic.showStatus();publishDiagnostic();publish();
}
void leaveDiagnostic(){
  diagnostic.emergencyStop();diagnostic.serialInputEnabled=false;
  ++state.modeRevision;diagnosticActive=false;state.diagnosticActive=false;resumeRequested=false;
  diagnostic.activeBaud=0;normalReader.activeBaud=0;normalReader.options=DiagnosticEngine::DebugOptions{};startBus();
  haveSample=false;energyGate.reset();state.lastContactMs=0;state.ratios=false;state.power=NAN;lastRatio=0;lastPoll=millis();
  diagnostic.logf("[RESUMED] Saved production settings restored. Test readings were never fed into interval records.\n");publishDiagnostic();publish();
}
// USB-console Enterprise provisioning. It stores the SSID, the PEAP login and
// an operator-verified RADIUS leaf SHA-256 together, so the first PEAP attempt
// is already pinned and no inner credential reaches an unverified server.
// Runs in the acquisition task, which owns prefs and ownerNetwork. Input is
// not echoed and the buffer is wiped after each answer and on timeout.
struct SerialEnterprise {uint8_t step=0;uint32_t at=0;NetworkSettings net{};PeerCertificate pin{};char line[130]={};uint8_t used=0;bool afterCR=false;};
SerialEnterprise serialEap;
constexpr uint32_t SERIAL_EAP_TIMEOUT_MS=90000;
const char *const SERIAL_EAP_PROMPTS[]={"SSID","Outer identity (Enter = username)","Username","Password","RADIUS leaf SHA-256 (64 hex)"};
void wipeSerialEnterprise(){
  volatile uint8_t *bytes=reinterpret_cast<volatile uint8_t *>(&serialEap);
  for(size_t i=0;i<sizeof(serialEap);++i)bytes[i]=0;
}
const char *storeSerialEnterprise(const NetworkSettings &n,const PeerCertificate &pin){
  if(!validNetwork(n))return "invalid_network";
  if(!nvsOK)return "network_storage_failed";
  if(!uxQueueSpacesAvailable(networkQueue))return "network_queue_busy";
  char key[16];uint8_t peer[PEER_RECORD_SIZE],verify[PEER_RECORD_SIZE];
  if(!enterprisePeerStorageKey(n.ssid,key))return "enterprise_peer_storage";
  encodePeer(n.ssid,pin,peer);
  if(!verifiedPut(prefs,key,peer,verify,sizeof(peer)))return "enterprise_peer_storage";
  uint8_t bytes[NETWORK_RECORD_SIZE];encodeNetwork(n,bytes);
  if(!networkSettingsBank.save(prefs,"wifi_a","wifi_b",bytes))return "network_storage_failed";
  ownerNetwork=n;retainTransport(static_cast<adaptive::Transport>(transportMode));
  NetworkUpdate update;update.settings=n;update.peer=loadPeer(n);update.stored=true;update.deferred=true;
  if(!update.peer.healthy||!samePeer(update.peer.certificate,pin))return "enterprise_peer_storage";
  return xQueueSend(networkQueue,&update,0)==pdTRUE?"":"network_queue_busy";
}
void finishSerialEnterprise(const char *error){
  if(error[0])Serial.printf("OUTPUT: enterprise=rejected error=%s\n",error);
  else{char hash[65];formatCAHash(serialEap.pin.hash,hash);
    Serial.printf("OUTPUT: enterprise=saved ssid=%s username_length=%u pin_sha256=%s\n",serialEap.net.ssid,unsigned(strlen(serialEap.net.username)),hash);}
  wipeSerialEnterprise();
}
void startSerialEnterprise(){
  wipeSerialEnterprise();
  serialEap.net=ownerNetwork;clearEnterprise(serialEap.net);
  memset(serialEap.net.password,0,sizeof(serialEap.net.password));
  if(serialEap.net.mode==NETWORK_AP)serialEap.net.mode=NETWORK_DUAL;
  serialEap.net.auth=NETWORK_PEAP;serialEap.net.pinServer=true;
  strlcpy(serialEap.pin.commonName,"operator-pinned",sizeof(serialEap.pin.commonName));
  serialEap.step=1;serialEap.at=millis();
  Serial.printf("INPUT: %s\n",SERIAL_EAP_PROMPTS[0]);
}
void serialEnterpriseLine(){
  char *v=serialEap.line;const size_t n=serialEap.used;
  const char *error="";
  switch(serialEap.step){
    case 1: if(!n||n>32)error="invalid_ssid";else strlcpy(serialEap.net.ssid,v,sizeof(serialEap.net.ssid));break;
    case 2: if(n>127)error="invalid_identity";else strlcpy(serialEap.net.identity,v,sizeof(serialEap.net.identity));break;
    case 3: if(!n||n>127)error="invalid_username";else strlcpy(serialEap.net.username,v,sizeof(serialEap.net.username));break;
    case 4: if(!n||n>127)error="invalid_password";else strlcpy(serialEap.net.eapPassword,v,sizeof(serialEap.net.eapPassword));break;
    case 5:{
      if(n!=64){error="invalid_pin";break;}
      auto hex=[](char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;};
      for(unsigned i=0;i<32&&!error[0];++i){
        const int hi=hex(v[2*i]),lo=hex(v[2*i+1]);
        if(hi<0||lo<0)error="invalid_pin";else serialEap.pin.hash[i]=uint8_t(hi<<4|lo);
      }
      if(!error[0]&&!serialEap.pin.present())error="invalid_pin";
      break;
    }
  }
  memset(serialEap.line,0,sizeof(serialEap.line));serialEap.used=0;serialEap.at=millis();
  if(error[0]){finishSerialEnterprise(error);return;}
  if(serialEap.step==5){finishSerialEnterprise(storeSerialEnterprise(serialEap.net,serialEap.pin));return;}
  Serial.printf("INPUT: %s\n",SERIAL_EAP_PROMPTS[serialEap.step++]);
}
bool pollSerialEnterprise(){
  if(!serialEap.step)return false;
  if(millis()-serialEap.at>SERIAL_EAP_TIMEOUT_MS){finishSerialEnterprise("timeout");return true;}
  for(unsigned i=0;i<64&&Serial.available()&&serialEap.step;++i){
    const char ch=char(Serial.read());
    const bool lf=ch=='\n',skip=lf&&serialEap.afterCR;serialEap.afterCR=ch=='\r';
    if(skip)continue;
    if(ch=='\r'||lf)serialEnterpriseLine();
    else if(serialEap.used<sizeof(serialEap.line)-1)serialEap.line[serialEap.used++]=ch;
    else{finishSerialEnterprise("input_too_long");}
  }
  return true;
}
// USB-console website endpoint: URL, then an optional private root PEM ending
// with a line containing only "." (Enter alone keeps the public CA bundle).
// The PEM buffer is borrowed from the heap only while the prompt is open.
struct SerialSite {uint8_t step=0;uint32_t at=0;char url[256]={};char *pem=nullptr;size_t pemUsed=0;char line[256]={};size_t used=0;bool afterCR=false;};
SerialSite serialSite;
void finishSerialSite(const char *error){
  if(error[0])Serial.printf("OUTPUT: website=rejected error=%s\n",error);
  else Serial.printf("OUTPUT: website=saved trust=%s restart_required=1\n",serialSite.pemUsed?"private_ca":"public_bundle");
  free(serialSite.pem);serialSite=SerialSite{};
}
void serialSiteLine(){
  serialSite.line[serialSite.used]=0;serialSite.at=millis();
  if(serialSite.step==1){
    if(!serialSite.used){finishSerialSite("invalid_url");return;}
    strlcpy(serialSite.url,serialSite.line,sizeof(serialSite.url));serialSite.step=2;
    Serial.println("INPUT: Website CA PEM (paste, then a line with only .; Enter alone keeps the public CA bundle)");
  }else if(!serialSite.pemUsed&&!serialSite.used){
    finishSerialSite(iot::storeSiteOverride(serialSite.url,""));return;
  }else if(!strcmp(serialSite.line,".")){
    finishSerialSite(iot::storeSiteOverride(serialSite.url,serialSite.pem));return;
  }else{
    if(serialSite.pemUsed+serialSite.used+1>iot::SITE_CA_MAX){finishSerialSite("website_ca_too_long");return;}
    memcpy(serialSite.pem+serialSite.pemUsed,serialSite.line,serialSite.used);
    serialSite.pemUsed+=serialSite.used;serialSite.pem[serialSite.pemUsed++]='\n';serialSite.pem[serialSite.pemUsed]=0;
  }
  serialSite.used=0;
}
void startSerialSite(){
  serialSite=SerialSite{};
  serialSite.pem=static_cast<char*>(calloc(iot::SITE_CA_MAX+1,1));
  if(!serialSite.pem){Serial.println("OUTPUT: website=rejected error=low_memory");return;}
  serialSite.step=1;serialSite.at=millis();
  Serial.println("INPUT: Website URL (https://host[:port]/api/iot-ingest)");
}
bool pollSerialSite(){
  if(!serialSite.step)return false;
  if(millis()-serialSite.at>SERIAL_EAP_TIMEOUT_MS){finishSerialSite("timeout");return true;}
  for(unsigned i=0;i<128&&Serial.available()&&serialSite.step;++i){
    const char ch=char(Serial.read());
    const bool lf=ch=='\n',skip=lf&&serialSite.afterCR;serialSite.afterCR=ch=='\r';
    if(skip)continue;
    if(ch=='\r'||lf)serialSiteLine();
    else if(serialSite.used<sizeof(serialSite.line)-1)serialSite.line[serialSite.used++]=ch;
    else finishSerialSite("input_too_long");
  }
  return true;
}
// USB-console time server: one line, Enter alone removes the stored server.
struct SerialTimeServer {bool open=false;uint32_t at=0;char line[ntp_server::NAME_BYTES+2]={};size_t used=0;};
SerialTimeServer serialTime;
void finishSerialTimeServer(const char *error){
  if(error[0])Serial.printf("OUTPUT: time_server=rejected error=%s\n",error);
  else Serial.printf("OUTPUT: time_server=%s restart_required=1\n",serialTime.used?"saved":"cleared");
  serialTime=SerialTimeServer{};
}
void startSerialTimeServer(){
  serialTime=SerialTimeServer{};serialTime.open=true;serialTime.at=millis();
  Serial.println("INPUT: Time server (host name or IPv4 address; Enter alone removes it)");
}
bool pollSerialTimeServer(){
  if(!serialTime.open)return false;
  if(millis()-serialTime.at>SERIAL_EAP_TIMEOUT_MS){finishSerialTimeServer("timeout");return true;}
  for(unsigned i=0;i<128&&Serial.available()&&serialTime.open;++i){
    const char ch=char(Serial.read());
    if(ch=='\r'||ch=='\n'){
      finishSerialTimeServer(strlen(serialTime.line)!=serialTime.used?"time_server_invalid":
                             nvsOK?ntp_server::save(prefs,serialTime.line):"time_server_storage_failed");
    }else if(serialTime.used<sizeof(serialTime.line)-1)serialTime.line[serialTime.used++]=ch;
    else finishSerialTimeServer("time_server_too_long");
  }
  return true;
}
char serialControl[24]={};uint8_t serialControlUsed=0;
void pollDebugEntry(){
  if(diagnosticActive||entryRequested)return;
  if(pollSerialEnterprise()||pollSerialSite()||pollSerialTimeServer())return;
  for(unsigned i=0;i<32&&Serial.available();++i){char ch=char(Serial.read());if(ch=='\r')continue;
    if(ch=='\n'){serialControl[serialControlUsed]=0;if(!strcmp(serialControl,"debug")){
        if(powerReader(state)){entryRequested=true;serialControlUsed=0;break;}
        Serial.println("Select Power meter before entering UART maintenance.");
      }else if(!strcmp(serialControl,"wifi-scan-midea"))wifiBenchRequested.store(true);
      else if(!strcmp(serialControl,"wifi-scan-ssid")){wifiBenchSaved.store(true);wifiBenchRequested.store(true);}
      else if(!strcmp(serialControl,"wifi-enterprise")){serialControlUsed=0;startSerialEnterprise();break;}
      else if(!strcmp(serialControl,"website-endpoint")){serialControlUsed=0;startSerialSite();break;}
      else if(!strcmp(serialControl,"time-server")){serialControlUsed=0;startSerialTimeServer();break;}
      else if(!strcmp(serialControl,"website-probe")){iot::requestProbe();Serial.println("OUTPUT: website_probe=queued");}
      else if(!strcmp(serialControl,"website-endpoint-clear"))
        Serial.printf("OUTPUT: website=%s restart_required=1\n",iot::clearSiteOverride()?"cleared":"clear_failed");
      else if(serialControlUsed)Serial.println("Main firmware: type debug + Enter to enter diagnostics. Web: Meter setup / Diagnostic console.");serialControlUsed=0;}
    else if(serialControlUsed<sizeof(serialControl)-1)serialControl[serialControlUsed++]=ch;
  }
}

// Runs only at core-1 transaction boundaries, never from the UART service hook.
// 202 acknowledges admission; each completion/rejection is visible in status.
void completeCommand(const Command &cmd,const char *error=""){
  if(cmd.type==SET_NETWORK&&cmd.caToken)takeNetworkCA(); // drop an unused certificate
  if(!cmd.id)return; // Physical buttons do not have an HTTP acknowledgement.
  state.completedCommand=cmd.id;
  if(*error){state.rejectedCommand=cmd.id;strlcpy(state.commandError,error,sizeof(state.commandError));}
  CommandResult &result=state.commandResults[state.commandResultNext];
  result.id=cmd.id;strlcpy(result.error,error,sizeof(result.error));
  state.commandResultNext=(state.commandResultNext+1)%COMMAND_RESULTS;publish();
}
void resetMeterMeasurements(){
  state.lastEnergyUTC=0;lastGood=0;
  haveSample=false;energyGate.reset();state.lastContactMs=0;state.lastMeterMs=0;state.lastCurrentMs=0;state.ratios=false;state.energy=0;state.meterEnergy=NAN;state.currentA=NAN;state.voltageA=NAN;state.frequency=NAN;state.power=NAN;state.powerFactor=NAN;state.reactiveEnergy=NAN;state.readingQuality=ReadingQuality{};state.ratio=0;
  ct=ptNum=ptDen=0;lastRatio=lastPoll=lastRatioTry=0;lastContactTry=millis()-3000;normalReader.activeBaud=0;
}
bool saveMeterSource(const flow_meter::Settings &settings){
  if(!flow_meter::valid(settings)||!nvsOK)return false;
  const bool switched=!state.sourceReady||state.source.source!=settings.source;
  const bool changed=!flow_meter::equal(state.source,settings);
  if(!switched&&!changed&&sourceBank.present&&!sourceBank.degraded)return true;
  const bool linkChanged=flowReader(state)&&(state.source.slave!=settings.slave||state.source.baud!=settings.baud);
  const bool alarmsChanged=!flow_meter::sameAlarms(state.source.alarms,settings.alarms);
  uint8_t bytes[flow_meter::SETTINGS_BYTES];flow_meter::encode(settings,bytes);
  if(!sourceBank.save(prefs,flow_meter::SETTINGS_A,flow_meter::SETTINGS_B,bytes))return false;
  if(settings.rollover!=state.source.rollover)state.gasHistory.end=0;
  state.source=settings;state.sourceReady=true;
  legacySourceDegraded=false;
  if(switched||linkChanged){
    ++state.modeRevision;
    interruptRecording();resetMeterMeasurements();state.gas=flow_meter::Live{};
    entryRequested=resumeRequested=false;serialControlUsed=0;
    scanner.reset();state.modbusStatus=0xE2;
    setError("Waiting for a response","waiting_for_meter");
    startBus();
  }
  if(switched||linkChanged||alarmsChanged){
    gasAlarmTracker=flow_meter::Alarms{};
    if(flowReader(state))updateGasAlarms(nullptr,false);
    else publishGasAlarms();
  }
  return true;
}
bool applyMeterSettings(const Settings &settings,uint16_t id,bool clearScan){
  uint8_t bytes[METER_CONFIG_BYTES];encodeMeterConfig(settings,id,bytes);
  if(!nvsOK||!meterSettingsBank.save(prefs,"config_a","config_b",bytes))return false;
  configOK=true;configMissing=false;
  ++state.modeRevision;interruptRecording();state.config=settings;selectedMeterId=id;resetMeterMeasurements();if(clearScan)scanner.reset();
  state.scanAddress=profiles::get(settings.profile).probe.address;state.scanWords=profiles::get(settings.profile).probe.words;
  saveCheckpoint(true);startBus();publishDiagnostic();return true;
}
// Save/remove copies the inventory. Keep that frame out of select and discovery,
// which can both nest checkpoint archive promotion.
__attribute__((noinline)) const char *updateMeterRegistry(const MeterLabRequest &request){
  const auto &discovery=normalReader.discovery;
  const auto &registry=meterRegistry.registry;
  MeterRegistry next=registry;
  if(request.operation==LAB_REMOVE){
    if(request.meterId==selectedMeterId)return "Change the active connection before removing this saved meter";
    bool found=false;for(unsigned i=0;i<next.count;++i)if(next.entries[i].id==request.meterId){for(unsigned j=i+1;j<next.count;++j)next.entries[j-1]=next.entries[j];--next.count;found=true;break;}
    if(!found)return "Saved meter no longer exists";
  }else if(request.operation==LAB_SAVE){
    if(request.run!=discovery.run||request.index>=discovery.count)return "Discovery result changed. Refresh and choose the finding again";
    const auto &observed=discovery.found[request.index];
    for(unsigned i=0;i<registry.count;++i){const auto &old=registry.entries[i];if(old.evidence.run==observed.run&&old.evidence.boot==observed.boot&&old.evidence.link.slave==observed.link.slave&&old.evidence.link.baud==observed.link.baud&&old.evidence.link.parity==observed.link.parity&&old.evidence.link.stops==observed.link.stops&&old.profile==request.profile&&old.verified==request.verified&&!strcmp(old.name,request.name)&&!strcmp(old.model,request.model)&&!strcmp(old.notes,request.notes))return "";}
    if(next.count>=SAVED_METER_LIMIT||!next.nextId)return "Saved meter storage is full. Export records before removing an inactive entry";
    auto &saved=next.entries[next.count];saved=SavedMeter{};saved.id=next.nextId;saved.profile=request.profile;saved.verified=request.verified;saved.evidence=discovery.found[request.index];
    strcpy(saved.name,request.name);strcpy(saved.model,request.model);strcpy(saved.notes,request.notes);
    if(!validSavedMeter(saved))return "Saved meter name, profile or evidence is invalid";
    ++next.nextId;++next.count;
  }else return "Unsupported meter operation";
  if(!meterRegistry.commit(prefs,next))return "Meter registry save failed. Previous verified bank retained";
  return "";
}
const char *processMeterLab(const MeterLabRequest &request,uint32_t commandId){
  auto &discovery=normalReader.discovery;auto &registry=meterRegistry.registry;
  if(request.operation==LAB_START){
    DiscoveryConfig config=request.config;config.preferred.baud=state.config.baud;config.preferred.parity=state.config.parity;config.preferred.slave=state.config.slave;config.direction=state.config.direction;
    if(!discovery.begin(config,commandId,millis(),uartHistory.boot))return "Invalid discovery plan";
    ++state.modeRevision;meterLabActive=true;interruptRecording();saveCheckpoint(true);resetMeterMeasurements();normalReader.abortRequested=false;normalReader.options.manualDirection=config.direction==DIRECTION_MANUAL;
    meterLabError[0]=0;setError("Generic discovery running. Recording paused","discovery_running");return "";
  }
  if(request.operation==LAB_SELECT){
    const auto *saved=registry.find(request.meterId);Settings settings;
    if(!saved||!canActivateSaved(*saved,settings))return "Select a verified supported profile with one stop bit";
    return applyMeterSettings(settings,saved->id,true)?"":"Saved meter settings could not be verified in flash";
  }
  return updateMeterRegistry(request);
}
constexpr uint32_t ACQUISITION_STACK=13312; // Stack audit: gas hourly promotion needs 11.5 KiB plus 1 KiB reserve.
// One Serial line a minute with the smallest stack margin each task has seen,
// so a shrinking margin shows up before a stack canary panic.
void logStackMargins(uint32_t now){
  static uint32_t last=0;
  if(uint32_t(now-last)<60000)return;
  last=now;
  const auto free=[](TaskHandle_t t){return t?unsigned(uxTaskGetStackHighWaterMark(t)):0u;};
  Serial.printf("[Stack] min free bytes: loopTask=%u acquisition=%u/%lu uplink=%u adaptive=%u heap_min=%u\n",
                free(xTaskGetCurrentTaskHandle()),free(acquisitionTask),(unsigned long)ACQUISITION_STACK,
                free(iot::uplinkTaskHandle()),free(adaptive::adaptiveTaskHandle()),unsigned(heap::lifetimeMinimum()));
  size_t nvsFree=0;const bool nvsReadable=StationNvs::healthy(nvsFree)&&!StationNvs::unread();
  if(!nvsReadable||nvsFree<NVS_LOW_ENTRIES)
    Serial.printf("[NVS] WARNING: %s, free entries=%u. New settings may be refused\n",
      nvsReadable?"settings memory nearly full":"stored settings cannot be read",unsigned(nvsFree));
  // Website (HTTPS) path in the same minute: phase, last error and heartbeat
  // counts, so a bench without dashboard access can see why Wi-Fi delivery stops.
  const iot::Status u=iot::readStatus();
  Serial.printf("[HTTPS] enabled=%d phase=%u http=%d tls=%ld error=%s hb_ok=%lu hb_fail=%lu hb_error=%s accepted_without_trends=%lu "
                "largest_before_post=%lu tls_heap_skips=%lu memory_failures=%lu\n",int(u.enabled),unsigned(u.phase),int(u.httpStatus),(long)u.tlsError,u.error,
                (unsigned long)u.heartbeatAccepted,(unsigned long)u.heartbeatFailures,u.heartbeatError,
                (unsigned long)u.accepted,(unsigned long)u.internalLargestBeforePost,(unsigned long)u.tlsHeapSkips,(unsigned long)u.memoryFailures);
  // Delivery state per stream. Retry times are seconds from now, 0 when due.
  const uint64_t uptime=uint64_t(esp_timer_get_time()/1000);
  const auto wait=[uptime](uint64_t at){return (unsigned long)(at>uptime?(at-uptime+999)/1000:0);};
  Serial.printf("[Upload] trend sent=%lu queued=%lu oldest=%lu dropped=%lu held=%d http=%ld transport=0x%lx tls=%ld | "
                "ack day=%lu slot=%u waiting=%d refused=%d bad_days=%lu live_refused=%lu set_aside=%u | "
                "retry_s heartbeat=%lu readings=%lu live=%lu trend=%lu all=%lu | rssi=%d\n",
                (unsigned long)u.trendSent,(unsigned long)u.trendQueued,(unsigned long)u.trendBacklogOldestUTC,
                (unsigned long)(u.trendDropped+u.trendBacklogDropped),int(u.trendHeld),(long)u.trendHttp,
                (unsigned long)u.trendTransportError,(long)u.trendTlsError,
                (unsigned long)u.lastAckDay,unsigned(u.lastAckSlot),int(u.durableWaiting),int(u.readingsBlocked),
                (unsigned long)u.unreadableDays,(unsigned long)u.liveRejected,unsigned(u.recordsSetAside),
                wait(u.heartbeatRetryAtMs),wait(u.readingRetryAtMs),wait(u.liveRetryAtMs),wait(u.trendRetryAtMs),wait(u.localRetryAtMs),
                stationReady()?int(WiFi.RSSI()):0);
}
// Boot-only: decode the stored Wi-Fi record and hand it to core 0. A separate
// non-inlined function, so its 2-3 KB of settings, peer data and temporaries
// never stay on the acquisition task's stack for the rest of its life.
__attribute__((noinline)) void publishBootNetwork(){
  NetworkUpdate networkBoot;networkBoot.stored=nvsOK;
  if(nvsOK){
    const bool bankOK=networkSettingsBank.load(prefs,"wifi_a","wifi_b",[](const uint8_t *bytes,size_t size){NetworkSettings parsed;return decodeNetwork(bytes,size,parsed);});
    if(networkSettingsBank.present){networkBoot.stored=bankOK&&networkSettingsBank.bank>=0&&decodeNetwork(networkSettingsBank.payload(),NETWORK_RECORD_SIZE,networkBoot.settings);}
    else if(prefs.isKey("wifi")){
      uint8_t bytes[NETWORK_RECORD_SIZE]={};size_t size=prefs.getBytesLength("wifi");
      networkBoot.stored=(size==104||size==108||size==sizeof(bytes))&&prefs.getBytes("wifi",bytes,size)==size&&decodeNetwork(bytes,size,networkBoot.settings);
      if(networkBoot.stored){encodeNetwork(networkBoot.settings,bytes);networkBoot.stored=networkSettingsBank.save(prefs,"wifi_a","wifi_b",bytes);}
    }
  }
  // Invalid settings must not apply a partially decoded client profile.
  if(!networkBoot.stored)networkBoot.settings=NetworkSettings{};
  ownerNetwork=networkBoot.settings;
  networkBoot.peer=loadPeer(ownerNetwork);
  xQueueSend(networkQueue,&networkBoot,pdMS_TO_TICKS(100));
}
// The reply and the capture day are large and only the acquisition task uses
// them: keep them off its 12 KB stack (measured margin was 1.1 KB).
void answerLoRaArchive(const LoRaArchiveQuery &query){
  static LoRaArchiveReply reply;
  static CaptureDay requested;
  reply.day=0;reply.found=false;reply.request=query.request;reply.session=query.session;
  memset(reply.bytes,0,sizeof(reply.bytes));
  const uint32_t requestedDay=query.day?query.day:captureLog.day.number;
  if(requestedDay==captureLog.day.number&&(captureNVSOK||captureFSOK)){requested=captureLog.day;reply.found=true;}
  else if(requestedDay==capturePending.number&&capturePending.number){requested=capturePending;reply.found=true;}
  else reply.found=readCaptureFile(requestedDay,requested);
  if(reply.found){reply.day=requested.number;encodeCaptureDay(requested,reply.bytes);}
  replyLoRaArchive(reply);
}
// Core 1 alone updates the RTC preference and backoff. Core 0 executes the restart.
void serviceTransport(){
  static uint64_t lastCheck=0;
  const uint64_t now=monotonicMs();
  if(transportRestartPending.load(std::memory_order_relaxed)||now-lastCheck<5000)return;
  lastCheck=now;
  const auto &a=state.adaptive;
  if(!iot::websiteHeaderPresent()||!a.credentialStored||
     a.bootStack!=adaptive::STACK_ADAPTIVE||a.storedStack!=adaptive::STACK_ADAPTIVE)return;
  using adaptive::Transport;
  using adaptive::TransportSwitch;
  // The restart that changes the path waits for a close capture and for hours
  // that exist only in RAM. The decision is made again every five seconds.
  static uint64_t heldSince=0,lastRequest=0;
  const auto change=[now](Transport turn,Transport next,const char *reason){
    if(!heldSince||now-lastRequest>15000){
      heldSince=now; // a new request, not the continuation of an old one
      Serial.printf("[Transport] change requested: %s\n",reason);
    }
    lastRequest=now;
    if(flow_meter::restartHeld(flowReader(state),state.utc,!gasHours.empty(),now-heldSince))return;
    heldSince=0;
    switchTransport(turn,next,reason);
  };
  const auto recordSuccess=[](){
    transportSucceeded=true;
    transportBackoff={};
  };
  if(a.active){
    const auto link=adaptive::readAdaptiveView();
    if(link.startupFailed)return;
    const auto &pending=adaptiveSender.pending;
    const bool waiting=adaptiveDurable.length||
        (pending.active&&pending.kind==adaptive::KIND_DURABLE&&!pending.saving);
    const uint64_t since=adaptiveDurable.sinceMs;
    if(adaptive::loraTurnSuccess(now,link.lastBeaconMs,waiting,since))recordSuccess();
    const auto action=adaptive::leaveLoRa(now,link.lastBeaconMs,waiting,since,
                                          transportWifiCapable(),adaptive::transportFailureWindow(transportBackoff));
    switch(action){
      case TransportSwitch::BeaconMissing: change(Transport::LoRa,Transport::Https,"no Gateway Beacon within the failure window");break;
      case TransportSwitch::DurableWaiting: change(Transport::LoRa,Transport::Https,"durable record waiting for Gateway acceptance");break;
      case TransportSwitch::WifiTrial: change(Transport::LoRa,Transport::Https,"60 min LoRa turn complete");break;
      default: break;
    }
  }else if(a.wifiTurn||transportStartupFallback){
    const auto u=iot::readStatus();
    if(u.lastTransportSuccessMs)recordSuccess();
    if(transportStartupFallback)return; // HTTPS remains available until the next restart.
    const auto action=adaptive::leaveWifi(now,u.lastTransportSuccessMs,true,u.durableWaiting,
                                          u.durableSinceMs,adaptive::transportFailureWindow(transportBackoff));
    if(action==TransportSwitch::WifiUnhealthy)
      change(Transport::Https,Transport::LoRa,"no healthy website heartbeat within the failure window");
    else if(action==TransportSwitch::DurableWaiting)
      change(Transport::Https,Transport::LoRa,"durable record waiting for website acceptance");
  }
}
void processCommands(){
  // Only the acquisition task consumes the queue. Command is several KB, so it
  // lives here instead of on that task's 12 KB stack.
  static Command cmd;
  for(uint8_t handled=0;handled<COMMAND_QUEUE_DEPTH&&xQueueReceive(commandQueue,&cmd,0)==pdTRUE;++handled){
    esp_task_wdt_reset();
    if(needsPowerReader(cmd.type)&&!powerReader(state)){completeCommand(cmd,"power_reader_required");continue;}
    if(!commandContextValid(cmd.type,cmd.modeRevision,state.modeRevision,cmd.queuedAt,millis(),diagnosticActive,scanner.running()||meterLabActive,scanner.progress.phase==SCAN_FOUND)){
      completeCommand(cmd,"Device mode changed or command expired. Refresh status and retry");continue;
    }
    const char *error="";
    switch(cmd.type){
      case SET_METER_SOURCE:
        if(!saveMeterSource(cmd.source))error="meter_source_storage_failed";
        break;
      case METER_LAB:error=processMeterLab(cmd.lab,cmd.id);strlcpy(meterLabError,error,sizeof(meterLabError));break;
      case RETRY_STORAGE:{
        // Probe on the core-1 owner only. Never format or mutate an archive.
        // On success, release the mount and require a normal reboot, so startup
        // can reconcile the complete NVS/FS history before enabling uploads.
        if(fsOK){error="storage_already_mounted";break;}
        if(!storagePartition()){
          error="storage_partition_missing";break;
        }
        if(storageMaintenanceWindow(state)){
          error="storage_retry_checkpoint_window";break;
        }
        if(xSemaphoreTake(fsMutex,pdMS_TO_TICKS(250))!=pdTRUE){
          error="storage_retry_busy";break;
        }
        LittleFS.end();
        const bool mounted=LittleFS.begin(false);
        if(mounted)LittleFS.end();
        xSemaphoreGive(fsMutex);
        ++state.storageRetryAttempts;
        state.storageRetrySucceeded=mounted;
        strlcpy(state.storageRetryResult,mounted?"probe_ok_reboot_required":storage::MOUNT_PROBE_FAILED,
                sizeof(state.storageRetryResult));
        Serial.printf("[Storage] Non-destructive mount probe=%s attempt=%lu. %s\n",
          mounted?"OK":"FAILED",(unsigned long)state.storageRetryAttempts,
          mounted?"Restart normally to recover archives and IoT.":"No data erased; inspect partition and backups.");
        if(!mounted)error="storage_retry_failed";
        break;
      }
      case FORMAT_STORAGE:{
        // Owner requirement 2026-12-02: a station without reachable buttons must be
        // recoverable from the dashboard. Only an unmounted, present partition is
        // formatted, outside the capture window, after a typed confirmation. NVS
        // (settings, current-day captures, credentials) is not touched.
        if(fsOK){error="storage_already_mounted";break;}
        const esp_partition_t *partition=storagePartition();
        if(!partition){error="storage_partition_missing";break;}
        if(!storage::formatEligible(state.storageRetryResult,storageNoSuperblock)){error="storage_probe_required";break;}
        if(storageMaintenanceWindow(state)){error="storage_retry_checkpoint_window";break;}
        if(xSemaphoreTake(fsMutex,pdMS_TO_TICKS(250))!=pdTRUE){error="storage_retry_busy";break;}
        state.storageFormatting=true;
        xQueueOverwrite(snapshotQueue,&state);
        LittleFS.end();
        bool formatted=false;
        {
          const StorageFormatWatchdog watchdog;
          if(watchdog.suspended)formatted=formatStoragePartition(partition);
          else Serial.println("[Storage] Could not suspend the acquisition watchdog for formatting");
        }
        const bool mounted=formatted&&LittleFS.begin(false);
        if(mounted)LittleFS.end();
        xSemaphoreGive(fsMutex);
        state.storageFormatting=false;
        ++state.storageRetryAttempts;
        state.storageRetrySucceeded=mounted;
        strlcpy(state.storageRetryResult,mounted?"formatted_reboot_required":"format_failed",sizeof(state.storageRetryResult));
        Serial.printf("[Storage] Dashboard format=%s mount=%s. Restart to recover archives and IoT.\n",formatted?"OK":"FAILED",mounted?"OK":"FAILED");
        if(!mounted)error="storage_format_failed";
        break;
      }
      case TOGGLE_MUTE:muted=!muted;break;
      case START_TRACE:
        if(!uartHistory.beginTrace())error="A raw capture is already running";break;
      case STOP_TRACE:uartHistory.stopTrace();break;
      case SET_LED:{
        if(!validLed(cmd.led)){error="Invalid or unavailable LED configuration";break;}
        state.led=cmd.led;uint8_t bytes[LED_RECORD_SIZE];encodeLed(state.led,bytes);
        uint8_t verify[LED_RECORD_SIZE];state.ledStored=nvsOK&&verifiedPut(prefs,"led",bytes,verify,sizeof(bytes));state.ledStorageOK=state.ledStored;
        if(!state.ledStored)error="LED changed in RAM. Saving settings failed";break;
      }
      case SET_DISPLAY:{
        DisplaySettings display=cmd.display;
        if(!cmd.startupSoundSupplied)display.startupSound=state.display.startupSound;
        if(!validDisplay(display)){error="invalid_display";break;}
        uint8_t bytes[DISPLAY_RECORD_SIZE];encodeDisplay(display,bytes);
        uint8_t verify[DISPLAY_RECORD_SIZE];if(!nvsOK||!verifiedPut(prefs,"display",bytes,verify,sizeof(bytes))){error="display_storage_failed";break;}
        state.display=display;state.displayStored=true;state.displayStorageOK=true;break;
      }
      case SET_LORA:{
        if(state.adaptive.bootStack==adaptive::STACK_ADAPTIVE){error="lora_adaptive_active";break;}
        if(cmd.radioRevision!=radioSettingsStore.generation){error="lora_settings_changed";break;}
        if(!valid(cmd.radio)){error="invalid_lora";break;}
        if(!canQueueLoRaSettings()){error="lora_queue_busy";break;}
        if(!nvsOK||!radioSettingsStore.save(prefs,cmd.radio)){error="lora_storage_failed";break;}
        if(!updateLoRaSettings(effectiveV1(cmd.radio),true,radioSettingsStore.generation))error="lora_queue_busy";
        break;
      }
      case SET_LORA_STACK:{
        if(!adaptive::validStack(cmd.stack)){error="invalid_lora_stack";break;}
        if(cmd.stack.stack==adaptive::STACK_ADAPTIVE&&!state.adaptive.credentialStored){error="adaptive_credential_required";break;}
        if(!nvsOK||!loraStackStore.save(prefs,cmd.stack)){error="lora_stack_storage_failed";break;}
        publishAdaptiveStatus();break;
      }
      case SET_ADAPTIVE_CREDENTIAL:{
        if(const char *failed=storeAdaptiveCredential(cmd.adaptiveDevice,cmd.adaptiveRecord))error=failed;
        memset(cmd.adaptiveRecord,0,sizeof(cmd.adaptiveRecord));
        publishAdaptiveStatus();break;
      }
      case ERASE_ADAPTIVE_CREDENTIAL:{
        if(const char *failed=eraseAdaptiveCredential())error=failed;
        publishAdaptiveStatus();break;
      }
      case SET_NETWORK:{
        std::unique_ptr<NetworkCAInput> caHolder;
        if(cmd.caToken){
          caHolder=takeNetworkCA();
          if(!caHolder||caHolder->token!=cmd.caToken){error="enterprise_ca_queue_failed";break;}
        }
        if(!validNetwork(cmd.network)){error="invalid_network";break;}
        if(cmd.network.mode!=NETWORK_AP&&cmd.network.auth==NETWORK_PEAP&&hasCustomNetworkCA(cmd.network)){
          // 4 KB certificate buffer, borrowed from the heap only for this rare command.
          if(!caHolder)caHolder.reset(new (std::nothrow) NetworkCAInput());
          if(!caHolder){error="low_memory";break;}
          NetworkCAInput &caInput=*caHolder;
          bool ready=false;
          if(xSemaphoreTake(fsMutex,pdMS_TO_TICKS(250))==pdTRUE){
            if(cmd.caToken)ready=fsOK&&storeNetworkCA(LittleFS,caInput.pem,cmd.network.caHash);
            else ready=fsOK;
            if(ready)ready=loadNetworkCA(LittleFS,cmd.network.caHash,caInput.pem);
            xSemaphoreGive(fsMutex);
          }
          memset(&caInput,0,sizeof(caInput));if(!ready){error="enterprise_ca_storage_failed";break;}
        }
        if(!uxQueueSpacesAvailable(networkQueue)){error="network_queue_busy";break;}
        uint8_t bytes[NETWORK_RECORD_SIZE];encodeNetwork(cmd.network,bytes);
        if(!nvsOK||!networkSettingsBank.save(prefs,"wifi_a","wifi_b",bytes)){error="network_storage_failed";break;}
        ownerNetwork=cmd.network;
        retainTransport(static_cast<adaptive::Transport>(transportMode));
        NetworkUpdate update;update.settings=cmd.network;update.peer=loadPeer(cmd.network);update.stored=true;update.deferred=true;
        if(xQueueSend(networkQueue,&update,0)!=pdTRUE)error="network_queue_busy";
        break;
      }
      case SET_TIME:{
        uint32_t effectiveUTC=0;
        const ClockGuardResult result=resolveQueuedClockTime(
          cmd.epoch,cmd.queuedAt,millis(),LOCAL_OFFSET,retainedDay(),effectiveUTC);
        const bool repairing=result==CLOCK_BACKWARD_DAY;
        if(repairing){
          if(!nvsOK||!fsOK){
            error="rtc_recovery_requires_healthy_storage";break;
          }
          const iot::Status cloud=iot::readStatus();
          if(!iot::rtcRepairAckSafe(cloud.enabled,cloud.cursorVerified)){
            // The last confirmed day is unknown while a position file cannot
            // be read. The operator can retry when the search has an answer.
            error="rtc_recovery_ack_cursor_unverified";break;
          }
          if(!clockRecoveryAllowed(cmd.epoch,LOCAL_OFFSET,tracker.day,
                                   captureLog.day,capturePending,cloud.lastAckDay)){
            error="rtc_recovery_protected_readings";break;
          }
          if(resolveQueuedClockTime(cmd.epoch,cmd.queuedAt,millis(),
                                    LOCAL_OFFSET,0,effectiveUTC)!=CLOCK_ACCEPTED){
            error="rtc_recovery_request_expired";break;
          }
          const uint32_t wantedDay=(uint64_t(effectiveUTC)+LOCAL_OFFSET)/86400;
          static CaptureDay targetCapture{};
          bool existing=false;
          const char *issue=readClockRecoveryTarget(wantedDay,targetCapture,existing);
          if(issue){error=issue;break;}
          // This target is read again after hardware verification; no data is
          // overwritten while it could still be the only valid archived copy.
          issue=quarantineEmptyFutureCaptures(wantedDay);
          if(issue){error=issue;break;}
        }else if(result!=CLOCK_ACCEPTED){
          error="RTC request expired or precedes retained records. Sync again";break;
        }
        Serial.printf("[RTC] sync start utc=%lu repair=%u stack_min=%lu\n",
          (unsigned long)effectiveUTC,unsigned(repairing),
          (unsigned long)uxTaskGetStackHighWaterMark(nullptr));
        // Do not change stored dates until DS3231 write AND readback succeed.
        if(!rtcWrite(effectiveUTC)){
          error="RTC write or verification failed";setError(error,"rtc_write_failed");
          Serial.println("[RTC] Hardware verification failed; active NVS kept.");
          break;
        }
        interruptRecording();clockKnown=false;energyGate.reset();state.lastEnergyUTC=0;++state.clockRevision;
        if(repairing){
          const uint32_t wantedDay=(uint64_t(effectiveUTC)+LOCAL_OFFSET)/86400;
          const char *issue=quarantineTargetLegacyDay(wantedDay);
          if(issue){
            error=issue;
            setError(error,"rtc_recovery_archive_safety");
            break;
          }
          // Preserve a valid 2026 current day rather than blanking real kWh.
          if(tracker.day.number>wantedDay)tracker.newDay(wantedDay);
          if(captureLog.day.number>wantedDay){
            static CaptureDay targetCapture{};
            bool existing=false;
            issue=readClockRecoveryTarget(wantedDay,targetCapture,existing);
            if(issue){
              error=issue;
              setError(error,"rtc_recovery_archive_safety");
              break;
            }
            if(existing)captureLog.restore(targetCapture);
            else captureLog.newDay(wantedDay);
          }
          captureNVSDate=0;captureFSDate=0;blockedCaptureDay=0;
          state.rtcRetainedDay=wantedDay;
          Serial.printf("[RTC] future empty day repaired; new day=%lu.\n",
                        (unsigned long)wantedDay);
        }
        esp_task_wdt_reset();saveCheckpoint(true);
        if(repairing&&(!checkpointOK||!archiveOK||!captureNVSOK||!captureFSOK)){
          error="rtc_recovery_persistence_failed";
          setError(error,"rtc_recovery_persistence_failed");
        }
        Serial.printf("[RTC] sync complete result=%s stack_min=%lu\n",
          *error?error:"ok",(unsigned long)uxTaskGetStackHighWaterMark(nullptr));
        break;
      }
      case START_SCAN:
        if(!scanner.begin(cmd.first,cmd.last,state.config,millis(),cmd.currentOnly)){error="Invalid scan request";break;}
        ++state.modeRevision;state.scanAddress=cmd.address;state.scanWords=cmd.words;state.scanException=false;
        interruptRecording();saveCheckpoint(true);energyGate.reset();haveSample=false;state.ratios=false;state.power=NAN;
        setError("Scan running. Recording paused","scanning");break;
      case CANCEL_SCAN:
        if(scanner.cancel(millis()))restoreAfterScan();else error="Scan already finished";break;
      case APPLY_SCAN:
      case SET_CONFIG:{
        Settings settings=cmd.type==APPLY_SCAN?scanner.progress.result:cmd.config;
        if(!validSettings(settings)){error="Invalid serial configuration";break;}
        if(!applyMeterSettings(settings,0,cmd.type==SET_CONFIG))error="Meter settings could not be verified in flash";
        break;
      }
      default:error="Unsupported command";break;
    }
    completeCommand(cmd,error);publish();
  }
}

// The Wi-Fi library loads up to 143 entries from here that another program on this
// board stored. This firmware makes it use RAM and holds the settings in its own banks,
// and a new board starts without them, so also an older image does not need them.
constexpr char SDK_WIFI_NAMESPACE[]="nvs.net80211";
constexpr size_t SDK_WIFI_OWN_ENTRIES=8; // what the library may write itself at a start
bool sdkWifiLeftovers(bool erase){
  nvs_handle_t handle=0;size_t used=0;
  if(nvs_open(SDK_WIFI_NAMESPACE,erase?NVS_READWRITE:NVS_READONLY,&handle)!=ESP_OK)return false;
  bool left=nvs_get_used_entry_count(handle,&used)==ESP_OK&&used>SDK_WIFI_OWN_ENTRIES;
  if(left&&erase&&nvs_erase_all(handle)==ESP_OK&&nvs_commit(handle)==ESP_OK){
    left=false;Serial.printf("[NVS] removed %u entries of the Wi-Fi library\n",unsigned(used));
  }
  nvs_close(handle);return left;
}
// Reads every stored record of the firmware once, before a setting is used.
__attribute__((noinline)) void checkStoredSettings(){
  nvsOK=prefs.begin("fort",false);
  size_t available=0;
  if(!nvsOK||!StationNvs::healthy(available)){StationNvs::unread()=true;return;}
  unsigned records=0;
  nvs_iterator_t item=nullptr;
  esp_err_t found=nvs_entry_find("nvs",nullptr,NVS_TYPE_BLOB,&item);
  while(found==ESP_OK){
    nvs_entry_info_t info;nvs_entry_info(item,&info);
    if(strcmp(info.namespace_name,"phy")&&strcmp(info.namespace_name,SDK_WIFI_NAMESPACE)){
      StationNvs store;
      if(store.begin(info.namespace_name,true)){
        const size_t size=store.getBytesLength(info.key);
        std::unique_ptr<uint8_t[]> bytes(new (std::nothrow) uint8_t[size?size:1]);
        if(!bytes)StationNvs::unread()=true;
        else if(size)store.getBytes(info.key,bytes.get(),size);
        ++records;
      }
    }
    esp_task_wdt_reset();
    found=nvs_entry_next(&item);
  }
  nvs_release_iterator(item);
  if(found!=ESP_ERR_NVS_NOT_FOUND||!StationNvs::healthy(available))StationNvs::unread()=true;
  nvs_stats_t stats{};nvs_get_stats(nullptr,&stats);
  Serial.printf("[NVS] records=%u entries used=%u free=%u %s\n",records,unsigned(stats.used_entries),unsigned(available),
    StationNvs::unread()?"SOME CANNOT BE READ":available<NVS_LOW_ENTRIES?"WARNING: nearly full":"ok");
}
// Settings that cannot be read must not look absent or let an older copy win. Only a
// start reads the pages again, so wait, show the fault and start again.
RTC_NOINIT_ATTR uint32_t settingsRetryMagic,settingsRetries;
constexpr uint32_t SETTINGS_RETRY_MAGIC=0x53525431;
void serviceUnreadSettings(){
  static bool reported=false;static uint64_t since=0;
  const uint64_t now=monotonicMs();
  if(!StationNvs::unread()){if(now>3600000)settingsRetries=0;return;}
  if(!reported){
    reported=true;since=now;
    if(esp_reset_reason()!=ESP_RST_SW||settingsRetryMagic!=SETTINGS_RETRY_MAGIC)settingsRetries=0;
    settingsRetryMagic=SETTINGS_RETRY_MAGIC;
    Serial.printf("[NVS] stored settings cannot be read. Nothing is written over them. Restart in %lu s\n",
      (unsigned long)(nvsRetryMs(settingsRetries)/1000));
  }
  const uint64_t waited=now-since;
  if(transportRestartPending.load(std::memory_order_relaxed)||waited<nvsRetryMs(settingsRetries)||
     flow_meter::restartHeld(flowReader(state),state.utc,!gasHours.empty(),waited))return;
  ++settingsRetries;
  transportRestartPending.store(true,std::memory_order_release);
}
__attribute__((noinline)) void waitForSettings(){
  while(StationNvs::unread()){
    setError("Stored settings cannot be read now. Restarting to try again","settings_unreadable");
    serviceUnreadSettings();publish();
    esp_task_wdt_reset();vTaskDelay(pdMS_TO_TICKS(100));
  }
}
__attribute__((noinline)) void removeUnusedSettings(){
  const bool meter=meterSettingsBank.bank>=0&&!meterSettingsBank.degraded;
  const bool wifi=networkSettingsBank.bank>=0&&!networkSettingsBank.degraded;
  const bool source=sourceBank.bank>=0&&!sourceBank.degraded;
  const NvsOldKey keys[]={{"config",meter},{"wifi",wifi},
    {flow_meter::LEGACY_SETTINGS_A,source},{flow_meter::LEGACY_SETTINGS_B,source}};
  const unsigned removed=removeOldKeys(prefs,keys,sdkWifiLeftovers);
  if(removed)Serial.printf("[NVS] removed %u single records of an older version\n",removed);
}
// A frame of its own: inlined, these buffers would lie below the task loop for good.
__attribute__((noinline)) void loadAcquisitionState(){
  configOK=false;Settings config{};
  recordBootHistory();
  const bool meterBankOK=nvsOK&&meterSettingsBank.load(prefs,"config_a","config_b",[](const uint8_t *bytes,size_t size){Settings parsed;uint16_t id=0;return decodeMeterConfig(bytes,size,parsed,id);});
  const bool legacyConfig=nvsOK&&prefs.isKey("config");
  configMissing=!meterSettingsBank.present&&!legacyConfig;
  if(meterBankOK&&meterSettingsBank.bank>=0){
    configOK=decodeMeterConfig(meterSettingsBank.payload(),METER_CONFIG_BYTES,config,selectedMeterId);
  }else if(nvsOK&&!meterSettingsBank.present&&legacyConfig){
    uint8_t bytes[METER_CONFIG_BYTES]={};size_t size=prefs.getBytesLength("config");
    if(size==sizeof(bytes)&&prefs.getBytes("config",bytes,size)==size&&decodeMeterConfig(bytes,size,config,selectedMeterId)){
      encodeMeterConfig(config,selectedMeterId,bytes);
      configOK=meterSettingsBank.save(prefs,"config_a","config_b",bytes);
    }
  }
  if(!configOK)setError(configMissing?"Select the installed meter and save its settings before recording":"Stored configuration invalid. Save verified meter settings to resume",configMissing?"config_required":"config_corrupt");
  meterRegistry.load(prefs,nvsOK);
  bool radioValid=nvsOK&&radioSettingsStore.load(prefs);bool radioStored=radioValid&&radioSettingsStore.bank>=0;
  publishBootNetwork();
  loadAdaptiveBoot(); // decides the single SX1262 owner before the v1 service sees its settings
  if(!startLoRaService(state.adaptive.bootStack==adaptive::STACK_V1,
                       effectiveV1(radioSettingsStore.settings),radioStored,radioSettingsStore.generation))
    Serial.println("[LoRa] optional v1 service unavailable");
  if(selectedMeterId){const auto *saved=meterRegistry.registry.find(selectedMeterId);Settings expected;if(!saved||!canActivateSaved(*saved,expected)||!sameMeterSettings(config,expected)){selectedMeterId=0;configOK=false;}}

  state.displayStorageOK=nvsOK;
  if(nvsOK&&prefs.isKey("display")){
    uint8_t bytes[DISPLAY_RECORD_SIZE]={};
    state.displayStored=prefs.getBytesLength("display")==sizeof(bytes)&&prefs.getBytes("display",bytes,sizeof(bytes))==sizeof(bytes)&&decodeDisplay(bytes,sizeof(bytes),state.display);
    state.displayStorageOK=state.displayStored;
  }
  state.displaySettingsLoaded=true;
  state.config=config;state.scanAddress=profiles::get(config.profile).probe.address;state.scanWords=profiles::get(config.profile).probe.words;state.led=defaultLed();state.ledStorageOK=nvsOK;
  if(nvsOK&&prefs.isKey("led")) {
    uint8_t bytes[LED_RECORD_SIZE]={};
    state.ledStored=prefs.getBytesLength("led")==sizeof(bytes)&&prefs.getBytes("led",bytes,sizeof(bytes))==sizeof(bytes)&&decodeLed(bytes,sizeof(bytes),state.led);
    state.ledStorageOK=state.ledStored;
  }
  if(nvsOK&&prefs.isKey("day")&&prefs.getBytesLength("day")!=sizeof(Checkpoint))checkpointOK=false;
  if(nvsOK&&prefs.isKey("day")&&prefs.getBytesLength("day")==sizeof(Checkpoint)) {
    Checkpoint c{};size_t read=prefs.getBytes("day",&c,sizeof(c));
    if(read==sizeof(c)&&c.magic==0x46524432&&c.crc==crc16(reinterpret_cast<uint8_t*>(&c),offsetof(Checkpoint,crc))&&validLegacyDay(c.day)) {tracker.day=c.day;interruptRecording();}
    else checkpointOK=false;
  }
  loadCaptures();
  if(nvsOK){
    flow_meter::Settings stored;
    const auto saved=flow_meter::loadSavedMode(prefs,sourceBank,stored,legacySourceDegraded);
    const char *card=iot::compiledMeterProfile();
    const auto choice=flow_meter::chooseMode(saved,stored,flow_meter::cardMode(card));
    state.sourceReady=choice.ready;
    if(choice.ready)state.source=choice.settings;
    // The card's choice is not written to NVS: a saved mode stays the operator's.
    if(choice.fromCard)
      Serial.printf("[Meter] no saved meter mode: gas mode for card %s, slave %u, %lu baud. Save the mode in Setup to keep it\n",
        card,unsigned(choice.settings.slave),(unsigned long)choice.settings.baud);
    if(choice.mismatch)
      Serial.printf("[Meter] saved %s mode does not match card %s: choose %s mode in Setup, or install the header of this meter\n",
        choice.settings.source==flow_meter::FLOW?"gas":"power",card,choice.settings.source==flow_meter::FLOW?"power":"gas");
  }
  diagnostic.pinReserved=diagnosticPinReserved;
  normalReader.service=serviceDiagnostic;normalReader.event=uartEvent;diagnostic.service=serviceDiagnostic;diagnostic.event=uartEvent;diagnostic.directionPinReserved=!RS485_AUTO_DIRECTION;diagnostic.onResume=[](){resumeRequested=true;diagnostic.emergencyStop();};
}
// Its own frame: the status copy must not add to the stack of the task.
__attribute__((noinline)) WebsiteTime websiteTime(){
  const auto cloud=iot::readStatus();
  const uint32_t since=lastClockUTC>cloud.lastHeartbeatUTC?lastClockUTC-cloud.lastHeartbeatUTC:0;
  return WebsiteTime(cloud.rawClockSkewKnown&&cloud.clockSkewRevision==state.clockRevision,
                     cloud.rawClockSkewSeconds,uint64_t(since)*1000);
}
void takeNtpAnswer(uint32_t recordedDay){
  NtpSync answer{};
  const uint64_t now=monotonicMs();
  if(xQueuePeek(ntpClockQueue,&answer,0)!=pdTRUE||answer.receivedMs==ntpFilter.last()||now<answer.receivedMs)return;
  if(!ntpFilter.take(answer,now,ClockReference(lastClockUTC,lastClockMs),recordedDay,LOCAL_OFFSET,websiteTime(),state.lastNtp))
    Serial.printf("[NTP] answer UTC=%lu refused, the station knows %lu. A later equal answer or the website decides\n",
                  (unsigned long)answer.utc,(unsigned long)lastClockUTC);
  state.ntpCandidate=ntpFilter.candidate();
  ntpAskAgain=ntpFilter.askAgain();
}
// The DS3231 rules the clock for months, so one answer alone is not written into it.
bool ntpRepairAllowed(){return ntpFilter.confirmed()||websiteTime().confirmsStation();}
void acquisition(void *) {
  startRtcBus();
  esp_task_wdt_add(nullptr);
  checkStoredSettings();waitForSettings();
  loadAcquisitionState();waitForSettings();
  removeUnusedSettings();
  startBus();publishDiagnostic();uint32_t previousCycle=millis();lastRatioTry=0;lastContactTry=millis()-3000;
  heap::bootStage("settings loaded");
  bool rtcRepairAttempted=false;
  while(true) {
    LoRaArchiveQuery query;
    if(!(state.rtc&&captureLog.urgent(state.utc))&&takeLoRaArchiveQuery(query))answerLoRaArchive(query);
    serviceAdaptiveLoRa();
    serviceTransport();
    serviceUnreadSettings();
    state.acquisitionCycleMs=millis()-previousCycle;previousCycle=millis();
    esp_task_wdt_reset();pollDebugEntry();
    serviceDiagnostic();
    DiagnosticInput next;bool haveNext=false;
    if(!diagnosticActive){
      for(uint8_t handled=0;handled<16&&xQueueReceive(diagnosticInputQueue,&next,0)==pdTRUE;++handled){
        if(next.generation!=diagnosticActiveGeneration)continue;
        bool passive=!strcmp(next.line,"report")||!strcmp(next.line,"status")||!strcmp(next.line,"help")||!strcmp(next.line,"compare")||!strcmp(next.line,"plan show")||!strcmp(next.line,"discoveryreport");
        if(passive){
          if(!attachDiagnosticLog())continue; // the HTTP handler reserves before it queues
          if(!diagnosticView.generation){diagnostic.selectProfile(state.config.profile);diagnostic.options.manualDirection=state.config.direction==DIRECTION_MANUAL;diagnostic.current=diagnosticLink(state.config);diagnostic.options.rx=PIN_RX;diagnostic.options.tx=PIN_TX;diagnostic.options.dir=PIN_RS485_DE;}
          diagnostic.logf("[PRODUCTION_SETTINGS] ID=%u baud=%lu 8%c1 RX=%d TX=%d. Test settings below are RAM only\n",state.config.slave,(unsigned long)state.config.baud,state.config.parity,PIN_RX,PIN_TX);
          if(!strcmp(next.line,"discoveryreport"))diagnostic.showDiscovery(&normalReader.discovery);else diagnostic.command(next.line);publishDiagnostic();
        }else{haveNext=true;break;}
      }
    }
    servicePeerSave();
    processCommands();
    if(!diagnosticActive&&(entryRequested||haveNext)&&!scanner.running()&&!meterLabActive)enterDiagnostic();
    if(haveNext){
      serviceDiagnosticStop(); // Preserve FIFO: submit the held first input before transferring later lines.
      if(next.generation!=diagnosticActiveGeneration||resumeRequested){diagnostic.logf("[CANCELLED] Pending command cancelled by stop/resume\n");}
      else if(diagnosticActive){if(!diagnostic.submit(next.line))diagnostic.logf("[CONSOLE_FULL] Command refused. Retry after current work.\n");}
      else{diagnostic.logf("[COMMAND_REJECTED] Production scan or pending controls own UART. Retry after they finish.\n");publishDiagnostic();}
    }
    uint32_t rtcUTC=0,ntpUTC=0;const char *readIssue="not_checked";
    bool rtcPresent=false;
    const bool rtcReadable=rtcRead(rtcUTC,&readIssue,&rtcPresent);
    const uint32_t recordedDay=retainedDay();
    takeNtpAnswer(recordedDay);
    const bool ntpOK=state.lastNtp.read(esp_timer_get_time()/1000,LOCAL_OFFSET,recordedDay,ntpUTC);
    const bool rtcAccepted=rtcReadable&&protectsRecordedDay(rtcUTC,LOCAL_OFFSET,recordedDay);
    const char *rtcIssue=rtcReadable?(rtcAccepted?"ok":"before_retained_records"):readIssue;
    if(strcmp(state.rtcIssue,rtcIssue)&&state.rtcBus.lastOutcome==RtcBusOutcome::Ok&&strcmp(rtcIssue,"ok")){
      if(rtcReadable)
        Serial.printf("[RTC] state=%s rawUTC=%lu retainedDay=%lu. No automatic archive erase.\n",
          rtcIssue,(unsigned long)rtcUTC,(unsigned long)recordedDay);
      else
        Serial.printf("[RTC] state=%s SDA=%d SCL=%d address=0x68.\n",
          rtcIssue,PIN_SDA,PIN_SCL);
    }
    state.rtcReadable=rtcReadable;state.rtcRawUTC=rtcReadable?rtcUTC:0;
    state.rtcRetainedDay=recordedDay;
    strlcpy(state.rtcIssue,rtcIssue,sizeof(state.rtcIssue));
    if(ntpOK&&canRepairRtcFrom(state.lastNtp,esp_timer_get_time()/1000,rtcPresent,rtcReadable,rtcRepairAttempted,ntpUTC,LOCAL_OFFSET,recordedDay)&&
       state.clockSource==ClockSource::NTP&&ntpRepairAllowed()){
      rtcRepairAttempted=true;
      const bool repaired=rtcWrite(ntpUTC);
      Serial.printf("[RTC] NTP repair %s, reason=%s UTC=%lu\n",
        repaired?"verified":"failed",readIssue,(unsigned long)ntpUTC);
    }
    const ClockSource source=selectClock(rtcAccepted,ntpOK);
    const uint32_t utc=source==ClockSource::RTC?rtcUTC:ntpUTC;
    const ClockSource previousSource=state.clockSource;
    if(updateClockSource(state.clockSource,source,state.clockRevision,
                         sameTime(source,lastClockUTC,utc,millis()-lastClockMono))){
      Serial.printf("[Clock] source=%s previous=%s\n",clockSourceName(source),clockSourceName(previousSource));
      // The full hour is a single reading: it stays due when the new clock agrees with the old one.
      interruptRecording(clockKnown&&source!=ClockSource::NONE&&clockContinues(lastClockUTC,utc,millis()-lastClockMono));
      energyGate.reset();clockKnown=false;state.lastEnergyUTC=0;
    }
    state.rtc=source!=ClockSource::NONE; // Legacy API field for an available recording clock.
    if(rtcReadable&&!rtcAccepted&&!state.rtc)
      setError("RTC precedes protected archive. Back up and reconcile date before clock reset","rtc_before_records");
    if(state.rtc) {
      if(clockKnown) {
        if(!clockContinues(lastClockUTC,utc,millis()-lastClockMono)){interruptRecording();energyGate.reset();state.lastEnergyUTC=0;++state.clockRevision;}
      }
      lastClockMono=millis();lastClockMs=monotonicMs();lastClockUTC=utc;clockKnown=true;state.utc=utc;state.utcSampleMs=millis();
      if(!flowReader(state)){
        uint32_t local=utc+LOCAL_OFFSET,n=local/86400;
        if(tracker.day.number!=n) {
          if(tracker.day.number){tracker.tick(tracker.day.number*86400+86399);saveCheckpoint(true);}
          tracker.newDay(n);saveCheckpoint(true);
        }
        uint8_t before[SLOT_COUNT];for(int i=0;i<SLOT_COUNT;++i)before[i]=tracker.day.slots[i].quality;
        tracker.tick(local);
        for(int i=0;i<SLOT_COUNT;++i)if(before[i]!=tracker.day.slots[i].quality){saveCheckpoint(true);break;}
      }
    }else state.utc=0;
    retryCaptureScan();
    if(state.rtc&&!flowReader(state)){
      uint32_t number=(utc+LOCAL_OFFSET)/86400;
      if(!advanceCaptureDay(number)){
        captureBacklog=true;
        if(!captureScan.complete())captureScanError();
        else
          setError("Checkpoint storage is full. Earlier records protected",
                   "capture_storage_blocked");
      }
      // No point is declared missed while a fuller copy of the day may exist.
      if(captureUnreadDay!=captureLog.day.number&&captureLog.tick(utc))saveCaptures();
      cleanLeftoverDays();
    }
    if(captureLog.day.number&&uint32_t(millis()-lastCaptureSave)>=5000&&(!captureNVSOK||!captureFSOK||capturePending.number)){retryCaptureBacklog();saveCaptures();}
    if(flow_meter::retryPendingHourOutsideFlow(gasHours.hour(),flowReader(state),iot::checkpointWindowProtected(state.utc)))
      serviceGasArchive(state.utc);
    if(diagnosticActive){if(resumeRequested)leaveDiagnostic();else{readingNormally=false;diagnostic.tick();publishDiagnostic();publish();vTaskDelay(pdMS_TO_TICKS(5));continue;}}
    if(meterLabActive){
      serviceDiagnosticStop();
      if(normalReader.discovery.running()){normalReader.abortRequested=false;normalReader.discovery.step(normalReader,millis(),state.rtc?state.utc:0);}
      if(!normalReader.discovery.running()){meterLabActive=false;++state.modeRevision;interruptRecording();resetMeterMeasurements();startBus();setError("Discovery finished. Saved reader restored","discovery_finished");}
      publish();vTaskDelay(pdMS_TO_TICKS(5));continue;
    }
    if(!state.sourceReady){
      setError("Save a verified meter mode before reading","meter_source_storage_failed");
      publish();vTaskDelay(pdMS_TO_TICKS(100));continue;
    }
    if(flowReader(state)){
      pollFlowMeter(state.utc);
      serviceGasArchive(state.utc);
      publish();vTaskDelay(pdMS_TO_TICKS(50));continue;
    }
    const auto &profile=profiles::get(state.config.profile);
    const bool captureUrgent=state.rtc&&captureLog.urgent(utc),captureDue=state.rtc&&captureLog.due(utc);
    if(scanner.running()) {
      scanStep();publish();vTaskDelay(pdMS_TO_TICKS(10));continue;
    }
    if(!configOK){haveSample=false;energyGate.reset();interruptRecording();setError(configMissing?"Select the installed meter and save its settings before recording":"Save verified meter settings before production resumes",configMissing?"config_required":"config_corrupt");publish();vTaskDelay(pdMS_TO_TICKS(100));continue;}
    if(!captureUrgent&&(!state.lastContactMs||uint32_t(millis()-state.lastContactMs)>15000)){
      if(uint32_t(millis()-lastContactTry)<3000){publish();vTaskDelay(pdMS_TO_TICKS(50));continue;}
      lastContactTry=millis();uint8_t handshake[4];
      bool contactData=readWordsFor(state.config,profile.probe.address,profile.probe.words,handshake,1,true);
      if(!contactData&&normalReader.lastReply!=DiagnosticEngine::REPLY_EXCEPTION){state.currentA=NAN;state.voltageA=NAN;state.frequency=NAN;publish();vTaskDelay(pdMS_TO_TICKS(50));continue;}
      state.lastContactMs=millis();state.currentA=contactData&&profiles::available(profile.current)&&profile.current.address==profile.probe.address&&profile.current.words==profile.probe.words?profiles::decode(profile.current,handshake):NAN;
      if(isfinite(state.currentA)&&state.currentA>=0)state.lastCurrentMs=millis();
      else state.currentA=NAN;
    }
    if(profiles::directEnergy(profile)){ptNum=ptDen=ct=1;state.ratio=1;state.ratios=true;}
    if(profile.ratioWords&&(!captureUrgent||!state.ratios)&&ratioPollDue(state.ratios,millis(),lastRatio,lastRatioTry)) {
        lastRatioTry=millis();uint8_t p[6];
        if(profiles::readRatioData(profile,profile.ratios,[](uint16_t address,uint8_t count,uint8_t *out){return readWords(address,count,out);},p)) {
          uint16_t a=0,b=0,c=0;
          if(profiles::ratios(profile,p,a,b,c)) {
            double ratio=double(a)/b*c;
            if(ct&&(a!=ptNum||b!=ptDen||c!=ct)){interruptRecording();energyGate.reset();haveSample=false;}
            ptNum=a;ptDen=b;ct=c;state.ratio=ratio;state.ratios=true;lastRatio=millis();
          }else {state.ratios=false;interruptRecording();setError("CT/PT ratio outside the manual range","ratio_out_of_range");}
        }else if(state.ratios&&millis()-lastRatio>120000){state.ratios=false;interruptRecording();}
    }
    if((captureDue&&uint32_t(millis()-lastPoll)>=250)||(!captureUrgent&&uint32_t(millis()-lastPoll)>=2000)) {
      lastPoll=millis();uint8_t p[4];MeterReadings reading;
      // The UTC pair brackets the actual energy request, even in a multi-read snapshot.
      uint32_t beginUTC=0,endUTC=0,beginMono=millis();bool beginOK=false,endOK=false;
      bool commissioned=productionProfileReady(state.config,selectedMeterId,meterRegistry.registry);
      if(!commissioned){state.readingQuality={};state.readingQuality.required=profile.requiredReadings;state.readingQuality.invalid=FIELD_ENERGY;}
      bool energyRead=commissioned&&readMeterReadings(profile,[&](const profiles::Register &reg,uint8_t *bytes){
        bool energy=&reg==&profile.energy;if(energy)beginOK=readActiveClock(beginUTC);
        bool ok=readWords(reg.address,reg.words,bytes);
        if(energy)endOK=readActiveClock(endUTC);
        return ok;
      },reading,&state.readingQuality);
      if(energyRead){state.meterEnergy=reading.meterEnergy;state.lastMeterMs=millis();state.lastContactMs=millis();
        if(profiles::coherentSnapshot(profile)){state.powerFactor=reading.powerFactor;state.frequency=reading.frequency;state.reactiveEnergy=reading.reactiveEnergy;}}
      else if(!commissioned){interruptRecording();setError("Verify energy address, units and word order in saved devices before recording","commissioning_required");}
      else if(profiles::coherentSnapshot(profile)){interruptRecording();setError("Required meter snapshot incomplete or invalid. Inspect UART frames","snapshot_rejected");}
      bool energyOK=state.ratios&&energyRead;
      if(energyOK) {
        const uint32_t raw=reading.rawEnergy;
        const double energy=profiles::primaryEnergy(profile.id,raw,ptNum,ptDen,ct);
        const EnergyGate::Verdict verdict=energyGate.judge(raw,energy,profiles::energyResolution(profile,raw)*state.ratio,millis());
        if(verdict==EnergyGate::DECREASED){
          // A wrap cannot be distinguished reliably from a reset: invalidate continuity.
          interruptRecording();++state.rejected;setError("Counter decreased. Continuity interrupted","counter_reset");
        }else if(verdict==EnergyGate::JUMP){
          ++state.rejected;setError("Energy increase exceeds configured limit","energy_jump");
        }else if(verdict==EnergyGate::REBASED)interruptRecording();
        if(verdict!=EnergyGate::JUMP) {
          state.energy=energy;if(verdict!=EnergyGate::DECREASED)setError("Reading valid","acquisition_ok");haveSample=true;lastGood=millis();state.lastEnergyUTC=endOK?endUTC:0;
          uint32_t local=endUTC+LOCAL_OFFSET;
          if(beginOK&&endOK&&endUTC>=beginUTC&&endUTC-beginUTC<=2&&millis()-beginMono<=2500&&local/86400==tracker.day.number) {
            CaptureSource source;source.meterId=selectedMeterId;source.profile=state.config.profile;source.slave=state.config.slave;source.baud=state.config.baud;source.parity=state.config.parity;source.direction=state.config.direction;source.ptNum=ptNum;source.ptDen=ptDen;source.ct=ct;
            if(captureLog.sample(beginUTC,endUTC,raw,source))saveCaptures();
            uint8_t before[SLOT_COUNT];for(int i=0;i<SLOT_COUNT;++i)before[i]=tracker.day.slots[i].quality;
            if(tracker.sample(local,energy)) {
              for(int i=0;i<SLOT_COUNT;++i)if(before[i]!=tracker.day.slots[i].quality){saveCheckpoint(true);break;}
            }
          }else interruptRecording();
        }
      }
      if(!captureUrgent&&profiles::available(profile.power)&&readWordsFor(state.config,profile.power.address,profile.power.words,p,1,true))state.power=profiles::decode(profile.power,p);else state.power=NAN;
    }
    if(haveSample&&millis()-lastGood>15000)interruptRecording();
    static uint32_t lastElectrical=0;
    if(!captureUrgent&&uint32_t(millis()-lastElectrical)>=10000&&state.lastContactMs&&uint32_t(millis()-state.lastContactMs)<15000){
      lastElectrical=millis();uint8_t raw[4];
      state.currentA=profiles::available(profile.current)&&readWordsFor(state.config,profile.current.address,profile.current.words,raw,1,true)?profiles::decode(profile.current,raw):NAN;
      if(isfinite(state.currentA)&&state.currentA>=0)state.lastCurrentMs=millis();
      else state.currentA=NAN;
      state.voltageA=profiles::available(profile.voltage)&&readWordsFor(state.config,profile.voltage.address,profile.voltage.words,raw,1,true)?profiles::decode(profile.voltage,raw):NAN;
      if(!profiles::coherentSnapshot(profile))state.frequency=profiles::available(profile.frequency)&&readWordsFor(state.config,profile.frequency.address,profile.frequency.words,raw,1,true)?profiles::decode(profile.frequency,raw):NAN;
      if(!profiles::coherentSnapshot(profile)&&profiles::available(profile.powerFactor)){
        state.powerFactor=readWordsFor(state.config,profile.powerFactor.address,profile.powerFactor.words,raw,1,true)?profiles::decode(profile.powerFactor,raw):NAN;
        if(!isfinite(state.powerFactor)||fabs(state.powerFactor)>1.05)state.powerFactor=NAN;
      }
      // Optional reactive energy must not prevent acceptance of the cumulative kWh counter.
      if(!profiles::coherentSnapshot(profile)&&profiles::available(profile.reactiveEnergy)){
        state.reactiveEnergy=readWordsFor(state.config,profile.reactiveEnergy.address,profile.reactiveEnergy.words,raw,1,true)?profiles::decode(profile.reactiveEnergy,raw):NAN;
        if(!isfinite(state.reactiveEnergy)||state.reactiveEnergy<0)state.reactiveEnergy=NAN;
      }
      if((profiles::isAdl400(profile.id)||profiles::isSchneider(profile.id))&&(!isfinite(state.frequency)||state.frequency<40||state.frequency>70))state.frequency=NAN;

    }
    if(millis()-lastSave>=300000)saveCheckpoint(true);
    publish();vTaskDelay(pdMS_TO_TICKS(100));
  }
}

// Responses are streamed: Content-Length comes from measureJson() and the body
// leaves in 512-byte pieces, so no full-size String copy of a large document
// ever exists. Owner crash log 2026-12-02: operator new failed in
// WebServer::sendHeader while /api/status held both the document and its
// String, which aborted the firmware when the dashboard opened.
// 2 x TCP MSS (1436). Writing whole segments keeps lwIP send memory close to
// the bytes actually in flight.
constexpr size_t HTTP_WRITE_BYTES=2872;
class JsonResponseWriter final : public Print {
 public:
  size_t write(uint8_t c) override {buffer_[used_++]=c;if(used_==sizeof(buffer_))flush();return 1;}
  size_t write(const uint8_t *bytes,size_t size) override {
    const size_t total=size;
    while(size){
      const size_t room=sizeof(buffer_)-used_,take=size<room?size:room;
      memcpy(buffer_+used_,bytes,take);used_+=take;bytes+=take;size-=take;
      if(used_==sizeof(buffer_))flush();
    }
    return total;
  }
  void flush() override {if(used_)server.sendChunk(reinterpret_cast<const char*>(buffer_),used_);used_=0;}
 private:
  // Two full TCP segments per write. lwIP allocates an MSS-sized buffer per
  // segment (TCP_OVERSIZE_MSS), so 512-byte writes tied up ~3x their size.
  uint8_t buffer_[HTTP_WRITE_BYTES];
  size_t used_=0;
};
// Sending headers allocates Strings. The finished document already holds its
// pool, so re-check the heap here; closing the socket is recoverable, an
// exception from operator new is an abort and a reboot.
constexpr uint32_t WEB_SEND_MIN_BLOCK=4096;
void sendJson(int code,const JsonDocument &d,bool noStore=true){
  if(ESP.getMaxAllocHeap()<WEB_SEND_MIN_BLOCK){server.client().stop();return;}
  if(noStore)server.sendHeader("Cache-Control","no-store");
  server.setContentLength(measureJson(d));
  server.send(code,"application/json","");
  JsonResponseWriter writer;serializeJson(d,writer);writer.flush();
}
// Large documents, uploads and exports take a turn at the shared heap
// admission. It waits briefly for an HTTPS session and refuses with a tiny
// reply when the heap is too low. loop() ends the turn after the request.
bool webMemoryReady(){
  if(heap::enterWeb(serviceHTTP))return true;
  server.sendHeader("Retry-After","2");
  server.send(503,"application/json","{\"code\":\"low_memory\",\"message\":\"low_memory\"}");
  return false;
}
// /api/status is about 22 KB of JSON. Built as one document it needed ~43 KB
// of heap on the field station and left 828 bytes free. This writer sends the
// object in parts with chunked transfer: each part's members are appended and
// the document is cleared, so the largest part sets the peak. The bytes on the
// wire are the same object a single serializeJson() would produce.
class JsonMemberWriter final : public Print {
 public:
  JsonMemberWriter(Print &out,bool comma):out_(out),comma_(comma){}
  size_t write(uint8_t c) override {
    if(!opened_){opened_=true;return 1;}            // drop the part's '{'
    if(pending_>=0)emit(uint8_t(pending_));
    pending_=c;return 1;                              // hold back: the last byte is '}'
  }
  bool emitted() const {return emitted_;}
 private:
  void emit(uint8_t c){if(!emitted_){emitted_=true;if(comma_)out_.write(',');}out_.write(c);}
  Print &out_;bool comma_,opened_=false,emitted_=false;int pending_=-1;
};
class JsonObjectStream {
 public:
  bool begin(){
    if(ESP.getMaxAllocHeap()<WEB_SEND_MIN_BLOCK){server.client().stop();return false;}
    server.sendHeader("Cache-Control","no-store");
    server.setContentLength(CONTENT_LENGTH_UNKNOWN);
    server.send(200,"application/json","");
    out_.write('{');return true;
  }
  void flush(JsonDocument &part){
    if(part.size()){
      JsonMemberWriter members(out_,!first_);serializeJson(part,members);if(members.emitted())first_=false;
    }
    part.clear();
  }
  // Streams "key":[...] one element at a time. `each(item,emit)` fills `item`
  // and calls emit() per element; only one element is held in memory.
  template<class Each> void array(const char *key,Each each){
    if(!first_)out_.write(',');
    first_=false;
    out_.write('"');out_.print(key);out_.print("\":[");
    JsonDocument item;bool firstItem=true;
    auto emit=[&](){if(!firstItem)out_.write(',');firstItem=false;serializeJson(item,out_);item.clear();};
    each(item,emit);
    out_.write(']');
  }
  void end(){out_.write('}');out_.flush();server.sendChunk("",0);}
 private:
  JsonResponseWriter out_;bool first_=true;
};
void jsonReply(int code,const String &msg,const char *messageCode) {
  JsonDocument d;d["message"]=msg;d["code"]=messageCode;sendJson(code,d,false);
}
bool requestedByAddress(){
  if(hostIsAddress(server.hostHeader().c_str()))return true;
  jsonReply(403,"Open the station by its IP address","address_required");return false;
}
bool admitRead(){return requestedByAddress()&&webMemoryReady();}
bool authorizePost() {
  if(!requestedByAddress())return false;
  if(server.arg("token")!=apiToken){jsonReply(403,"Session expired. Reload this page.","invalid_token");return false;}
  if(restartRequested){jsonReply(409,"Device restart is pending.","restart_queued");return false;}
  size_t argumentBytes=0;for(int i=0;i<server.args();++i)argumentBytes+=server.argName(i).length()+server.arg(i).length();
  bool radioConfig=server.uri()=="/api/lora/config";
  size_t limit=server.uri()=="/api/network"?6144:server.uri()=="/api/lora/adaptive/credential"?ADAPTIVE_CREDENTIAL_BODY_LIMIT:radioConfig?1024:512;
  const int fieldsLimit=limit>=6144||server.uri()=="/api/meter-source"?18:radioConfig?20:12;
  if(server.args()>fieldsLimit||argumentBytes>limit||server.arg("plain").length()>limit){jsonReply(413,"Request is too large","request_too_large");return false;}
  return true;
}
bool parseNumber(const String &s,uint32_t &value) {
  if(!s.length()||s.length()>10)return false;uint64_t v=0;
  for(size_t i=0;i<s.length();++i){if(s[i]<'0'||s[i]>'9')return false;v=v*10+s[i]-'0';if(v>UINT32_MAX)return false;}
  value=v;return true;
}
const char *const gasThresholdFields[]={"pressureLow","pressureHigh","flowHigh"};

bool parseFlowSettings(flow_meter::Settings &settings){
  const auto optionalNumber=[](const char *key,uint32_t &value){
    return !server.hasArg(key)||parseNumber(server.arg(key),value);
  };
  uint32_t slave=settings.slave,mask=settings.alarms.enabled,debounce=settings.alarms.debounce;
  if(!parseNumber(server.arg("gaugeMax"),settings.gaugeMax)||
     !optionalNumber("slave",slave)||!optionalNumber("baud",settings.baud)||
     !optionalNumber("pollMs",settings.pollMs)||!optionalNumber("rollover",settings.rollover)||
     !optionalNumber("alarmMask",mask)||!optionalNumber("debounce",debounce)||
     !optionalNumber("linkLostMs",settings.alarms.linkLostMs)||
     slave>UINT8_MAX||mask>UINT8_MAX||debounce>UINT8_MAX)return false;
  settings.slave=uint8_t(slave);
  settings.alarms.enabled=uint8_t(mask);
  settings.alarms.debounce=uint8_t(debounce);
  const auto optionalThreshold=[](const String &key,float &out){
    if(!server.hasArg(key))return true;
    const String text=server.arg(key);
    if(!text.length()||text.length()>24)return false;
    char *end=nullptr;
    const float value=strtof(text.c_str(),&end);
    if(end==text.c_str()||*end||!isfinite(value))return false;
    out=value;
    return true;
  };
  for(unsigned i=0;i<flow_meter::THRESHOLD_COUNT;++i){
    auto &threshold=settings.alarms.thresholds[i];
    if(!optionalThreshold(gasThresholdFields[i],threshold.value)||
       !optionalThreshold(String(gasThresholdFields[i])+"Hysteresis",threshold.hysteresis))return false;
  }
  return flow_meter::valid(settings);
}

void addFlowSettings(JsonObject json,const flow_meter::Settings &settings){
  json["slave"]=settings.slave;
  json["baud"]=settings.baud;
  json["pollMs"]=settings.pollMs;
  json["rollover"]=settings.rollover;
  json["alarmMask"]=settings.alarms.enabled;
  json["debounce"]=settings.alarms.debounce;
  json["linkLostMs"]=settings.alarms.linkLostMs;
  for(unsigned i=0;i<flow_meter::THRESHOLD_COUNT;++i){
    const auto &threshold=settings.alarms.thresholds[i];
    json[gasThresholdFields[i]]=threshold.value;
    json[String(gasThresholdFields[i])+"Hysteresis"]=threshold.hysteresis;
  }
}
// Override ESP-IDF's weak default, which would otherwise step the TLS clock
// directly from lwIP. The callback only publishes an accepted SNTP response.
extern "C" void sntp_sync_time(struct timeval *time){
  if(time->tv_sec<CLOCK_MIN_UTC||time->tv_sec>CLOCK_MAX_UTC||
     !validClockEpoch(uint32_t(time->tv_sec),LOCAL_OFFSET))return;
  NtpSync sample;
  sample.receivedMs=esp_timer_get_time()/1000;
  sample.utc=uint32_t(time->tv_sec);
  xQueueOverwrite(ntpClockQueue,&sample);
}
// Set over USB; read once in setup() before the tasks start. lwIP keeps the pointer.
char ntpServerName[ntp_server::NAME_BYTES+1]={};
void loadNtpServer(){
  StationNvs store;
  if(!store.begin("fort",true))return; // a new board has no namespace yet
  const auto loaded=ntp_server::load(store,ntpServerName);
  store.end();
  if(loaded==ntp_server::Load::Set)Serial.println("[NTP] time server set over USB; the fixed servers are the fallback");
  else if(loaded==ntp_server::Load::Invalid)Serial.println("[NTP] stored time server is invalid; using the fixed servers");
}
void tickSntp(){
  static bool running=false,attempted=false;
  static uint32_t attemptedAt=0;
  static uint64_t startedMs=0;
  if(!stationReady()){
    if(running)esp_netif_sntp_deinit();
    running=false;attempted=false;return;
  }
  const uint32_t now=millis();
  if(running&&ntpServerName[0]){
    NtpSync last{};xQueuePeek(ntpClockQueue,&last,0);
    if(ntp_server::restartDue(true,startedMs,last.utc?last.receivedMs:0,esp_timer_get_time()/1000,CONFIG_LWIP_SNTP_UPDATE_DELAY)){
      Serial.println("[NTP] no answer; starting the time requests again");
      esp_netif_sntp_deinit();running=false;
    }
  }
  if(running){
    NtpSync last{};xQueuePeek(ntpClockQueue,&last,0);
    if(ntpAskAgainDue(ntpAskAgain,startedMs,last.receivedMs,esp_timer_get_time()/1000)){
      esp_netif_sntp_deinit();running=false;
    }
  }
  if(running||(attempted&&uint32_t(now-attemptedAt)<NETWORK_RETRY_MS))return;
  attempted=true;attemptedAt=now;
  static_assert(sizeof(NTP_SERVERS)/sizeof(NTP_SERVERS[0])<=CONFIG_LWIP_SNTP_MAX_SERVERS,"The SDK must support all configured NTP servers");
  static_assert(CONFIG_LWIP_TCPIP_TASK_AFFINITY==0,"SNTP callbacks must run on core 0");
  esp_sntp_config_t cfg{};
  cfg.start=true;
  cfg.num_of_servers=ntp_server::list(ntpServerName,cfg.servers,CONFIG_LWIP_SNTP_MAX_SERVERS);
  startedMs=esp_timer_get_time()/1000;
  const esp_err_t err=esp_netif_sntp_init(&cfg);
  running=err==ESP_OK;
  if(!running)Serial.printf("[NTP] start failed: %s\n",esp_err_to_name(err));
}
bool networkClock(uint32_t &utc){
  const uint32_t age=millis()-networkClockCopy.sampled;
  if(!networkClockCopy.valid||age>CLOCK_SNAPSHOT_MAX_AGE_MS||
     systemClockRevision!=networkClockCopy.revision)return false;
  utc=networkClockCopy.utc+age/1000;
  return true;
}
void syncSystemClock(){
  static uint32_t anchored=0;
  const uint32_t now=millis(),age=now-networkClockCopy.sampled;
  if(!networkClockCopy.valid||age>CLOCK_SNAPSHOT_MAX_AGE_MS){
    systemClockRevision=UINT32_MAX;
    return;
  }
  if(systemClockRevision==networkClockCopy.revision&&now-anchored<SYSTEM_CLOCK_REFRESH_MS)return;
  timeval reference{};
  reference.tv_sec=networkClockCopy.utc+age/1000;
  reference.tv_usec=(age%1000)*1000;
  if(settimeofday(&reference,nullptr)==0){anchored=now;systemClockRevision=networkClockCopy.revision;}
  else systemClockRevision=UINT32_MAX;
}
void enqueueCommand(const Command &input) {
  // Keep the full queue copy off loopTask's 16 KiB stack: HTTP handlers call this nested.
  // It reuses the request snapshot; no caller reads its own copy after enqueueing.
  Snapshot &s=webRequestSnapshot;readSnapshot(s);
  if(needsPowerReader(input.type)&&!powerReader(s)){
    jsonReply(409,"Select Power meter before using this control","power_reader_required");return;
  }
  if(!commandModeAllowed(input.type,s.diagnosticActive,s.scan.phase==SCAN_RUNNING||s.discoveryRunning,s.scan.phase==SCAN_FOUND)){
    jsonReply(409,"Device mode changed. Refresh status and retry","mode_changed");return;
  }
  Command c=input;c.id=acceptedCommand+1;if(!c.id)c.id=1;c.queuedAt=millis();c.modeRevision=s.modeRevision;
  if(xQueueSend(commandQueue,&c,0)==pdTRUE){
    if(c.type==FORMAT_STORAGE)pendingStorageFormat=c.id;
    acceptedCommand=c.id;JsonDocument d;d["accepted"]=true;d["code"]="accepted";d["commandId"]=c.id;
    sendJson(202,d,false);
  }else jsonReply(503,"Command queue is busy. Try again.","queue_busy");
}
bool storageFormatBusy(const Snapshot &s){
  if(pendingStorageFormat&&int32_t(s.completedCommand-pendingStorageFormat)>=0)pendingStorageFormat=0;
  return s.storageFormatting||pendingStorageFormat;
}
// Flash-mapped gzip bytes go straight to lwIP in 1 KiB pieces. A stalled client
// cannot hold a single WiFiClient::write() retry loop across the watchdog period.
// Entity tags are FNV-1a hashes of the generated gzip bytes, computed once at
// boot. A browser refresh then costs one 304 reply instead of ~170 KB.
struct AssetTag {char value[12]={};};
AssetTag assetTag(const uint8_t *bytes,size_t length){
  uint32_t hash=2166136261u;
  for(size_t i=0;i<length;++i){hash^=pgm_read_byte(bytes+i);hash*=16777619u;}
  AssetTag tag;snprintf(tag.value,sizeof(tag.value),"\"%08lx\"",(unsigned long)hash);return tag;
}
AssetTag indexTag,appTag,styleTag;
constexpr uint32_t ASSET_SEND_DEADLINE_MS=5000;
void serveAsset(const uint8_t *bytes,size_t length,const char *mime,const AssetTag *tag=nullptr) {
  server.sendHeader("X-Frame-Options","DENY");
  server.sendHeader("X-Content-Type-Options","nosniff");
  if(tag){
    server.sendHeader("ETag",tag->value);server.sendHeader("Cache-Control","no-cache");
    if(server.header("If-None-Match")==tag->value){server.send(304);return;}
  }else server.sendHeader("Cache-Control","no-store");
  server.sendHeader("Content-Encoding","gzip");server.setContentLength(length);
  server.send(200,mime,"");
  WiFiClient client=server.client();size_t offset=0;uint32_t start=millis();
  while(client.connected()&&offset<length&&millis()-start<ASSET_SEND_DEADLINE_MS) {
    esp_task_wdt_reset();
    size_t amount=min(size_t(HTTP_WRITE_BYTES),length-offset);
    int sent=::send(client.fd(),bytes+offset,amount,MSG_DONTWAIT);
    if(sent>0)offset+=sent;
    else if(sent<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR)break;
    vTaskDelay(1);
  }
  if(offset<length)client.stop();
}
String hexFrame(const uint8_t *bytes,size_t length) {
  static const char digits[]="0123456789ABCDEF";char out[TRACE_RX_CAPACITY*3]={};
  size_t offset=0;
  for(size_t i=0;i<length&&i<TRACE_RX_CAPACITY;++i){
    if(i)out[offset++]=' ';out[offset++]=digits[bytes[i]>>4];out[offset++]=digits[bytes[i]&15];
  }
  return String(out);
}
void webSetup() {
  indexTag=assetTag(WEB_INDEX_GZIP,WEB_INDEX_GZIP_LEN);appTag=assetTag(WEB_APP_GZIP,WEB_APP_GZIP_LEN);
  styleTag=assetTag(WEB_STYLE_GZIP,WEB_STYLE_GZIP_LEN);
  static const char *collected[]={"If-None-Match"};server.collectHeaders(collected,1);
  {
    AdaptiveLoRaHooks hooks;hooks.authorized=authorizePost;
    hooks.reply=[](int status,const char *code){jsonReply(status,code,code);};
    hooks.stack=[](const adaptive::StackSettings &settings){Command c{};c.type=SET_LORA_STACK;c.stack=settings;enqueueCommand(c);};
    hooks.credential=[](const adaptive::Credential &credential){
      static Command c;c=Command{};c.type=SET_ADAPTIVE_CREDENTIAL; // static: keep it off loopTask's stack
      memcpy(c.adaptiveDevice,credential.device,sizeof(c.adaptiveDevice));memcpy(c.adaptiveRecord,credential.record,sizeof(c.adaptiveRecord));
      enqueueCommand(c);memset(c.adaptiveRecord,0,sizeof(c.adaptiveRecord));
    };
    hooks.erase=[](){Command c{};c.type=ERASE_ADAPTIVE_CREDENTIAL;enqueueCommand(c);};
    setupAdaptiveLoRaWeb(server,hooks);
  }
  setupLoRaWeb(server,authorizePost,[](const lora::Settings &settings,uint32_t revision){Command c{};c.type=SET_LORA;c.radio=settings;c.radioRevision=revision;enqueueCommand(c);});
  MeterLabHooks labHooks;labHooks.authorize=authorizePost;labHooks.lock=lockMeterLab;labHooks.unlock=unlockMeterLab;
  labHooks.admit=admitRead;labHooks.send=[](const JsonDocument &document){sendJson(200,document);};
  labHooks.submit=[](const MeterLabRequest &request){Command command{};command.type=METER_LAB;command.lab=request;enqueueCommand(command);};
  labHooks.stop=[](uint32_t run){const bool current=lockMeterLab().discovery.run==run;unlockMeterLab();if(!current){jsonReply(409,"Discovery run changed","mode_changed");return;}meterLabStopRun.store(run,std::memory_order_relaxed);jsonReply(202,"Discovery stop queued","accepted");};
  registerMeterLabWeb(server,labHooks);
  server.on("/",HTTP_GET,[]{
    if(!fsOK){
      server.sendHeader("Cache-Control","no-store");
      server.sendHeader("Location","/storage-recovery");
      server.send(302,"text/plain","LittleFS unavailable. See /storage-recovery; no data erased.");
      return;
    }
    serveAsset(WEB_INDEX_GZIP,WEB_INDEX_GZIP_LEN,"text/html; charset=utf-8",&indexTag);
  });
  // Recovery is independent of both OLED and the LittleFS mount.
  server.on("/dashboard",HTTP_GET,[]{serveAsset(WEB_INDEX_GZIP,WEB_INDEX_GZIP_LEN,"text/html; charset=utf-8",&indexTag);});
  server.on("/storage-recovery",HTTP_GET,[]{
    server.sendHeader("X-Frame-Options","DENY");
    server.sendHeader("Cache-Control","no-store");
    server.sendHeader("X-Content-Type-Options","nosniff");
    server.send_P(200,"text/html; charset=utf-8",STORAGE_RECOVERY_HTML);
  });
  server.on("/assets/app.js",HTTP_GET,[]{serveAsset(WEB_APP_GZIP,WEB_APP_GZIP_LEN,"application/javascript; charset=utf-8",&appTag);});
  server.on("/assets/app.css",HTTP_GET,[]{serveAsset(WEB_STYLE_GZIP,WEB_STYLE_GZIP_LEN,"text/css; charset=utf-8",&styleTag);});
  server.on("/assets/third-party.txt",HTTP_GET,[]{serveAsset(WEB_NOTICES_GZIP,WEB_NOTICES_GZIP_LEN,"text/plain; charset=utf-8");});
  server.on("/api/status",HTTP_GET,[]{
    // The answer holds the token. A page that read it under its own name could
    // send a form with it to the address afterwards.
    if(!admitRead())return;
    Snapshot &s=webRequestSnapshot;readSnapshot(s);JsonDocument d;
    JsonObjectStream status;if(!status.begin())return;
    JsonObject control=d["control"].to<JsonObject>();control["accepted"]=acceptedCommand;control["completed"]=s.completedCommand;control["rejected"]=s.rejectedCommand;control["lastError"]=jsonText(s.commandError);control["pending"]=uxQueueMessagesWaiting(commandQueue);
    JsonArray outcomes=control["results"].to<JsonArray>();for(const auto &result:s.commandResults)if(result.id){JsonObject row=outcomes.add<JsonObject>();row["id"]=result.id;row["error"]=jsonText(result.error);}
    JsonObject led=d["led"].to<JsonObject>();
    led["available"]=false;led["pin"]=PIN_LED;led["mode"]=ledModeName(s.led.mode);
    led["brightness"]=s.led.brightness;led["period"]=s.led.periodMs;
    led["red"]=s.led.red;led["green"]=s.led.green;led["blue"]=s.led.blue;
    led["stored"]=s.ledStored;led["storageOK"]=s.ledStorageOK;
    if(networkAwaitingSave&&networkCommand&&int32_t(s.completedCommand-networkCommand)>=0){
      for(const auto &result:s.commandResults)if(result.id==networkCommand&&result.error[0]){networkAwaitingSave=false;networkNotice("Wi-Fi save failed");}
    }
    const NetworkSettings &shownNetwork=networkPending?pendingNetwork:activeNetwork;
    JsonObject network=d["network"].to<JsonObject>();
    network["configuredAPIP"]=ipv4Address(shownNetwork.apIP).toString();network["mode"]=networkModeName(shownNetwork.mode);network["activeMode"]=networkModeName(activeNetwork.mode);network["ssid"]=jsonText(shownNetwork.ssid);
    network["auth"]=networkAuthName(shownNetwork.auth);network["hasPassword"]=shownNetwork.password[0]!=0;
    network["hasCustomIdentity"]=shownNetwork.identity[0]!=0;network["hasEnterpriseCredentials"]=hasEnterpriseLogin(shownNetwork);network["serverName"]=shownNetwork.serverName;
    network["pinServer"]=shownNetwork.pinServer;
    // Descriptive checks only. CA and server-certificate validation remain in
    // the ESP-IDF PEAP client, not in the UI/status JSON.
    network["radiusNameCheckConfigured"]=shownNetwork.mode==NETWORK_AP||peapServerNameConfigured(shownNetwork);
    network["activeRadiusNameCheckConfigured"]=activeNetwork.mode==NETWORK_AP||peapServerNameConfigured(activeNetwork);
    network["radiusIdentityWarning"]=activeNetwork.mode!=NETWORK_AP&&!activeNetwork.pinServer&&!peapServerNameConfigured(activeNetwork)?"missing_radius_server_name":"";
    if(activeNetwork.mode!=NETWORK_AP&&activeNetwork.pinServer){
      network["peerError"]=approval.open()&&!approvesDump?"enterprise_peer_press":peerError;
      if(activePeer.certificate.present())writePeerView(network["peer"].to<JsonObject>(),activePeer.certificate);
      const auto candidate=peerCandidate();
      if(candidate.present())writePeerView(network["peerCandidate"].to<JsonObject>(),candidate);
    }
    char fingerprint[65];formatCAHash(shownNetwork.caHash,fingerprint);network["caFingerprint"]=shownNetwork.auth==NETWORK_PEAP&&hasCustomNetworkCA(shownNetwork)?fingerprint:"";
    network["error"]=networkAttempt.error;network["disconnectReason"]=networkAttempt.reason;network["apiCode"]=networkAttempt.apiCode;network["attempts"]=stationDriver.attempts;
    JsonObject attempt=network["attempt"].to<JsonObject>();attempt["id"]=networkAttempt.id;attempt["stage"]=networkAttempt.name();attempt["elapsedMs"]=networkAttempt.elapsed(millis());attempt["apiStep"]=stationDriver.apiStep;
    attempt["lastFailedId"]=networkAttempt.lastFailedId;attempt["lastError"]=networkAttempt.lastError;attempt["lastReason"]=networkAttempt.lastReason;attempt["lastApiCode"]=networkAttempt.lastApiCode;
    attempt["retryStreak"]=networkPolicy.retryStreak();attempt["retryWaitMs"]=networkPolicy.retryWaitMs();
    attempt["retryRemainingMs"]=networkPolicy.retryRemainingMs(millis());attempt["eventQueueOverflowCount"]=networkEventOverflowCount;
    network["enterpriseProvisioning"]=apOK&&server.client().localIP()==WiFi.softAPIP();network["flashEncrypted"]=esp_flash_encryption_enabled();network["stored"]=networkStored;network["pending"]=networkPending||networkAwaitingSave||peerSavePending;
    bool station=stationReady(),associated=WiFi.status()==WL_CONNECTED&&WiFi.SSID()==activeNetwork.ssid;network["associated"]=associated;network["connected"]=station;network["rssi"]=associated?WiFi.RSSI():0;
    network["clientIP"]=station?WiFi.localIP().toString():String();network["apIP"]=apOK?WiFi.softAPIP().toString():String();
    network["apSSID"]=jsonText(unitIdentity.apSSID);network["apActive"]=apOK;network["address"]=preferredAddress();network["stationStatus"]=int(WiFi.status());
    network["phase"]=networkPending||networkAwaitingSave?"applying":activeNetwork.mode==NETWORK_AP?(apOK?"ap":"ap_unavailable"):station?"online":networkAttempt.stage==NetworkAttempt::FAILED?"failed":networkAttempt.stage==NetworkAttempt::PREPARING?"preparing":associated?"addressing":networkPolicy.fallback?"fallback":"connecting";
    status.flush(d);
    addLoRaJSON(d["lora"].to<JsonObject>());
    status.flush(d);
    const iot::Status uplink=iot::readStatus();
    addAdaptiveLoRaJSON(d["adaptiveLora"].to<JsonObject>(),s.adaptive,uplink.lastSuccessMs);
    status.flush(d);
    addIoTStatusJSON(d["iot"].to<JsonObject>(),uplink,millis());
    const esp_partition_t *fsPartition=storagePartition();
    status.flush(d);
    JsonObject storageDiagnostic=d["storageRecovery"].to<JsonObject>();
    storageDiagnostic["mounted"]=fsOK;
    storageDiagnostic["partitionFound"]=fsPartition!=nullptr;
    storageDiagnostic["partitionBytes"]=fsPartition?fsPartition->size:0;
    storageDiagnostic["bootAction"]=storageBootAction;
    storageDiagnostic["formatEligible"]=!fsOK&&storage::formatEligible(s.storageRetryResult,storageNoSuperblock);
    storageDiagnostic["retryAttempts"]=s.storageRetryAttempts;
    storageDiagnostic["retrySucceeded"]=s.storageRetrySucceeded;
    storageDiagnostic["formatting"]=s.storageFormatting;
    storageDiagnostic["retryResult"]=s.storageFormatting?"formatting":s.storageRetryResult;
    storageDiagnostic["restartRequired"]=s.storageRetrySucceeded;
    storageDiagnostic["oledAvailable"]=oledOK;
    storageDiagnostic["physicalButtonGPIO"]=PIN_USER;
    storageDiagnostic["formatOverNetwork"]=true;storageDiagnostic["restartOverNetwork"]=true;
    storageDiagnostic["page"]="/storage-recovery";
    JsonObject recovery=d["recovery"].to<JsonObject>();recovery["resetCode"]=uint32_t(esp_reset_reason());recovery["source"]=jsonText(s.captureRecovery);recovery["nvsVerified"]=s.captureNVSVerified;recovery["fsVerified"]=s.captureArchiveOK;recovery["durable"]=s.captureDurable;recovery["backlog"]=s.captureBacklog;addCrashJSON(recovery,false);
    JsonObject display=d["display"].to<JsonObject>();display["available"]=oledOK;display["idleSeconds"]=s.display.idleSeconds;display["stored"]=s.displayStored;display["storageOK"]=s.displayStorageOK;display["sleeping"]=idleScreen.active();display["startupSound"]=s.display.startupSound;
    d["savedMeterId"]=s.savedMeterId;d["meterName"]=jsonText(s.meterName);d["discoveryRunning"]=s.discoveryRunning;d["profile"]=profiles::get(s.config.profile).key;
    auto describeProfile=[](JsonObject info,const profiles::Profile &profile){
      info["commissioningRequired"]=profile.commissioningRequired;info["profileDiscovery"]=profiles::profileDiscovery(profile);info["validationStatus"]=profile.commissioningRequired?"lcd-verification-required":"existing-profile";
      info["adl400"]=profiles::isAdl400(profile.id);info["primaryFloat"]=profile.primaryFloat;info["manual"]=profile.manual;info["key"]=profile.key;info["name"]=profile.name;info["terminals"]=profile.terminals;info["maxBaud"]=profile.maxBaud;
      info["energyBasis"]=profiles::directEnergy(profile)?"meter-total":"secondary-with-ratios";info["coherentSnapshot"]=profiles::coherentSnapshot(profile);info["requiredReadings"]=profile.requiredReadings;
      info["energyScale"]=profile.energy.scale;info["ratios"]=profile.ratios;info["ratioWords"]=profile.ratioWords;info["wordOrder"]="high-first";
      const char *names[]={"currentA","voltageA","power","frequency","secondaryEnergy","probe","powerFactor","reactiveEnergy"};
      const profiles::Register registers[]={profile.current,profile.voltage,profile.power,profile.frequency,profile.energy,profile.probe,profile.powerFactor,profile.reactiveEnergy};
      for(unsigned i=0;i<8;++i){if(!profiles::available(registers[i])){info[names[i]]=nullptr;continue;}JsonObject reg=info[names[i]].to<JsonObject>();reg["address"]=registers[i].address;reg["words"]=registers[i].words;reg["scale"]=registers[i].scale;reg["function"]=3;reg["wordOrder"]=registers[i].words==2?"ABCD":"AB";reg["basis"]=(profile.id==profiles::ACREL_APM||profile.id==profiles::SCHNEIDER_PM5100)?"primary":profile.id==profiles::ACREL_ACR?"candidate-primary":"profile-defined";const char *units[]={"A","V","kW","Hz","kWh","profile-probe","cos phi","kvarh"};reg["unit"]=units[i];reg["validationStatus"]=profile.commissioningRequired?"lcd-verification-required":"existing-profile";reg["encoding"]=registers[i].encoding==profiles::PF4Q_F32?"float32-4q-pf":registers[i].encoding==profiles::F32?"float32":registers[i].encoding==profiles::I32?"int32":registers[i].encoding==profiles::U32?"uint32":registers[i].encoding==profiles::I16?"int16":"uint16";}
      info["meterEnergy"]=info["secondaryEnergy"];
    };
    status.flush(d);
    describeProfile(d["meter"].to<JsonObject>(),profiles::get(s.config.profile));
    // meterProfiles is about 13 KB of JSON: stream it one profile at a time.
    status.flush(d);
    status.array("meterProfiles",[&](JsonDocument &item,auto &emit){
      for(uint8_t id=0;id<profiles::COUNT;++id)if(profiles::selectable(id)){describeProfile(item.to<JsonObject>(),profiles::get(id));emit();}
    });
    d["profileReady"]=s.profileReady;d["transport"]="ModbusMaster 2.0.1+fort.1";d["direction"]=s.config.direction==DIRECTION_MANUAL?"manual":"auto";d["directionPin"]=PIN_RS485_DE;d["settleUs"]=100;d["modbusStatus"]=s.modbusStatus;
    if(isfinite(s.meterEnergy)){d["secondaryEnergy"]=s.meterEnergy;d["secondaryAge"]=(millis()-s.lastMeterMs)/1000;}else d["secondaryEnergy"]=nullptr;
    d["meterEnergy"]=d["secondaryEnergy"];d["meterAge"]=d["secondaryAge"]; // v3.0 aliases remain readable.
    d["currentA"]=nullptr;d["voltageA"]=nullptr;d["frequency"]=nullptr;d["powerFactor"]=nullptr;d["reactiveEnergy"]=nullptr;
    if(isfinite(s.powerFactor))d["powerFactor"]=s.powerFactor;if(isfinite(s.reactiveEnergy))d["reactiveEnergy"]=s.reactiveEnergy;
    status.flush(d);
    JsonObject readingQuality=d["readingQuality"].to<JsonObject>();readingQuality["required"]=s.readingQuality.required;readingQuality["transportFailed"]=s.readingQuality.transportFailed;readingQuality["invalid"]=s.readingQuality.invalid;readingQuality["complete"]=s.readingQuality.complete;
    if(isfinite(s.currentA))d["currentA"]=s.currentA;
    if(s.lastCurrentMs)d["currentAge"]=double(uint32_t(millis()-s.lastCurrentMs))/1000.0;else d["currentAge"]=nullptr;
    if(isfinite(s.voltageA))d["voltageA"]=s.voltageA;if(isfinite(s.frequency))d["frequency"]=s.frequency;
    if(s.lastContactMs)d["contactAge"]=(millis()-s.lastContactMs)/1000;else d["contactAge"]=nullptr;
    d["diagnosticActive"]=s.diagnosticActive;d["version"]=FIRMWARE_VERSION;d["hardwareTarget"]=HARDWARE_TARGET;d["token"]=apiToken;d["rtc"]=s.rtc;d["storage"]=s.storage;d["ratios"]=s.ratios;d["muted"]=s.muted;
    JsonObject unit=d["unit"].to<JsonObject>();unit["id"]=jsonText(unitIdentity.id);unit["hostname"]=jsonText(unitIdentity.hostname);unit["identityValid"]=unitIdentity.valid;unit["uniqueAP"]=unitIdentity.uniqueAP;
    unit["meterConfigured"]=s.meterConfigured;unit["meterSettingsDegraded"]=s.meterSettingsDegraded;unit["networkSettingsDegraded"]=s.networkSettingsDegraded;unit["meterConfigGeneration"]=s.meterConfigGeneration;unit["networkConfigGeneration"]=s.networkConfigGeneration;
    const uint32_t now=millis();
    JsonObject source=d["meterSource"].to<JsonObject>();
    source["mode"]=s.source.source==flow_meter::FLOW?"flow":"power";
    source["ready"]=s.sourceReady;source["degraded"]=s.sourceDegraded;source["gaugeMax"]=s.source.gaugeMax;
    addFlowSettings(source["flow"].to<JsonObject>(),s.source);
    const bool measuringFlow=flowReader(s);
    const bool flowFresh=measuringFlow&&s.gas.fresh(now);
    if(measuringFlow){
      JsonObject gas=d["gas"].to<JsonObject>();
      gas["archiveReady"]=s.gasArchiveOK;
      JsonArray alarms=gas["alarms"].to<JsonArray>();
      for(unsigned i=0;i<flow_meter::ALARM_COUNT;++i)
        if(s.gasAlarms&(1u<<i))alarms.add(flow_meter::ALARM_NAMES[i]);
      gas["hourly"]=nullptr;
      if(s.gasHistory.end){
        JsonObject hourly=gas["hourly"].to<JsonObject>();hourly["end"]=s.gasHistory.end;
        JsonArray values=hourly["values"].to<JsonArray>();
        for(unsigned i=0;i<flow_meter::HISTORY_HOURS;++i){
          if(s.gasHistory.present&(uint64_t(1)<<i))values.add(s.gasHistory.consumption[i]);
          else values.add(nullptr);
        }
      }
      gas["sample"]=nullptr;
      if(flowFresh){
        JsonObject sample=gas["sample"].to<JsonObject>();
        const auto addReading=[&](const char *key,float reading){
          if(isfinite(reading))sample[key]=reading;
          else sample[key]=nullptr;
        };
        addReading("standard",s.gas.sample.standard);addReading("actual",s.gas.sample.actual);
        addReading("temperature",s.gas.sample.temperature);addReading("pressure",s.gas.sample.pressure);
        sample["total"]=s.gas.sample.total;sample["ageMs"]=uint32_t(now-s.gas.receivedAt);
      }
    }
    bool online=measuringFlow?flowFresh:s.online&&uint32_t(now-s.lastContactMs)<=15000;
    d["online"]=online;d["energy"]=nullptr;d["power"]=nullptr;d["age"]=nullptr;
    if(s.haveEnergy){d["energy"]=s.energy;d["age"]=(millis()-s.lastGoodMs)/1000;}
    if(online&&isfinite(s.power))d["power"]=s.power;
    const Settings activeSerial=measuringFlow?flowSerial(s.source):s.config;
    d["ratio"]=s.ratio;d["slave"]=activeSerial.slave;d["baud"]=activeSerial.baud;d["parity"]=String(activeSerial.parity);
    if(measuringFlow)d["direction"]="manual";
    status.flush(d);
    JsonObject scan=d["scan"].to<JsonObject>();
    scan["confirmations"]=s.scan.phase==SCAN_FOUND?2:0;scan["direction"]=s.config.direction==DIRECTION_MANUAL?"manual":"auto";scan["mode"]=s.scan.currentOnly?"current":"matrix";scan["address"]=s.scanAddress;scan["words"]=s.scanWords;scan["exception"]=s.scanException;scan["profileVerified"]=false;
    scan["phase"]=scanName(s.scan.phase);scan["tested"]=s.scan.tested;scan["total"]=s.scan.total;
    scan["first"]=s.scan.first;scan["last"]=s.scan.last;scan["elapsed"]=s.scan.elapsedMs/1000;
    scan["slave"]=s.scan.candidate.slave;scan["baud"]=s.scan.candidate.baud;scan["parity"]=String(s.scan.candidate.parity);
    scan["busBusy"]=s.scan.busBusy;scan["exceptions"]=s.scan.exceptions;scan["timeouts"]=s.scan.timeouts;scan["crcErrors"]=s.scan.crcErrors;scan["rejected"]=s.scan.rejected;
    if(s.scan.phase==SCAN_FOUND){JsonObject result=scan["result"].to<JsonObject>();result["profile"]=profiles::get(s.scan.result.profile).key;result["slave"]=s.scan.result.slave;result["baud"]=s.scan.result.baud;result["parity"]=String(s.scan.result.parity);result["direction"]=s.scan.result.direction==DIRECTION_MANUAL?"manual":"auto";}
    d["busBusy"]=s.busBusy;d["crcErrors"]=s.crcErrors;d["timeouts"]=s.timeouts;d["rejected"]=s.rejected;d["heap"]=ESP.getFreeHeap();d["heapMin"]=heap::lifetimeMinimum();d["heapLargest"]=ESP.getMaxAllocHeap();d["uptime"]=uint64_t(esp_timer_get_time())/1000000;d["error"]=jsonText(s.error);d["error_code"]=jsonText(s.errorCode);
    d["clockSource"]=clockSourceName(s.clockSource);
    if(s.lastNtp.utc)d["ntpSyncAgeMs"]=s.lastNtp.ageMs(esp_timer_get_time()/1000);else d["ntpSyncAgeMs"]=nullptr;
    d["clockRevision"]=s.clockRevision;
    if(s.rtc){d["clockEpoch"]=s.utc;d["clockSampleAgeMs"]=uint32_t(millis()-s.utcSampleMs);DateTime t(s.utc+LOCAL_OFFSET);char h[12];snprintf(h,sizeof(h),"%02u:%02u:%02u",t.hour(),t.minute(),t.second());d["clock"]=h;d["date"]=dateForDay((s.utc+LOCAL_OFFSET)/86400);}
    status.flush(d);
    JsonObject rtcInfo=d["rtcDiagnostic"].to<JsonObject>();
    rtcInfo["state"]=jsonText(s.rtcIssue);
    rtcInfo["consecutiveFailures"]=s.rtcBus.consecutiveFailures;
    rtcInfo["nextProbeInMs"]=s.rtcBus.nextProbeInMs(millis());
    rtcInfo["outcome"]=s.rtcBus.probes?rtcBusOutcomeName(s.rtcBus.lastOutcome):"not_checked";
    rtcInfo["hardwareReadable"]=s.rtcReadable;
    if(s.rtcReadable)rtcInfo["rawUTC"]=s.rtcRawUTC;else rtcInfo["rawUTC"]=nullptr;
    rtcInfo["rawDate"]=s.rtcReadable?dateForDay((s.rtcRawUTC+LOCAL_OFFSET)/86400):"";
    rtcInfo["retainedDay"]=s.rtcRetainedDay;
    rtcInfo["retainedDate"]=s.rtcRetainedDay?dateForDay(s.rtcRetainedDay):"";
    rtcInfo["recordRollbackBlocked"]=s.rtcReadable&&!protectsRecordedDay(s.rtcRawUTC,LOCAL_OFFSET,s.rtcRetainedDay);
    d["dayDate"]=s.day.number?dateForDay(s.day.number):"";
    status.flush(d);
    addCaptureJSON(d["checkpoints"].to<JsonObject>(),s.captures,s.captureDurable,s.captureArchiveOK,s.captureBacklog);
    status.flush(d);
    JsonArray rows=d["slots"].to<JsonArray>();
    for(int i=0;i<SLOT_COUNT;++i){const Slot &x=s.day.slots[i];JsonObject r=rows.add<JsonObject>();r["start"]=START_MIN[i];r["quality"]=qualityName(x.quality);r["quality_code"]=qualityCode(x.quality);r["kwh"]=nullptr;if(x.quality==COMPLETE&&x.end>=x.start)r["kwh"]=x.end-x.start;else if(x.quality==ACTIVE&&x.hasStart&&x.last>=x.start)r["kwh"]=x.last-x.start;}
    status.flush(d);status.end();
  });
  // Short event pages preserve order and make loss explicit. No UART reads here.
  server.on("/api/system",HTTP_GET,[]{
    if(!admitRead())return;
    static CoreLoadSample samples;samples.update(millis());Snapshot &s=webRequestSnapshot;readSnapshot(s);JsonDocument d;
    d["uptime"]=uint64_t(esp_timer_get_time())/1000000;d["cpuMHz"]=getCpuFrequencyMhz();d["heapFree"]=ESP.getFreeHeap();d["heapMin"]=heap::lifetimeMinimum();d["heapLargest"]=ESP.getMaxAllocHeap();d["heapTotal"]=ESP.getHeapSize();d["psramFree"]=ESP.getFreePsram();d["psramTotal"]=ESP.getPsramSize();d["taskCount"]=uxTaskGetNumberOfTasks();
    nvs_stats_t nvs{};const bool nvsReadable=nvs_get_stats(nullptr,&nvs)==ESP_OK&&!StationNvs::unread();
    d["nvsReadable"]=nvsReadable;d["nvsUsed"]=nvs.used_entries;d["nvsFree"]=nvs.available_entries;d["sampledAt"]=samples.sampledAt;
    d["diagnosticActive"]=s.diagnosticActive;d["scanActive"]=s.scan.phase==SCAN_RUNNING||s.discoveryRunning;d["uiCycleMs"]=uiCycleMs;d["acquisitionCycleMs"]=s.acquisitionCycleMs;
    d["commandQueue"]=uxQueueMessagesWaiting(commandQueue);d["diagnosticQueue"]=uxQueueMessagesWaiting(diagnosticInputQueue);
    JsonArray cores=d["cores"].to<JsonArray>();for(unsigned i=0;i<2;++i){JsonObject core=cores.add<JsonObject>();core["id"]=i;core["load"]=nullptr;if(samples.ready[i])core["load"]=samples.percent[i];core["method"]="sampled_non_idle_ticks";}
    JsonArray tasks=d["tasks"].to<JsonArray>();
    TaskHandle_t handles[]={uiTask,acquisitionTask,idleHandles[0],idleHandles[1],loRaTaskHandle(),adaptive::adaptiveTaskHandle(),iot::uplinkTaskHandle()};const char *names[]={"loopTask / HTTP + UI","fort-acquisition / UART","IDLE0","IDLE1","sx1262-link / SPI","adaptive-lora / SPI","iot-https-uplink / HTTPS"};const uint8_t pinned[]={0,1,0,1,0,0,0};const char *states[]={"running","ready","blocked","suspended","deleted","invalid"};
    // ESP-IDF reports the high-water mark in bytes.
    for(unsigned i=0;i<sizeof(handles)/sizeof(handles[0]);++i)if(handles[i]){JsonObject task=tasks.add<JsonObject>();task["name"]=names[i];task["core"]=pinned[i];task["priority"]=uxTaskPriorityGet(handles[i]);task["stackFreeMin"]=uxTaskGetStackHighWaterMark(handles[i]);unsigned state=unsigned(eTaskGetState(handles[i]));task["state"]=states[state<6?state:5];}
    d["taskListScope"]="owned_and_idle";
    sendJson(200,d);
  });
  server.on("/api/uart",HTTP_GET,[]{
    if(!admitRead())return;
    Snapshot &s=webRequestSnapshot;readSnapshot(s);uint32_t after=0;
    if(server.hasArg("after")&&!parseNumber(server.arg("after"),after)){jsonReply(400,"Invalid event cursor","invalid_cursor");return;}
    const FlowRange range=uartHistory.flowRange();
    JsonDocument d;d["boot"]=uartHistory.boot;d["sequence"]=range.sequence;d["nowUs"]=micros();d["diagnosticActive"]=s.diagnosticActive;
    d["autoDirection"]=s.diagnosticActive?!s.diagnosticManual:s.config.direction==DIRECTION_AUTO;d["capacity"]=FLOW_CAPACITY;d["oldest"]=range.oldest;
    d["gap"]=false;JsonArray rows=d["events"].to<JsonArray>(); // gap keeps its place before events
    const FlowPage page=uartHistory.readFlow(range,after,[&](const FlowEvent &e){
      JsonObject row=rows.add<JsonObject>();row["stopBits"]=e.stopBits;row["profile"]=observedProfileKey(e.profile);row["dirPin"]=e.dirPin;row["rxPin"]=e.rxPin;row["txPin"]=e.txPin;row["seq"]=e.seq;row["atUs"]=e.atUs;row["kind"]=e.kind;row["baud"]=e.baud;row["parity"]=String(e.parity);row["slave"]=e.slave;row["address"]=e.address;row["words"]=e.words;row["diagnostic"]=e.diagnostic;row["overflow"]=e.overflow;row["result"]=traceResultName(e.result);row["bytes"]=hexFrame(e.bytes,e.size);
    });
    d["gap"]=page.gap;d["more"]=page.more;
    sendJson(200,d);
  });
  server.on("/api/diagnostic",HTTP_GET,[]{
    if(!admitRead())return;
    DiagnosticView view;JsonDocument d;
    xSemaphoreTake(diagnosticViewMutex,portMAX_DELAY); // jsonText values are copied into d.
    if(xQueuePeek(diagnosticViewQueue,&view,0)==pdTRUE)d["log"]=jsonText(diagnosticLogView?diagnosticLogView:"");else{view.active=false;view.busy=false;d["log"]="";}
    xSemaphoreGive(diagnosticViewMutex);
    d["pendingCommands"]=uxQueueMessagesWaiting(diagnosticInputQueue);d["version"]=FIRMWARE_VERSION;d["active"]=view.active;d["busy"]=view.busy;d["generation"]=view.generation;d["discardedBytes"]=view.discarded;
    Snapshot &production=webRequestSnapshot;readSnapshot(production);
    DiagnosticEngine::DebugOptions o=view.active?view.options:DiagnosticEngine::DebugOptions{};
    auto link=view.active?view.link:diagnosticLink(production.config);
    if(!view.active){const auto &p=profiles::get(production.config.profile);o.profile=p.id;o.probeAddress=p.probe.address;o.probeWords=p.probe.words;o.energyAddress=p.energy.address;o.ratioAddress=p.ratios;o.energyScale=p.energy.scale;o.rx=PIN_RX;o.tx=PIN_TX;o.dir=PIN_RS485_DE;o.manualDirection=production.config.direction==DIRECTION_MANUAL;}
    JsonObject settings=d["settings"].to<JsonObject>();
    settings["stopBits"]=link.stops;settings["profile"]=profiles::get(o.profile).key;settings["slave"]=link.id;settings["baud"]=link.baud;settings["parity"]=String(link.parity);settings["rx"]=o.rx;settings["tx"]=o.tx;
    settings["dir"]=o.dir;settings["direction"]=o.manualDirection?"manual":"auto";settings["timeout"]=o.responseMs;settings["gap"]=o.gapMs;settings["settle"]=o.settleUs;
    settings["probe"]=o.probeAddress;settings["words"]=o.probeWords;settings["status"]=view.active?view.status:production.modbusStatus;
    const auto &e=view.evidence;JsonObject counts=d["evidence"].to<JsonObject>();
    counts["requests"]=e.requests;counts["rxBytes"]=e.rxBytes;counts["passiveBytes"]=e.passiveBytes;counts["preTxBytes"]=e.staleBytes;counts["busBusy"]=e.busBusy;counts["data"]=e.data;counts["exceptions"]=e.exceptions;counts["echoes"]=e.echoes;counts["echoPrefixes"]=e.echoPrefixes;counts["crcBad"]=e.crcBad;counts["shortFrames"]=e.shortFrames;counts["wrongFrames"]=e.wrongFrames;counts["overflows"]=e.overflows;counts["timeouts"]=e.timeouts;counts["localErrors"]=e.txErrors;counts["energyOK"]=e.energyOK;counts["energyBad"]=e.energyBad;counts["aborted"]=e.aborted;
    sendJson(200,d);
  });
  server.on("/api/storage/retry",HTTP_POST,[]{
    if(!authorizePost())return;
    Snapshot &s=webRequestSnapshot;readSnapshot(s);
    if(storageFormatBusy(s)){jsonReply(409,"LittleFS format is pending or running","storage_busy");return;}
    if(fsOK){jsonReply(409,"LittleFS is already mounted","storage_already_mounted");return;}
    if(!storagePartition()){
      jsonReply(409,"Storage partition is missing: check flashed partition table","storage_partition_missing");return;
    }
    Command cmd{};cmd.type=RETRY_STORAGE;enqueueCommand(cmd);
  });
  server.on("/api/storage/format",HTTP_POST,[]{
    if(!authorizePost())return;
    Snapshot &s=webRequestSnapshot;readSnapshot(s);
    if(storageFormatBusy(s)){jsonReply(409,"LittleFS format is pending or running","storage_busy");return;}
    if(server.arg("confirm")!="FORMAT"){jsonReply(400,"Type FORMAT to confirm erasing LittleFS archives","confirmation_required");return;}
    if(fsOK){jsonReply(409,"LittleFS is already mounted","storage_already_mounted");return;}
    if(!storagePartition()){
      jsonReply(409,"Storage partition is missing: check flashed partition table","storage_partition_missing");return;
    }
    if(!storage::formatEligible(s.storageRetryResult,storageNoSuperblock)){
      jsonReply(409,"Retry mounting LittleFS before requesting a format","storage_probe_required");return;
    }
    Command cmd{};cmd.type=FORMAT_STORAGE;enqueueCommand(cmd);
  });
  server.on("/api/storage/inspect",HTTP_GET,[]{
    if(!requestedByAddress())return;
    if(server.arg("token")!=apiToken){jsonReply(403,"Session expired. Reload this page.","invalid_token");return;}
    Snapshot &s=webRequestSnapshot;readSnapshot(s);
    if(storageFormatBusy(s)){jsonReply(409,"LittleFS format is pending or running","storage_busy");return;}
    const auto *partition=storagePartition();
    if(!partition){jsonReply(409,"Storage partition is missing: check flashed partition table","storage_partition_missing");return;}
    if(xSemaphoreTake(fsMutex,pdMS_TO_TICKS(100))!=pdTRUE){jsonReply(409,"Storage is busy","storage_busy");return;}
    // A retry can temporarily mount LittleFS even when fsOK is false.
    if(fsOK||esp_littlefs_mounted(storage::PARTITION_LABEL)){
      xSemaphoreGive(fsMutex);
      jsonReply(409,"LittleFS is already mounted","storage_already_mounted");return;
    }
    storage::Inspection report;
    const uint32_t started=millis();
    uint32_t sectorsRead=0;
    const bool ok=storage::inspectPartition(partition->address,partition->size,[&](size_t offset,uint8_t *bytes,size_t length){
      if(uint32_t(millis()-started)>=2000)return false;
      if((++sectorsRead&15u)==0){esp_task_wdt_reset();vTaskDelay(1);}
      return esp_partition_read(partition,offset,bytes,length)==ESP_OK;
    },report);
    xSemaphoreGive(fsMutex);
    if(!ok){jsonReply(500,"Could not read the storage partition","storage_inspect_failed");return;}
    JsonDocument d;
    JsonObject geometry=d["partition"].to<JsonObject>();
    geometry["address"]=partition->address;geometry["size"]=partition->size;
    d["erasedSectors"]=report.erasedSectors;d["programmedSectors"]=report.programmedSectors;
    if(report.programmedSectors)d["firstProgrammedOffset"]=report.firstProgrammedOffset;
    else d["firstProgrammedOffset"]=nullptr;
    char block0[2*storage::INSPECT_PREFIX_BYTES+1],block1[2*storage::INSPECT_PREFIX_BYTES+1];
    storage::encodeInspectPrefix(report.block0,block0);storage::encodeInspectPrefix(report.block1,block1);
    d["block0"]=block0;d["block1"]=block1;d["looksLike"]=report.looksLike();d["superblockErased"]=report.superblockErased;
    sendJson(200,d);
  });
  server.on("/api/crash",HTTP_GET,[]{
    if(!admitRead())return;
    JsonDocument d;addCrashJSON(d.to<JsonObject>(),true);sendJson(200,d);
  });
  // The raw dump holds RAM contents (task stacks, possibly credentials in
  // transit). It leaves the station only through the protected AP, whose password
  // is published, so a person at the unit must also press USER.
  server.on("/api/crash/download",HTTP_POST,[]{
    if(!authorizePost())return;
    if(!requestFromProtectedAP()){jsonReply(403,"Connect to the station access point to download the crash dump","ap_required");return;}
    if(!crashSummary.present){jsonReply(404,"No crash dump is stored","crash_absent");return;}
    if(!oledOK){jsonReply(409,"The station has no display. Read the crash dump over USB","crash_display");return;}
    const uint32_t client=ipv4(server.client().remoteIP());
    const bool waiting=approval.open()&&approvesDump&&dumpDownload.asked(client);
    if(!waiting&&!dumpDownload.allows(monotonicMs(),client)){
      if(!approval.ask(millis(),DUMP_SUBJECT)){jsonReply(409,"The OLED shows another question. Try again in a minute","approval_busy");return;}
      approvesDump=true;dumpDownload.askedBy(client);
    }
    JsonDocument d;d["message"]="Press USER at the station within 60 seconds";d["code"]="crash_press";
    d["address"]=ipv4Address(client).toString();sendJson(202,d,false);
  });
  server.on("/api/crash/download",HTTP_GET,[]{
    if(!admitRead())return;
    if(server.arg("token")!=apiToken){jsonReply(403,"Session expired. Reload this page.","invalid_token");return;}
    if(!requestFromProtectedAP()){jsonReply(403,"Connect to the station access point to download the crash dump","ap_required");return;}
    if(!crashSummary.present){jsonReply(404,"No crash dump is stored","crash_absent");return;}
    const uint32_t client=ipv4(server.client().remoteIP());
    if(!dumpDownload.allows(monotonicMs(),client)){
      if(approval.open()&&approvesDump&&dumpDownload.asked(client))jsonReply(202,"Press USER at the station within 60 seconds","crash_press");
      else jsonReply(403,"The download was not approved with USER","crash_refused");
      return;
    }
    const auto *partition=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_COREDUMP,nullptr);
    size_t address=0,size=0,partitionOffset=0;
    if(!partition||esp_core_dump_image_get(&address,&size)!=ESP_OK||
       !crash::imagePartitionOffset(address,size,partition->address,partition->size,partitionOffset)){
      jsonReply(409,"Crash dump could not be located","crash_unreadable");return;
    }
    uint8_t chunk[1024];
    const size_t firstSize=size<sizeof(chunk)?size:sizeof(chunk);
    if(esp_partition_read(partition,partitionOffset,chunk,firstSize)!=ESP_OK){
      jsonReply(409,"Crash dump could not be read","crash_unreadable");return;
    }
    char name[64];snprintf(name,sizeof(name),"attachment; filename=\"coredump-%s.bin\"",crashSummary.elfSha[0]?crashSummary.elfSha:"unknown");
    server.sendHeader("Content-Disposition",name);server.sendHeader("Cache-Control","no-store");
    server.setContentLength(size);server.send(200,"application/octet-stream","");
    for(size_t offset=0;offset<size;){
      const size_t length=size-offset<sizeof(chunk)?size-offset:sizeof(chunk);
      if(offset&&esp_partition_read(partition,partitionOffset+offset,chunk,length)!=ESP_OK)break;
      server.sendChunk(reinterpret_cast<const char*>(chunk),length);offset+=length;
      esp_task_wdt_reset();
      if(!server.client().connected())break;
    }
  });
  server.on("/api/crash/erase",HTTP_POST,[]{
    if(!authorizePost())return;
    if(!requestFromProtectedAP()){jsonReply(403,"Connect to the station access point to erase the crash dump","ap_required");return;}
    if(server.arg("confirm")!="erase"){jsonReply(400,"Confirm erasing the crash dump","confirmation_required");return;}
    if(!crashSummary.present){jsonReply(404,"No crash dump is stored","crash_absent");return;}
    if(esp_core_dump_image_erase()!=ESP_OK){jsonReply(500,"Crash dump erase failed","crash_erase_failed");return;}
    crashSummary=crash::Summary{};dumpDownload.end();jsonReply(200,"Crash dump erased","crash_erased");
  });
  server.on("/api/device/restart",HTTP_POST,[]{
    if(!authorizePost())return;
    if(server.arg("confirm")!="restart"){jsonReply(400,"Confirm the restart","confirmation_required");return;}
    Snapshot &s=webRequestSnapshot;readSnapshot(s);
    static flow_meter::RestartRequest request;
    if(request.held(flowReader(s),s.utc,s.gasHourPending,uint64_t(esp_timer_get_time()/1000))){jsonReply(409,"A scheduled meter capture is protected. Retry in a minute","restart_checkpoint_window");return;}
    if(uxQueueMessagesWaiting(commandQueue)||s.completedCommand!=acceptedCommand){jsonReply(409,"Queued commands are still running. Retry shortly","restart_commands_pending");return;}
    jsonReply(202,"Restarting","restart_queued");
    restartRequestedAt=millis();
    restartRequested=true;
  });
  server.on("/api/diagnostic",HTTP_POST,[]{
    if(!authorizePost())return;
    Snapshot &s=webRequestSnapshot;readSnapshot(s);
    if(!powerReader(s)){jsonReply(409,"Select Power meter before using this control","power_reader_required");return;}
    String line=server.arg("command");
    if(!line.length()||line.length()>95){jsonReply(400,"Use one ASCII command, at most 95 characters","invalid_diagnostic_command");return;}
    for(size_t i=0;i<line.length();++i)if(line[i]<32||line[i]>126){jsonReply(400,"One printable ASCII command per request","invalid_diagnostic_command");return;}
    if(line=="x"||line=="stop"||line=="resume"){
      DiagnosticStop stop;stop.action=line=="resume"?2:1;stop.generation=++diagnosticInputGeneration;xQueueOverwrite(diagnosticStopQueue,&stop);jsonReply(202,"Stop/resume queued","accepted");return;
    }
    if((s.scan.phase==SCAN_RUNNING||s.discoveryRunning)&&line!="status"&&line!="report"&&line!="help"&&line!="discoveryreport"&&line!="plan show"&&line!="compare"){jsonReply(409,"Cancel active discovery or scan first","scan_busy");return;}
    if(!reserveDiagnosticLog()){jsonReply(503,"Not enough memory for the diagnostic log. Close other dashboard tabs and retry.","low_memory");return;}
    DiagnosticInput input;input.generation=diagnosticInputGeneration;strlcpy(input.line,line.c_str(),sizeof(input.line));
    if(xQueueSend(diagnosticInputQueue,&input,0)==pdTRUE)jsonReply(202,"Diagnostic command queued. Recording will pause","accepted");else jsonReply(503,"Diagnostic queue full","queue_busy");
  });
  server.on("/api/trace",HTTP_GET,[]{
    if(!admitRead())return;
    JsonDocument d;JsonArray frames;
    uartHistory.readTrace([&](const TraceInfo &trace){
      d.clear();d["version"]=FIRMWARE_VERSION;d["generation"]=trace.generation;d["active"]=trace.active;
      d["count"]=trace.count;d["capacity"]=TRACE_CAPACITY;d["txPin"]=PIN_TX;d["rxPin"]=PIN_RX;
      frames=d["frames"].to<JsonArray>();
    },[&](const TraceFrame &frame){
      JsonObject row=frames.add<JsonObject>();
      row["atMs"]=frame.atMs;row["baud"]=frame.baud;row["parity"]=String(frame.parity);
      row["slave"]=frame.slave;row["address"]=frame.address;row["words"]=frame.words;row["attempt"]=frame.attempt;
      row["diagnostic"]=frame.diagnostic;row["incomplete"]=frame.incomplete;row["stopBits"]=frame.stopBits;row["discovery"]=frame.discovery;row["profile"]=observedProfileKey(frame.profile);row["scan"]=frame.scan;row["overflow"]=frame.overflow;row["result"]=traceResultName(frame.result);
      row["tx"]=hexFrame(frame.tx,sizeof(frame.tx));row["rx"]=hexFrame(frame.rx,frame.size);
      row["rxBytes"]=frame.size;
    });
    sendJson(200,d);
  });
  server.on("/api/trace/start",HTTP_POST,[]{
    if(!authorizePost())return;
    if(uartHistory.tracing()){jsonReply(409,"A raw capture is already running","trace_busy");return;}
    Command c{};c.type=START_TRACE;enqueueCommand(c);
  });
  server.on("/api/trace/stop",HTTP_POST,[]{if(!authorizePost())return;Command c{};c.type=STOP_TRACE;enqueueCommand(c);});
  server.on("/api/led",HTTP_POST,[]{
    if(!authorizePost())return;
    jsonReply(409,"RGB controls are unavailable on Heltec V3.4","led_unavailable");
  });
  server.on("/api/display",HTTP_POST,[]{
    if(!authorizePost())return;uint32_t seconds=0;
    if(!parseNumber(server.arg("idleSeconds"),seconds)||seconds>3600||(seconds>0&&seconds<10)){jsonReply(400,"Choose 0 or 10 to 3600 idle seconds","invalid_display");return;}
    Command c{};c.type=SET_DISPLAY;c.display.idleSeconds=uint16_t(seconds);
    if(server.hasArg("startupSound")){
      const String sound=server.arg("startupSound");
      if(sound!="0"&&sound!="1"){jsonReply(400,"Choose whether to play the startup sound","invalid_display");return;}
      c.startupSoundSupplied=true;c.display.startupSound=sound=="1";
    }
    enqueueCommand(c);
  });
  server.on("/api/network/scan",HTTP_GET,[]{
    if(!requestedByAddress())return;
    JsonDocument d;d["ageMs"]=wifiScan.finished?uint32_t(millis()-wifiScan.finished):0;d["generation"]=wifiScan.generation;d["attempts"]=wifiScan.attempts;d["error"]=jsonText(wifiScan.error);d["driverCode"]=wifiScan.driverCode;d["elapsedMs"]=uint32_t((wifiScan.running?millis():wifiScan.finished)-wifiScan.started);d["phase"]=wifiScan.running?"scanning":wifiScan.failed?"failed":wifiScan.generation?"ready":"idle";
    JsonArray rows=d["networks"].to<JsonArray>();for(uint8_t i=0;i<wifiScan.count;++i){const WiFiEntry &e=wifiScan.rows[i];JsonObject row=rows.add<JsonObject>();row["ssid"]=jsonText(e.ssid);row["rssi"]=e.rssi;row["channel"]=e.channel;row["open"]=e.auth==WIFI_AUTH_OPEN;row["supported"]=supportedWiFiAuth(e.auth);row["security"]=e.auth==WIFI_AUTH_WPA2_ENTERPRISE?"wpa2-enterprise":e.auth==WIFI_AUTH_OPEN?"open":e.auth==WIFI_AUTH_WPA_PSK?"wpa-personal":e.auth==WIFI_AUTH_WPA2_PSK?"wpa2-personal":e.auth==WIFI_AUTH_WPA_WPA2_PSK?"wpa-mixed":e.auth==WIFI_AUTH_WPA3_PSK?"wpa3-personal":e.auth==WIFI_AUTH_WPA2_WPA3_PSK?"wpa2-wpa3-personal":"unsupported";}
    sendJson(200,d);
  });
  server.on("/api/network/scan",HTTP_POST,[]{
    if(!authorizePost())return;
    if(wifiScan.running){jsonReply(202,"Wi-Fi scan is running","wifi_scanning");return;}
    if(!startWiFiScan()){jsonReply(409,"Wait briefly before retrying the Wi-Fi scan","wifi_scan_busy");return;}
    jsonReply(202,"Wi-Fi scan started","wifi_scanning");
  });
  server.on("/api/network",HTTP_POST,[]{
    if(!authorizePost()||!webMemoryReady())return;
    if(networkPending||networkAwaitingSave||peerSavePending||wifiScan.running){jsonReply(409,"Network change is still pending","network_pending");return;}
    String mode=server.arg("mode"),ssid=server.arg("ssid"),password=server.arg("password");
    if(mode!="ap"&&mode!="client"&&mode!="dual"){jsonReply(400,"Choose an available Wi-Fi mode","invalid_network");return;}
    Command c{};c.type=SET_NETWORK;c.network=activeNetwork;
    String ap=server.arg("apIP");if(ap.length()&&(strlen(ap.c_str())!=ap.length()||!parseAPAddress(ap.c_str(),c.network.apIP))){jsonReply(400,"Choose a private IPv4 host address for the AP","invalid_ap_ip");return;}c.network.mode=mode=="ap"?NETWORK_AP:mode=="client"?NETWORK_CLIENT:NETWORK_DUAL;
    std::unique_ptr<NetworkCAInput> caStage; // allocated only for an uploaded certificate
    if(c.network.mode!=NETWORK_AP){
      if(ssid.length()>32||strlen(ssid.c_str())!=ssid.length()||password.length()>64||strlen(password.c_str())!=password.length()){jsonReply(400,"SSID or password length is invalid","invalid_network");return;}
      String auth=server.arg("auth");if(!auth.length())auth=server.arg("open")=="1"?"open":"personal";
      if(auth!="open"&&auth!="personal"&&auth!="peap"){jsonReply(400,"Choose a supported authentication mode","invalid_network");return;}
      c.network.auth=auth=="peap"?NETWORK_PEAP:auth=="open"?NETWORK_OPEN:NETWORK_PERSONAL;strlcpy(c.network.ssid,ssid.c_str(),sizeof(c.network.ssid));
      if(c.network.auth==NETWORK_PEAP){
        String pin=server.arg("pinServer");
        if(server.hasArg("pinServer")&&pin!="0"&&pin!="1"){jsonReply(400,"Choose a valid Enterprise server trust mode","invalid_enterprise");return;}
        c.network.pinServer=pin=="1";
        const bool reuseLogin=server.arg("keepEnterprise")=="1"&&activeNetwork.auth==NETWORK_PEAP&&ssid==activeNetwork.ssid;
        const bool newSecrets=server.arg("username").length()||server.arg("eapPassword").length()||server.arg("identity").length()||server.arg("ca").length();
        if((!apOK||server.client().localIP()!=WiFi.softAPIP())&&
           (!reuseLogin||newSecrets||c.network.pinServer!=activeNetwork.pinServer)){jsonReply(403,"Open the recovery AP address to install Enterprise credentials. An unchanged saved login can be retried through either interface.","enterprise_ap_required");return;}
        memset(c.network.password,0,sizeof(c.network.password));
        if(server.arg("keepEnterprise")=="1"&&activeNetwork.auth==NETWORK_PEAP&&ssid==activeNetwork.ssid){}
        else{
          auto copyField=[](const String &value,char *target,size_t capacity){if(value.length()>=capacity||strlen(value.c_str())!=value.length())return false;strlcpy(target,value.c_str(),capacity);return true;};
          if(!copyField(server.arg("username"),c.network.username,sizeof(c.network.username))||!copyField(server.arg("eapPassword"),c.network.eapPassword,sizeof(c.network.eapPassword))){jsonReply(400,"EAP identity, username or password exceeds 127 bytes","invalid_enterprise");return;}
          if(server.arg("autoIdentity")=="1")memset(c.network.identity,0,sizeof(c.network.identity));
          else if(server.arg("identity").length()){if(!copyField(server.arg("identity"),c.network.identity,sizeof(c.network.identity))){jsonReply(400,"EAP identity exceeds 127 bytes","invalid_enterprise");return;}}
          else if(activeNetwork.auth!=NETWORK_PEAP||ssid!=activeNetwork.ssid)memset(c.network.identity,0,sizeof(c.network.identity));
        }
        String name=server.arg("serverName");if(name.length()>=sizeof(c.network.serverName)||strlen(name.c_str())!=name.length()){jsonReply(400,"Enter the RADIUS certificate name supplied by IT","invalid_enterprise");return;}strlcpy(c.network.serverName,name.c_str(),sizeof(c.network.serverName));
        String ca=server.arg("ca");
        if(c.network.pinServer&&(ca.length()||server.arg("keepCA")=="1")){
          jsonReply(400,"Choose leaf certificate pinning or a custom CA","invalid_enterprise_ca");return;
        }
        if(ca.length()){
          if(ca.length()>NETWORK_CA_MAX||strlen(ca.c_str())!=ca.length()||!validateEnterpriseCA(ca.c_str(),c.network.caHash)){jsonReply(400,"Upload a valid PEM CA certificate or chain up to 4096 bytes","invalid_enterprise_ca");return;}
          caStage.reset(new (std::nothrow) NetworkCAInput());
          if(!caStage){jsonReply(503,"Not enough memory. Close other dashboard tabs and retry.","low_memory");return;}
          ++networkCAToken;if(!networkCAToken)++networkCAToken;c.caToken=networkCAToken;caStage->token=c.caToken;memcpy(caStage->pem,ca.c_str(),ca.length()+1);
        }else if(server.arg("keepCA")=="1"){
          if(activeNetwork.auth!=NETWORK_PEAP||ssid!=activeNetwork.ssid||!hasCustomNetworkCA(activeNetwork)){jsonReply(400,"There is no saved CA for this SSID","invalid_enterprise_ca");return;}
        }else memset(c.network.caHash,0,sizeof(c.network.caHash)); // SDK public CA bundle.
      }else{
        clearEnterprise(c.network);
        if(c.network.auth==NETWORK_OPEN)memset(c.network.password,0,sizeof(c.network.password));
        else if(server.arg("keep")=="1"&&activeNetwork.auth==NETWORK_PERSONAL&&ssid==activeNetwork.ssid&&activeNetwork.password[0]){}
        else if(password.length())strlcpy(c.network.password,password.c_str(),sizeof(c.network.password));
        else{jsonReply(400,"Enter a password or explicitly choose an open network","invalid_network");return;}
      }
    }
    if(c.network.mode!=NETWORK_AP&&c.network.auth==NETWORK_PEAP&&server.arg("keepEnterprise")=="1"&&
       !canReuseEnterprise(activeNetwork,c.network)){jsonReply(400,"Re-enter credentials when changing Enterprise server trust","enterprise_reenter_credentials");return;}
    const bool newEapFields=server.arg("username").length()||server.arg("eapPassword").length()||
                            server.arg("identity").length()||server.arg("ca").length();
    if(!peapProvisioningAllowed(activeNetwork,c.network,server.arg("keepEnterprise")=="1",newEapFields)){
      // Reuse of a legacy name-less profile is a recovery-only exception.
      // Never allow newly supplied PEAP credentials to disable RADIUS name matching.
      jsonReply(400,"New Enterprise logins require the exact RADIUS certificate DNS name supplied by IT. Open Advanced Wi-Fi settings; unchanged saved logins can still be retried.","invalid_enterprise");
      return;
    }
    if(!validNetwork(c.network)){jsonReply(400,"Check the selected network authentication fields","invalid_network");return;}
    if(c.caToken){
      NetworkCAInput *staged=caStage.get();
      if(xQueueSend(networkCAQueue,&staged,0)!=pdTRUE){jsonReply(409,"Certificate provisioning is still pending","network_pending");return;}
      caStage.release(); // the mailbox owns it now
    }
    uint32_t previous=acceptedCommand;enqueueCommand(c);
    if(acceptedCommand!=previous){networkAwaitingSave=true;networkCommand=acceptedCommand;}
    else if(c.caToken)takeNetworkCA();
  });
  server.on("/api/network/approve-peer",HTTP_POST,[]{
    if(!authorizePost())return;
    if(!apOK||server.client().localIP()!=WiFi.softAPIP()){
      jsonReply(403,"Open the recovery AP to approve the RADIUS certificate","enterprise_ap_required");return;
    }
    // Without a display a press would answer a question that nobody can read.
    if(!oledOK){jsonReply(409,"The station has no display. Enter the login with its fingerprint over USB","enterprise_peer_display");return;}
    const auto candidate=peerCandidate();
    char fingerprint[65];formatCAHash(candidate.hash,fingerprint);
    // The password of the access point is published, so this request alone proves nothing.
    if(!candidate.present()||server.arg("fingerprint")!=fingerprint){
      jsonReply(409,"Refresh the dashboard and confirm the displayed fingerprint","enterprise_peer_retry");return;
    }
    if(!approval.ask(millis(),networkAttempt.id)){jsonReply(409,"The OLED shows another question. Try again in a minute","approval_busy");return;}
    approvesDump=false;
    jsonReply(202,"Press USER at the station within 60 seconds","enterprise_peer_press");
  });
  server.on("/api/meter-source",HTTP_POST,[]{
    if(!authorizePost())return;
    Command c{};c.type=SET_METER_SOURCE;
    Snapshot &s=webRequestSnapshot;
    if(!readSnapshot(s)){jsonReply(409,"Waiting for meter settings","invalid_meter_source");return;}
    c.source=s.source;
    const String mode=server.arg("mode");
    if(mode=="flow")c.source.source=flow_meter::FLOW;
    else if(mode=="power")c.source.source=flow_meter::POWER;
    else {jsonReply(400,"Choose a valid meter mode","invalid_meter_source");return;}
    if(!parseFlowSettings(c.source)){
      jsonReply(400,"Invalid meter mode settings","invalid_meter_source");return;
    }
    enqueueCommand(c);
  });
  server.on("/api/config",HTTP_POST,[]{
    // The request handler runs inside server.handleClient() on loopTask.
    if(!authorizePost())return;Snapshot &s=webRequestSnapshot;readSnapshot(s);
    if(s.diagnosticActive){jsonReply(409,"Resume measurement before changing saved settings","diagnostic_busy");return;}
    if(s.scan.phase==SCAN_RUNNING){jsonReply(409,"Cancel the scan before changing the connection","scan_busy");return;}
    uint32_t slave=0,baud=0;String parity=server.arg("parity");
    if(!parseNumber(server.arg("slave"),slave)||!parseNumber(server.arg("baud"),baud)||slave<1||slave>247||parity.length()!=1){jsonReply(400,"Invalid serial settings","invalid_config");return;}
    Command c{};c.type=SET_CONFIG;c.config.profile=s.config.profile;
    if(server.hasArg("profile")&&!profiles::parse(server.arg("profile").c_str(),c.config.profile)){jsonReply(400,"Unknown meter profile","invalid_config");return;}
    c.config.slave=slave;c.config.baud=baud;c.config.parity=parity[0];
    String direction=server.arg("direction");if(direction!="manual"&&direction!="auto"){jsonReply(400,"Choose manual or automatic direction","invalid_config");return;}c.config.direction=direction=="manual"?DIRECTION_MANUAL:DIRECTION_AUTO;
    if(!validSettings(c.config)){jsonReply(400,"Unsupported baud rate or parity","unsupported_serial");return;}enqueueCommand(c);
  });
  server.on("/api/scan/start",HTTP_POST,[]{
    if(!authorizePost())return;Snapshot &s=webRequestSnapshot;readSnapshot(s);
    if(s.diagnosticActive){jsonReply(409,"Resume measurement before starting production scan","diagnostic_busy");return;}
    if(s.scan.phase==SCAN_RUNNING){jsonReply(409,"A scan is already running","scan_running_error");return;}
    uint32_t first=0,last=0;
    if(!parseNumber(server.arg("first"),first)||!parseNumber(server.arg("last"),last)||first<1||last>247||first>last){jsonReply(400,"Use IDs 1-247, with first ID <= last ID","invalid_scan_range");return;}
    Command c{};c.type=START_SCAN;c.first=first;c.last=last;
    uint32_t address=profiles::get(s.config.profile).probe.address,words=profiles::get(s.config.profile).probe.words;
    if(server.hasArg("address")&&!parseNumber(server.arg("address"),address)){jsonReply(400,"Invalid probe address","invalid_diagnostic_command");return;}
    if(server.hasArg("words")&&!parseNumber(server.arg("words"),words)){jsonReply(400,"Invalid word count","invalid_diagnostic_command");return;}
    if(address>65535||words<1||words>3||address+words>65536){jsonReply(400,"Probe outside supported register bounds","invalid_diagnostic_command");return;}
    String mode=server.arg("mode");if(mode.length()&&mode!="current"&&mode!="matrix"){jsonReply(400,"Invalid scan mode","invalid_diagnostic_command");return;}
    c.currentOnly=mode=="current";c.address=address;c.words=words;enqueueCommand(c);
  });
  server.on("/api/scan/cancel",HTTP_POST,[]{if(!authorizePost())return;Command c{};c.type=CANCEL_SCAN;enqueueCommand(c);});
  server.on("/api/scan/apply",HTTP_POST,[]{
    if(!authorizePost())return;Snapshot &s=webRequestSnapshot;readSnapshot(s);
    if(s.diagnosticActive){jsonReply(409,"Resume measurement before applying production settings","diagnostic_busy");return;}
    if(s.scan.phase!=SCAN_FOUND){jsonReply(409,"No scan result is available","no_scan_result");return;}
    Command c{};c.type=APPLY_SCAN;enqueueCommand(c);
  });
  server.on("/api/time",HTTP_POST,[]{
    // WebServer runs on core 0, one request at a time. Keep the large status
    // snapshot off loopTask's limited stack during an RTC update.
    if(!authorizePost())return;Snapshot &s=webRequestSnapshot;readSnapshot(s);if(s.diagnosticActive){jsonReply(409,"Resume measurement before setting RTC","diagnostic_busy");return;}uint32_t epoch=0;
    if(!parseNumber(server.arg("epoch"),epoch)||!validClockEpoch(epoch,LOCAL_OFFSET)){jsonReply(400,"Time must be within 2024-2099","invalid_time");return;}
    if(!protectsRecordedDay(epoch,LOCAL_OFFSET,fmax(s.day.number,fmax(s.captures.number,s.capturePending.number)))&&
       !clockRecoveryAllowed(epoch,LOCAL_OFFSET,s.day,s.captures,s.capturePending,
                             iot::readStatus().lastAckDay)){
      jsonReply(409,"Protected readings or pending archives prevent clock rollback","backward_date");return;
    }
    Command c{};c.type=SET_TIME;c.epoch=epoch;enqueueCommand(c);
  });
  server.on("/api/mute",HTTP_POST,[]{if(!authorizePost())return;Command c{};c.type=TOGGLE_MUTE;enqueueCommand(c);});
  server.on("/api/history",HTTP_GET,[]{
    if(!admitRead())return;
    Snapshot &s=webRequestSnapshot;readSnapshot(s);JsonDocument d;JsonArray a=d.to<JsonArray>();
    bool captures=server.arg("kind")=="checkpoints";
    bool locked=fsOK&&xSemaphoreTake(fsMutex,pdMS_TO_TICKS(100))==pdTRUE;
    for(uint32_t n=captures?s.captures.number:s.day.number,k=0;n&&k<ARCHIVE_HISTORY_DAYS;--n,++k){
      bool exists=captures?(n==s.captures.number||n==s.capturePending.number||(locked&&(LittleFS.exists(capturePath(n))||LittleFS.exists(capturePath(n)+".bak")))):(locked&&(LittleFS.exists(dayPath(n))||LittleFS.exists(dayPath(n)+".bak")));
      if(exists){JsonObject row=a.add<JsonObject>();row["day"]=n;row["date"]=dateForDay(n);}
    }
    if(locked)xSemaphoreGive(fsMutex);
    sendJson(200,d);
  });
  server.on("/api/checkpoints",HTTP_GET,[]{
    if(!admitRead())return;
    Snapshot &s=webRequestSnapshot;readSnapshot(s);uint32_t day=s.captures.number;
    if(server.hasArg("day")&&!parseNumber(server.arg("day"),day)){jsonReply(400,"Invalid checkpoint date","invalid_archive_date");return;}
    if(!day||day>s.captures.number||s.captures.number-day>=ARCHIVE_HISTORY_DAYS){jsonReply(404,"Checkpoint record is not available","archive_missing");return;}
    CaptureDay record;bool durable=true,archived=true;
    if(day==s.captures.number){record=s.captures;durable=s.captureDurable;archived=s.captureArchiveOK;}
    else if(day==s.capturePending.number){record=s.capturePending;archived=false;}
    else if(!readCaptureFile(day,record)){jsonReply(404,"Checkpoint record is not available","archive_missing");return;}
    server.sendHeader("Cache-Control","no-store");
    if(server.arg("format")=="csv"){server.sendHeader("Content-Disposition","attachment; filename=meter-checkpoints-"+dateForDay(day)+".csv");server.send(200,"text/csv; charset=utf-8",csvCaptures(record));return;}
    JsonDocument d;addCaptureJSON(d.to<JsonObject>(),record,durable,archived,s.captureBacklog);sendJson(200,d,false);
  });
  server.on("/api/export",HTTP_GET,[]{
    if(!admitRead())return;
    Snapshot &s=webRequestSnapshot;readSnapshot(s);uint32_t day=s.day.number;
    if(server.hasArg("day")&&!parseNumber(server.arg("day"),day)){jsonReply(400,"Invalid archive date","invalid_archive_date");return;}
    if(!day||day>s.day.number||s.day.number-day>=ARCHIVE_HISTORY_DAYS){jsonReply(404,"Archive is not available","archive_missing");return;}
    server.sendHeader("Content-Disposition","attachment; filename=meter-"+dateForDay(day)+".csv");
    server.sendHeader("Cache-Control","no-store");
    if(day==s.day.number){server.send(200,"text/csv; charset=utf-8",csvDay(s.day));return;}
    if(!fsOK||xSemaphoreTake(fsMutex,pdMS_TO_TICKS(100))!=pdTRUE){jsonReply(503,"Storage is not available","storage_unavailable");return;}
    String p=dayPath(day);if(!LittleFS.exists(p))p+=".bak";
    File f=LittleFS.open(p,"r");
    // Copy small bounded CSV under lock; never keep FS locked for a slow client.
    String csv;if(f&&f.size()<8192)csv=f.readString();if(f)f.close();xSemaphoreGive(fsMutex);
    if(csv.length())server.send(200,"text/csv; charset=utf-8",csv);else jsonReply(404,"Archive is not available","archive_missing");
  });
  // Website typefaces (SIL OFL 1.1) served from flash, outside the HTML gzip budget.
  for(const auto &font:web_fonts::ALL){
    const web_fonts::Font *f=&font;
    server.on(f->path,HTTP_GET,[f]{
      server.sendHeader("Cache-Control","public, max-age=31536000, immutable");
      server.send_P(200,"font/woff2",reinterpret_cast<PGM_P>(f->data),f->size);
    });
  }
  server.onNotFound([]{jsonReply(404,"Address not found","not_found");});server.begin();
}

Debouncer userButton;
bool waitForUserRelease=false;
uint8_t page=0,slotPage=0;uint32_t lastPaint=0;
void drawGasHours(const flow_meter::HourlyHistory &history){
  constexpr unsigned hours=24,first=flow_meter::HISTORY_HOURS-hours;
  if(!history.end){oled.println("RTC: SET VIA WEB");return;}
  double maximum=0;
  for(unsigned i=first;i<flow_meter::HISTORY_HOURS;++i)
    if(history.present&(uint64_t(1)<<i))maximum=fmax(maximum,history.consumption[i]);
  oled.drawFastHLine(3,49,122,SSD1306_WHITE);
  for(unsigned i=first;i<flow_meter::HISTORY_HOURS;++i){
    if(!(history.present&(uint64_t(1)<<i)))continue;
    const int height=maximum>0?int(30*history.consumption[i]/maximum)+1:1;
    oled.fillRect(4+5*(i-first),49-height,3,height,SSD1306_WHITE);
  }
  oled.setCursor(3,54);
  oled.print("Last 24 h WIB / Nm3");
}

void drawApproval(uint32_t now){
  if(approvesDump){
    // Another person on the access point can ask first, so the page shows its own address to compare.
    oled.println("DOWNLOAD CORE DUMP?\n\nAsked by address");oled.println(ipv4Address(dumpDownload.client()).toString());
    oled.println("Same on your page?");
  }
  else{
    // The first 16 digits, as on the page. Fewer could be imitated with a searched certificate.
    char digits[65];formatCAHash(peerCandidate().hash,digits);
    oled.println("APPROVE LOGIN SERVER?");
    oled.setTextSize(2);
    for(unsigned row=0;row<2;++row){oled.setCursor(10,13+17*row);oled.printf("%.4s %.4s",digits+8*row,digits+8*row+4);}
  }
  oled.setTextSize(1);oled.setCursor(0,48);oled.println("Tap USER:   yes");
  oled.printf("Hold USER:  no   %2lus",(unsigned long)approval.secondsLeft(now));
  oled.display();
  approval.painted(millis());
}
void drawOLED(const Snapshot &s) {
  if(!oledOK)return;
  oled.clearDisplay();oled.setTextColor(SSD1306_WHITE);oled.setTextSize(1);oled.setCursor(0,0);
  if(approval.open()){drawApproval(millis());return;}
  const bool gas=flowReader(s);
  const char *titles[]={"MIDEA | ENERGY","MORNING CAPTURES","EVENING CAPTURES","WI-FI / LORA","DIAGNOSTICS"};
  const char *title=gas&&page==0?"GAS TURBINE FLOW":gas&&page==1?"HOURLY CONSUMPTION":titles[page];
  if(gas&&s.gasAlarms){
    static const char *const alarmTitles[]={"ALARM: LOW PRESSURE","ALARM: HIGH PRESSURE","ALARM: HIGH FLOW","ALARM: LINK LOST"};
    for(unsigned i=0;i<flow_meter::ALARM_COUNT;++i)
      if(s.gasAlarms&(1u<<i)){title=alarmTitles[i];break;}
  }
  oled.println(title);oled.drawLine(0,11,127,11,SSD1306_WHITE);oled.setCursor(0,16);
  if(page==0){
    if(flowReader(s)){
      if(s.gas.fresh(millis())&&isfinite(s.gas.sample.standard)){
        String value(s.gas.sample.standard,2);
        oled.setTextSize(value.length()>10?1:2);oled.println(value);oled.setTextSize(1);oled.print("Nm3/h");
      }else oled.println("Waiting for gas flow");
    }else if(s.haveEnergy){String v=String(s.energy,2);oled.setTextSize(v.length()>10?1:2);oled.println(v);oled.setTextSize(1);oled.print("kWh | ");oled.println(profiles::get(s.config.profile).name);}else oled.println("Waiting for meter");
    oled.setCursor(0,45);if(s.rtc){DateTime t(s.utc+uint32_t(millis()-s.utcSampleMs)/1000+LOCAL_OFFSET);char b[25];snprintf(b,sizeof(b),"%02u:%02u:%02u WIB",t.hour(),t.minute(),t.second());oled.println(b);}else oled.println("RTC: SET VIA WEB");
    oled.setCursor(98,45);oled.print((flowReader(s)?s.gas.fresh(millis()):s.online)?"OK":"OFF");
    oled.setCursor(0,56);oled.print(preferredAddress().length()?preferredAddress():"WIFI CONNECTING");
  }else if(gas&&page==1){
    drawGasHours(s.gasHistory);
  }else if(page==1||page==2){
    unsigned i=(page==1?0:5)+slotPage%5;const auto &point=s.captures.points[i];unsigned minute=CAPTURE_MINUTES[i];char label[24];snprintf(label,sizeof(label),"%s %02u:%02u",s.captures.number?dateForDay(s.captures.number).c_str():"---- -- --",minute/60,minute%60);oled.println(label);
    oled.setTextSize(2);oled.setCursor(0,29);if(point.status==CAPTURE_RECORDED){String value=String(point.energy,3);if(value.length()>10)oled.setTextSize(1);oled.print(value);}else oled.print("--.---");
    oled.setTextSize(1);oled.setCursor(0,49);if(point.status==CAPTURE_RECORDED){oled.print(captureClock(point.capturedUTC));oled.print(s.captureDurable?" saved":" UNSAVED");oled.setCursor(0,57);oled.print(profiles::get(point.source.profile).name);}else oled.print(captureStatusCode(point.status));
  }else if(page==3){
    const auto lora=readLoRaView();
    oled.print("STA ");oled.println(stationReady()?WiFi.localIP().toString():"--");
    oled.print("AP  ");oled.println(apOK?WiFi.softAPIP().toString():"--");
    oled.print("LoRa ");oled.println(!lora.settings.enabled?"OFF":!lora.available?"NOT READY":lora.paired?"PAIRED":"WAITING FOR ACK");
    oled.setCursor(0,56);oled.print("Setup via dashboard");
  }else{
    if(s.diagnosticActive){oled.println("UART DIAGNOSTICS");oled.println("Recording paused");oled.println("Resume via web");oled.display();return;}
    oled.print("CRC:");oled.print(s.crcErrors);oled.print(" T/O:");oled.println(s.timeouts);
    oled.print("Time:");oled.print(s.clockSource==ClockSource::RTC?"RTC":s.clockSource==ClockSource::NTP?"NTP":"NONE");oled.print(" FS:");oled.println(s.storage?"OK":"ERR");
    oled.print("ID:");const Settings activeSerial=gas?flowSerial(s.source):s.config;
    oled.print(activeSerial.slave);oled.print(" ");oled.print(activeSerial.baud);oled.println(activeSerial.parity);
    oled.println(s.muted?"ALARM MUTED":"ALARM ENABLED");oled.println(gas?flow_meter::PROFILE_NAME:profiles::get(s.config.profile).name);
  }
  oled.display();
}
void drawIdleFrame(uint32_t now){
  uint16_t frame=idleScreen.frame(now,OLED_FRAME_COUNT,OLED_FRAME_PERIOD_MS);if(frame==lastIdleFrame)return;
  if(!oledOK)return;
  static uint8_t bitmap[1024];
  if(loadOLEDFrame(frame,bitmap)){oled.clearDisplay();oled.drawBitmap(0,0,bitmap,OLED_FRAME_WIDTH,OLED_FRAME_HEIGHT,SSD1306_WHITE);oled.display();lastIdleFrame=frame;}
}
uint32_t showBootArtwork(){
  if(oledOK){
    oled.clearDisplay();
    // Lopaka/U8g2 XBMP and Adafruit drawXBitmap share the same LSB-first format.
    // Preserve the supplied placement and let GFX clip to the rotated 128x64 panel.
    oled.drawXBitmap(OLED_BOOT_X,OLED_BOOT_Y,oledBootBitmap(),OLED_BOOT_WIDTH,OLED_BOOT_HEIGHT,SSD1306_WHITE);
    oled.display();
  }
  return millis(); // Hold from completed display transfer, not from reset.
}
void holdBootArtwork(uint32_t started){
  if(!oledOK)return;
  while(uint32_t(millis()-started)<OLED_BOOT_SPLASH_MS)delay(5);
}
void bootAnimation() {
  uint32_t start=millis();
  while(millis()-start<1500){
    uint32_t t=millis()-start;
    if(oledOK){oled.clearDisplay();oled.setTextColor(SSD1306_WHITE);oled.setTextSize(1);oled.setCursor(15,7);oled.print("MIDEA ENGINEERING");oled.setTextSize(2);oled.setCursor(18,24);oled.print("ENERGY");
      int x=105;oled.drawLine(x,19,x-10,33,SSD1306_WHITE);oled.drawLine(x-10,33,x+1,33,SSD1306_WHITE);oled.drawLine(x+1,33,x-9,46,SSD1306_WHITE);oled.drawRect(10,53,108,6,SSD1306_WHITE);oled.fillRect(12,55,(t*104)/1500,2,SSD1306_WHITE);oled.display();}
    delay(35);
  }
}
// Crash forensics. The summary is copied once in setup() and later changed
// only by the AP-only erase route, both on the loopTask. Core 1 writes the boot
// history once and then publishes it through bootHistoryReady.
crash::Summary crashSummary;
crash::BootHistory bootHistory;
std::atomic<bool> bootHistoryReady{false};
uint8_t bootResetReason=0;
static RTC_NOINIT_ATTR crash::RetainedRun retainedRun;
static crash::PreviousRun previousRun;
static bool previousRunPresent=false;

static void sampleRunHeap(){
  static uint32_t lastSample=0,lastLog=0;
  const uint32_t now=millis();
  if(uint32_t(now-lastSample)<1000)return;
  lastSample=now;
  crash::PreviousRun run;
  run.uptime=uint32_t(esp_timer_get_time()/1000000);
  run.heapFree=ESP.getFreeHeap();
  run.heapMin=heap::lifetimeMinimum();
  run.heapLargest=ESP.getMaxAllocHeap();
  run.apClients=apOK?WiFi.softAPgetStationNum():0;
  run.lastApiId=server.lastApiId();
  crash::encodeRun(run,retainedRun);
  if(uint32_t(now-lastLog)>=60000){
    lastLog=now;
    const heap::Room main=heap::mainRam();
    const heap::Counters heavy=heap::counters();
    Serial.printf("[Heap] free=%lu min=%lu largest=%lu main_free=%lu main_min=%lu main_largest=%lu ap_clients=%u uptime=%lu\n",
                  (unsigned long)run.heapFree,(unsigned long)run.heapMin,(unsigned long)run.heapLargest,
                  (unsigned long)main.free,(unsigned long)heap::lifetimeMainMinimum(),(unsigned long)main.largest,
                  unsigned(run.apClients),(unsigned long)run.uptime);
    // Free heap and largest block around the last request of each class. min=0
    // means that another request was being observed at the time.
    const auto footprint=[](const char *name,const heap::Footprint &f){
      if(f.count)Serial.printf("[HeapUse] %s count=%lu free=%lu->%lu largest=%lu->%lu min=%lu least=%lu main_min=%lu main_least=%lu\n",name,
        (unsigned long)f.count,(unsigned long)f.before.free,(unsigned long)f.after.free,
        (unsigned long)f.before.largest,(unsigned long)f.after.largest,(unsigned long)f.lowest,(unsigned long)f.least,
        (unsigned long)f.mainLowest,(unsigned long)f.mainLeast);
    };
    footprint("https",heavy.tls);footprint("page",heavy.web);
    if(heavy.tlsLowHeap||heavy.tlsBusy||heavy.tlsRescue||heavy.webLowHeap||heavy.webBusy)
      Serial.printf("[HeapUse] refused https_low=%lu https_busy=%lu page_low=%lu page_busy=%lu rescue=%lu\n",
        (unsigned long)heavy.tlsLowHeap,(unsigned long)heavy.tlsBusy,(unsigned long)heavy.webLowHeap,
        (unsigned long)heavy.webBusy,(unsigned long)heavy.tlsRescue);
  }
}
void readCrashSummary(){
  crashSummary=crash::Summary{};
  const esp_err_t check=esp_core_dump_image_check();
  crashSummary.checkCode=int32_t(check);
  if(check!=ESP_OK)return; // ESP_ERR_NOT_FOUND / ESP_ERR_INVALID_SIZE: nothing stored
  size_t address=0,size=0;
  if(esp_core_dump_image_get(&address,&size)!=ESP_OK||!size)return;
  crashSummary.present=true;crashSummary.size=uint32_t(size);
  // The SDK summary is large; keep it off static RAM and copy what matters.
  auto *summary=static_cast<esp_core_dump_summary_t*>(malloc(sizeof(esp_core_dump_summary_t)));
  if(summary&&esp_core_dump_get_summary(summary)==ESP_OK){
    crashSummary.summaryValid=true;
    strlcpy(crashSummary.task,summary->exc_task,sizeof(crashSummary.task));
    crash::copyElfPrefix(summary->app_elf_sha256,sizeof(summary->app_elf_sha256),crashSummary.elfSha);
    char runningElf[17]={};
    esp_app_get_elf_sha256(runningElf,sizeof(runningElf));
    crashSummary.elfMatch=crash::compareElfPrefixes(crashSummary.elfSha,runningElf);
    crashSummary.pc=summary->exc_pc;crashSummary.cause=summary->ex_info.exc_cause;crashSummary.vaddr=summary->ex_info.exc_vaddr;
    const uint32_t depth=summary->exc_bt_info.depth<16?summary->exc_bt_info.depth:16;
    for(uint32_t i=0;i<depth;++i)crashSummary.backtrace[i]=summary->exc_bt_info.bt[i];
    crashSummary.depth=uint8_t(depth);crashSummary.backtraceCorrupted=summary->exc_bt_info.corrupted;
  }
  free(summary);
  if(esp_core_dump_get_panic_reason(crashSummary.reason,sizeof(crashSummary.reason))!=ESP_OK)crashSummary.reason[0]=0;
  for(char &c:crashSummary.reason)if(c&&(c<32||c>126))c='?';
}
// Core 1 only: Preferences belong to the acquisition task.
void recordBootHistory(){
  crash::BootHistory history;
  uint8_t bytes[crash::HISTORY_BYTES]={};
  if(nvsOK&&prefs.getBytesLength("boot_hist")==sizeof(bytes)&&prefs.getBytes("boot_hist",bytes,sizeof(bytes))==sizeof(bytes))
    crash::decodeHistory(bytes,sizeof(bytes),history); // a damaged record restarts the history
  history.push(bootResetReason,crashSummary.present);
  crash::encodeHistory(history,bytes);
  if(nvsOK&&prefs.putBytes("boot_hist",bytes,sizeof(bytes))!=sizeof(bytes))Serial.println("[Boot] Boot history write failed");
  bootHistory=history;bootHistoryReady.store(true,std::memory_order_release);
}
bool requestFromProtectedAP(){
  return apOK&&server.client().localIP()==WiFi.softAPIP();
}
void addCrashJSON(JsonObject d,bool history){
  d["resetReason"]=crash::resetReasonName(bootResetReason);
  d["abnormalReset"]=crash::abnormalReset(bootResetReason);
  d["coreDump"]=crashSummary.present;
  if(previousRunPresent){
    JsonObject run=d["previousRun"].to<JsonObject>();
    run["uptime"]=previousRun.uptime;
    run["heapFree"]=previousRun.heapFree;
    run["heapMin"]=previousRun.heapMin;
    run["heapLargest"]=previousRun.heapLargest;
    run["apClients"]=previousRun.apClients;
    run["lastApiId"]=previousRun.lastApiId;
    run["lastApiPath"]=crash::API_PATHS[previousRun.lastApiId];
  }
  if(history&&bootHistoryReady.load(std::memory_order_acquire)){
    d["boots"]=bootHistory.boots;
    JsonArray recent=d["recentResets"].to<JsonArray>();
    for(unsigned i=0;i<bootHistory.count;++i){
      JsonObject e=recent.add<JsonObject>();
      e["reason"]=crash::resetReasonName(bootHistory.entries[i].reason);e["coreDump"]=bootHistory.entries[i].coreDump==1;
    }
  }
  if(!crashSummary.present)return;
  JsonObject c=d["crash"].to<JsonObject>();
  c["size"]=crashSummary.size;c["task"]=jsonText(crashSummary.task);c["reason"]=jsonText(crashSummary.reason);c["elf"]=jsonText(crashSummary.elfSha);
  c["elfMatch"]=crash::elfMatchName(crashSummary.elfMatch);
  char hex[11];
  snprintf(hex,sizeof(hex),"0x%08lx",(unsigned long)crashSummary.pc);c["pc"]=hex;
  c["cause"]=crashSummary.cause;
  snprintf(hex,sizeof(hex),"0x%08lx",(unsigned long)crashSummary.vaddr);c["vaddr"]=hex;
  // One string ready for: xtensa-esp32s3-elf-addr2line -pfiaC -e firmware.elf <backtrace>
  char trace[16*11+1]={};size_t used=0;
  for(unsigned i=0;i<crashSummary.depth&&used+11<sizeof(trace);++i)
    used+=snprintf(trace+used,sizeof(trace)-used,"%s0x%08lx",i?" ":"",(unsigned long)crashSummary.backtrace[i]);
  c["backtrace"]=trace;c["backtraceCorrupted"]=crashSummary.backtraceCorrupted;
}

void setup() {
  // First action after reset: hold the low-level-triggered buzzer input at its
  // silent level. Before this line the pin floats (ESP32-S3 reset state).
  pinMode(PIN_BUZZER,OUTPUT);digitalWrite(PIN_BUZZER,buzzerSilentLevel()?HIGH:LOW);
  Serial.begin(115200); // UART0 via the CP2102. Never wait for a PC.
  Serial.printf("[Boot] Energy Station %s target=%s\n",FIRMWARE_VERSION,HARDWARE_TARGET);
  heap::bootStage("setup entry");
  bootResetReason=uint8_t(esp_reset_reason());
  previousRunPresent=crash::decodeRun(retainedRun,bootResetReason==ESP_RST_POWERON,previousRun);
  retainedRun.bytes[0]=0; // Do not attribute this sample to another boot if setup fails.
  // Every boot clears the record, so it is used at most once.
  NtpSync carriedNtp{};
  const bool ntpCarried=ntp_carry::take(ntpCarry,bootResetReason==ESP_RST_SW,esp_rtc_get_time_us(),
                                        esp_timer_get_time()/1000,LOCAL_OFFSET,carriedNtp);
  NtpSync candidate{};
  if(ntp_carry::take(ntpCandidateCarry,bootResetReason==ESP_RST_SW,esp_rtc_get_time_us(),
                     esp_timer_get_time()/1000,LOCAL_OFFSET,candidate))ntpFilter.resume(candidate); // before the tasks start
  readCrashSummary();
  Serial.printf("[Boot] reset=%s core_dump=%s\n",crash::resetReasonName(bootResetReason),crashSummary.present?"stored":"none");
  if(crashSummary.present)Serial.printf("[Boot] Stored dump task=%s pc=0x%08lx elf=%s match=%s\n",crashSummary.task,(unsigned long)crashSummary.pc,crashSummary.elfSha,crash::elfMatchName(crashSummary.elfMatch));
  if(previousRunPresent)
    Serial.printf("[Boot] Previous run uptime=%lu free=%lu min=%lu largest=%lu ap_clients=%u last_api=%u (%s)\n",
                  (unsigned long)previousRun.uptime,(unsigned long)previousRun.heapFree,
                  (unsigned long)previousRun.heapMin,(unsigned long)previousRun.heapLargest,
                  unsigned(previousRun.apClients),unsigned(previousRun.lastApiId),
                  crash::API_PATHS[previousRun.lastApiId]);
  uint8_t factoryMAC[6]={};esp_err_t identityResult=esp_efuse_mac_get_default(factoryMAC);
  if(identityResult!=ESP_OK)memset(factoryMAC,0,sizeof(factoryMAC));
  unitIdentity.initialize(factoryMAC,AP_FLEET_PREFIX,AP_SSID,AP_UNIQUE_NAME);
  if(identityResult!=ESP_OK||!unitIdentity.valid)Serial.println("[Boot] Factory identity unavailable. Verify unit identity before deployment");
  pinMode(PIN_RS485_DE,OUTPUT);digitalWrite(PIN_RS485_DE,LOW);
  // Inverted LEDC output for an active-low module: duty 0 is a steady HIGH
  // (silent) and a tone is still a 50 % square wave. If attaching or
  // inverting fails, release LEDC and hold the silent level instead.
  buzzerReady=ledcAttach(PIN_BUZZER,STARTUP_NOTES[0].hz,BUZZER_PWM_BITS)&&
              (!BUZZER_ACTIVE_LOW||ledcOutputInvert(PIN_BUZZER,true))&&ledcWrite(PIN_BUZZER,0);
  if(!buzzerReady){
    ledcDetach(PIN_BUZZER);pinMode(PIN_BUZZER,OUTPUT);digitalWrite(PIN_BUZZER,buzzerSilentLevel()?HIGH:LOW);
    Serial.println("[Boot] Buzzer PWM allocation failed; buzzer held silent");
  }
  pinMode(PIN_USER,INPUT_PULLUP);
  pinMode(PIN_LED,OUTPUT);digitalWrite(PIN_LED,LOW);
  // OLED on its own controller so a disconnected DS3231 cannot stall the display bus.
  pinMode(PIN_VEXT,OUTPUT);digitalWrite(PIN_VEXT,LOW);
  pinMode(PIN_OLED_RESET,OUTPUT);digitalWrite(PIN_OLED_RESET,LOW);
  delay(10);digitalWrite(PIN_OLED_RESET,HIGH);delay(10);
  if(Wire1.begin(PIN_OLED_SDA,PIN_OLED_SCL,100000)){
    Wire1.setTimeOut(40);
    Wire1.beginTransmission(OLED_ADDRESS);
    oledOK=Wire1.endTransmission()==0&&oled.begin(SSD1306_SWITCHCAPVCC,OLED_ADDRESS,false,false);
  }
  if(oledOK)oled.setRotation(OLED_ROTATE_180?2:0);
  uint32_t artworkStarted=showBootArtwork();
  heap::bootStage("display");
  i2cMutex=xSemaphoreCreateMutex();fsMutex=xSemaphoreCreateMutex();diagnosticViewMutex=xSemaphoreCreateMutex();
  snapshotQueue=xQueueCreate(1,sizeof(Snapshot));commandQueue=xQueueCreate(COMMAND_QUEUE_DEPTH,sizeof(Command));networkQueue=xQueueCreate(1,sizeof(NetworkUpdate));networkCAQueue=xQueueCreate(1,sizeof(NetworkCAInput*));networkEventQueue=xQueueCreate(16,sizeof(NetworkEvent));ntpClockQueue=xQueueCreate(1,sizeof(NtpSync));
  peerSaveQueue=xQueueCreate(1,sizeof(PeerSave));peerResultQueue=xQueueCreate(1,sizeof(PeerSaveResult));
  diagnosticInputQueue=xQueueCreate(16,sizeof(DiagnosticInput));diagnosticStopQueue=xQueueCreate(1,sizeof(DiagnosticStop));diagnosticViewQueue=xQueueCreate(1,sizeof(DiagnosticView));meterLabMutex=xSemaphoreCreateMutex();
  uartHistory.boot=esp_random();
  if(!i2cMutex||!fsMutex||!diagnosticViewMutex||!snapshotQueue||!commandQueue||!networkQueue||!networkCAQueue||!networkEventQueue||!ntpClockQueue||!peerSaveQueue||!peerResultQueue||!diagnosticInputQueue||!diagnosticStopQueue||!diagnosticViewQueue||!meterLabMutex){Serial.println("FATAL: RTOS allocation failed");delay(2000);ESP.restart();}
  heap::bootStage("queues");
  if(ntpCarried){
    xQueueOverwrite(ntpClockQueue,&carriedNtp);
    Serial.printf("[Clock] NTP clock carried over the restart, answer age=%lu s\n",
                  (unsigned long)(carriedNtp.ageMs(esp_timer_get_time()/1000)/1000));
  }
  holdBootArtwork(artworkStarted);bootAnimation();
  // Arduino starts loopTask unsubscribed. Both boot format paths run before
  // setup subscribes it below, so only the wrapper's IDLE0 handling is needed here.
  // Probe the station volume without formatting on a mount error.
  const esp_partition_t *fsPartition=storagePartition();
  fsOK=fsPartition&&LittleFS.begin(false);
  storageBootAction=fsOK?"mounted":fsPartition?"mount_failed":"partition_missing";
  // A full chip erase before flashing leaves the partition all 0xFF. That is not
  // a damaged filesystem: no byte can be lost, so initialise it automatically.
  // Any partition holding other bytes still needs the confirmed recovery path.
  if(!fsOK&&fsPartition){
    const auto probe=storage::probeErasedPartition(fsPartition->size,[&](size_t offset,uint8_t *bytes,size_t length){
      return esp_partition_read(fsPartition,offset,bytes,length)==ESP_OK;
    });
    if(probe==storage::ErasedProbe::Blank){
      LittleFS.end();
      fsOK=formatStoragePartition(fsPartition)&&LittleFS.begin(false);
      storageBootAction=fsOK?"initialized_blank_partition":"format_failed";
      Serial.printf("[Storage] Partition was fully erased; initialised LittleFS=%s\n",fsOK?"OK":"FAILED");
    }else if(probe==storage::ErasedProbe::ReadFailed){
      Serial.println("[Storage] Partition read failed. Preserving storage.");
    }else{
      // Read-only classification. Blocks 0 and 1 hold the LittleFS superblock
      // pair; when both are erased LittleFS cannot reach any other sector.
      storage::Inspection inspection;
      const bool inspected=storage::inspectPartition(fsPartition->address,fsPartition->size,[&](size_t offset,uint8_t *bytes,size_t length){
        return esp_partition_read(fsPartition,offset,bytes,length)==ESP_OK;
      },inspection);
      storageNoSuperblock=inspected&&inspection.noSuperblock();
      if(storageNoSuperblock){
        storageBootAction="no_superblock";
        Serial.printf("[Storage] No LittleFS superblock in blocks 0 and 1; %lu stray sector(s), first at offset 0x%lx. Format from the dashboard to initialise.\n",
          (unsigned long)inspection.programmedSectors,(unsigned long)inspection.firstProgrammedOffset);
      }else Serial.printf("[Storage] Partition contains programmed bytes (%s). Preserving storage.\n",
        inspected?inspection.looksLike():"inspection_failed");
    }
  }
  Serial.printf("[Storage] LittleFS mount=%s partition=%s bytes=%lu OLED=%s\n",
    fsOK?"OK":"FAILED",fsPartition?"present":"MISSING",
    (unsigned long)(fsPartition?fsPartition->size:0),oledOK?"present":"absent");
  if(!fsOK){
    Serial.println("[Storage] No data erased. Visit http://<ESP32-IP>/storage-recovery for safe diagnostics.");
    if(!fsPartition)Serial.println("[Storage] Partition missing; check flash layout. DO NOT format.");
    else Serial.println("[Storage] Mount failure does not prove empty storage. Back up recoverable data before formatting.");
  }
  // Press USER after reset, during the boot animation. GPIO0 is a boot strap.
  // Require a continuous five-second hold after the mount failure; release to cancel.
  if(!fsOK&&fsPartition&&digitalRead(PIN_USER)==LOW){
    if(oledOK){oled.clearDisplay();oled.setTextSize(1);oled.setCursor(0,0);oled.println("Storage not ready");oled.println("Hold USER for 5 sec");oled.println("ERASES LittleFS");oled.display();}
    Serial.println("[Storage] Physical ERASE request: hold USER (GPIO0) low for five seconds; release to cancel.");
    uint32_t t=millis(),lastSecond=0;
    while(digitalRead(PIN_USER)==LOW&&uint32_t(millis()-t)<5000){
      uint32_t elapsed=uint32_t(millis()-t)/1000;
      if(elapsed!=lastSecond){lastSecond=elapsed;Serial.printf("[Storage] Hold %lu/5 seconds\n",(unsigned long)elapsed);}
      delay(20);
    }
    if(uint32_t(millis()-t)>=5000&&digitalRead(PIN_USER)==LOW){
      Serial.println("[Storage] PHYSICAL HOLD CONFIRMED. Formatting LittleFS archives (NOT NVS).");
      waitForUserRelease=true;
      LittleFS.end();
      const bool formatted=formatStoragePartition(fsPartition);
      fsOK=formatted&&LittleFS.begin(false);
      storageBootAction=fsOK?"formatted_by_physical_hold":"format_failed";
      Serial.printf("[Storage] Format=%s mount=%s\n",formatted?"OK":"FAILED",fsOK?"OK":"FAILED");
    }else Serial.println("[Storage] Erase cancelled: no archive was formatted.");
  }
  if(!fsOK)Serial.println("[Storage] LittleFS history and delivery cursors unavailable. Headless recovery page remains available.");
  heap::bootStage("storage mounted");
  wifiScanDoneQueue=xQueueCreate(1,sizeof(WiFiScanDone));
  if(!wifiScanDoneQueue){Serial.println("FATAL: cannot allocate Wi-Fi scan mailbox");delay(1000);ESP.restart();}
  WiFi.onEvent([](WiFiEvent_t type,WiFiEventInfo_t info){
    if(type!=ARDUINO_EVENT_WIFI_STA_DISCONNECTED&&type!=ARDUINO_EVENT_WIFI_STA_CONNECTED&&type!=ARDUINO_EVENT_WIFI_STA_GOT_IP&&type!=ARDUINO_EVENT_WIFI_STA_LOST_IP)return;
    NetworkEvent event;event.type=type;event.at=millis();
    if(type==ARDUINO_EVENT_WIFI_STA_DISCONNECTED){
      event.reason=info.wifi_sta_disconnected.reason;
      memcpy(event.ssid,info.wifi_sta_disconnected.ssid,
             std::min(size_t(info.wifi_sta_disconnected.ssid_len),sizeof(event.ssid)-1));
    }
    if(type==ARDUINO_EVENT_WIFI_STA_CONNECTED)memcpy(event.ssid,info.wifi_sta_connected.ssid,std::min(size_t(info.wifi_sta_connected.ssid_len),sizeof(event.ssid)-1));
    if(xQueueSend(networkEventQueue,&event,0)!=pdTRUE)++networkEventDrops;
  });
  WiFi.onEvent([](WiFiEvent_t,WiFiEventInfo_t info){WiFiScanDone result;result.status=info.wifi_scan_done.status;result.atMs=millis();xQueueOverwrite(wifiScanDoneQueue,&result);},ARDUINO_EVENT_WIFI_SCAN_DONE);
  // Arduino 3.3 replaces the SDK Wi-Fi buffer counts with 32 dynamic RX buffers
  // (WiFiGeneric.cpp wifiLowLevelInit) unless the driver is already initialised, in
  // which case esp_wifi_init() returns ESP_OK to Arduino. That unbounded pool is the
  // suspected consumer of the heap HTTPS handshakes needed (field, 2026-12-03). Initialise
  // the driver first with Arduino's own values, capping only dynamic RX at the SDK's 12.
  if(Network.begin()){
    wifi_init_config_t wifiInit=WIFI_INIT_CONFIG_DEFAULT();
    wifiInit.static_tx_buf_num=0;wifiInit.dynamic_tx_buf_num=32;wifiInit.tx_buf_type=1;
    wifiInit.cache_tx_buf_num=4;wifiInit.static_rx_buf_num=4;
    wifiInit.dynamic_rx_buf_num=CONFIG_ESP_WIFI_DYNAMIC_RX_BUFFER_NUM;
    const esp_err_t wifiInitResult=esp_wifi_init(&wifiInit);
    Serial.printf("[WiFi] driver init dynamic RX %d: %s\n",wifiInit.dynamic_rx_buf_num,esp_err_to_name(wifiInitResult));
  }else Serial.println("[WiFi] network init failed; Arduino defaults apply");
  loadNtpServer();
  WiFi.persistent(false);
  if(!WiFi.setHostname(unitIdentity.hostname))Serial.println("[WiFi] Could not set station hostname");
  applyNetwork(NetworkSettings{});
  heap::bootStage("access point");
  char token[33];snprintf(token,sizeof(token),"%08lx%08lx%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random(),(unsigned long)esp_random(),(unsigned long)esp_random());apiToken=token;
  state.led=defaultLed();state.power=NAN;xQueueOverwrite(snapshotQueue,&state);
  initProcessMonitor();webSetup();
  heap::bootStage("web routes");
#if defined(STATION_STRESS)
  startStressHarness();
#endif
  esp_task_wdt_config_t wdt{};wdt.timeout_ms=8000;wdt.idle_core_mask=3;wdt.trigger_panic=true;if(esp_task_wdt_status(nullptr)==ESP_ERR_INVALID_STATE)esp_task_wdt_init(&wdt);else esp_task_wdt_reconfigure(&wdt);esp_task_wdt_add(nullptr);
  if(!initLoRaService())Serial.println("[LoRa] optional service allocation failed");
  if(!adaptive::initAdaptiveLoRa())Serial.println("[Adaptive-LoRa] queue allocation failed");
  iot::setSuspended(iot::websiteHeaderPresent()); // acquisition selects the boot path
  if(!iot::start(fsMutex,fsOK))Serial.println("[IoT] development uplink inactive: see /api/status");
  heap::bootStage("uplink task");
  if(xTaskCreatePinnedToCore(acquisition,"meter-acquisition",ACQUISITION_STACK,nullptr,2,&acquisitionTask,1)!=pdPASS){Serial.println("FATAL: cannot create acquisition task");delay(1000);ESP.restart();}
  heap::bootStage("acquisition task");
  Serial.printf("Midea Energy Station initialized. Unit: %s, AP: %s (%s), IP: %s, UI core: %d\n",unitIdentity.id,unitIdentity.apSSID,apOK?"ready":"retrying",WiFi.softAPIP().toString().c_str(),xPortGetCoreID());
}
void loop() {
  static uint32_t previousCycle=millis();uiCycleMs=millis()-previousCycle;previousCycle=millis();
  Snapshot &s=webRequestSnapshot;
  sampleRunHeap();
  esp_task_wdt_reset();server.handleClient();heap::leaveWeb();readSnapshot(s);tickNetwork();heap::setScanning(wifiScan.running);heap::setPeap(activeNetwork.mode!=NETWORK_AP&&activeNetwork.auth==NETWORK_PEAP);uint32_t now=millis();
  logStackMargins(now);
  if(transportRestartPending.load(std::memory_order_acquire)&&!restartRequested){
    restartRequestedAt=millis();restartRequested=true;
  }
  if(restartRequested&&adaptive::restartDelayElapsed(millis(),restartRequestedAt)){
    const NtpSync ntp=s.lastNtp; // the answer that was accepted
    const uint64_t nowMs=esp_timer_get_time()/1000;
    ntp_carry::store(s.ntpCandidate,nowMs,esp_rtc_get_time_us(),LOCAL_OFFSET,ntpCandidateCarry);
    if(ntp_carry::store(ntp,nowMs,esp_rtc_get_time_us(),LOCAL_OFFSET,ntpCarry))
      Serial.printf("[Clock] NTP clock kept over the restart, answer age=%lu s\n",(unsigned long)(ntp.ageMs(nowMs)/1000));
    Serial.println("[Boot] Controlled restart");ESP.restart();
  }
  digitalWrite(PIN_LED,(apOK||networkAttempt.stage==NetworkAttempt::ONLINE)?HIGH:LOW);
  // Copies only: the HTTP worker never touches UART, Preferences or capture tracker.
  static uint32_t lastIotPublish=0;
  static bool previousFlow=false;
  const bool gas=flowReader(s);
  if(gas!=previousFlow||uint32_t(now-lastIotPublish)>=(gas?200UL:2000UL)){
    previousFlow=gas;
    lastIotPublish=now;
    const bool fresh=powerReader(s)&&s.haveEnergy&&s.profileReady&&s.online&&!s.diagnosticActive&&!s.discoveryRunning&&
      s.scan.phase!=SCAN_RUNNING&&isfinite(s.energy)&&s.lastEnergyUTC&&uint32_t(now-s.lastGoodMs)<=15000;
    // The existing per-profile currentA register represents one measured channel.
    // It is not a phase sum or average; Habuer has no configured current register.
    const bool freshCurrent=iot::freshCurrent(fresh,s.config.profile,
                                              s.currentA,s.lastCurrentMs,now);
    iot::FlowInput flow;
    flow.active=gas;flow.sourceReady=s.sourceReady;
    flow.clockSampleMs=s.utcSampleMs;flow.clockRevision=s.clockRevision;
    if(gas){
      flow.sample=s.gas.sample;flow.receivedAtMs=s.gas.receivedAt;
      flow.samplePresent=!s.diagnosticActive&&s.gas.accepted;
      if(!s.diagnosticActive&&s.gas.fresh(now)){
        flow.capturedUTC=s.gas.capturedUTC;
        if(s.utc&&uint32_t(now-s.utcSampleMs)<5000)flow.queuedUTC=s.utc+uint32_t(now-s.utcSampleMs)/1000;
      }
      flow.archiveRevision=s.gasHistoryRevision;flow.archiveReady=s.gasArchiveUsable;
      flow.alarms=s.gasAlarms;
    }
    uint32_t tlsUTC=0;
    const bool tlsClockReady=networkClock(tlsUTC);
    const bool wifiUp=stationReady();
    iot::update(s.captures,s.capturePending,s.captureDurable,wifiUp,
                tlsClockReady,s.utc,s.lastEnergyUTC,fresh,s.energy,s.config.profile,
                freshCurrent,s.currentA,flow);
    const iot::Status uplink=iot::readStatus();
    adaptive::setAdaptiveHttpsHealthy(wifiUp&&tlsClockReady&&s.utc&&uplink.enabled&&
      (gas||uplink.archiveReady)&&uplink.readingClockSafe&&!uplink.profileBlocked&&
      adaptive::recentHttpsSuccess(uint64_t(esp_timer_get_time()/1000),uplink.lastSuccessMs,
                                  uplink.contactFailed||uplink.readingFailed));
  }
  const bool physicalReleased=digitalRead(PIN_USER)==HIGH;
  if(physicalReleased)waitForUserRelease=false;
  const bool released=physicalReleased||waitForUserRelease;
  IdleResult idle=idleScreen.poll(now,released?0:1,s.display.idleSeconds,oledOK&&!approval.open());
  if(idle.woke){page=0;lastIdleFrame=0xffff;lastPaint=now-300;}
  uint8_t event=userButton.update(released,now);
  if(approval.holdsButton()){
    const uint32_t subject=restartRequested?0:approvesDump?(crashSummary.present?DUMP_SUBJECT:0):peerCandidate().present()?networkAttempt.id:0;
    const auto answer=approval.poll(now,subject,!released,event);
    event=0; // no other use of the button while the question is open
    if(answer!=PressApproval::NONE){
      const bool yes=answer==PressApproval::YES;
      Serial.printf("[USER] %s %s\n",approvesDump?"core dump download":"certificate approval",yes?"confirmed with USER":"refused or expired");
      if(approvesDump){if(yes)dumpDownload.approve(monotonicMs());else dumpDownload.end();}
      else if(yes&&!queuePeerSave(peerCandidate()))Serial.println("[WiFi] certificate approval not saved, ask again");
      lastPaint=now-300;
    }
  }
  if(gas&&page==2)page=1;
  if(!idle.consume&&event==1){page=(page+1)%5;if(gas&&page==2)page=3;lastPaint=now-300;}
  if(!idle.consume&&event==2){
    if(!gas&&(page==1||page==2)){++slotPage;lastPaint=now-300;}
    else {Command c{};c.type=TOGGLE_MUTE;xQueueSend(commandQueue,&c,0);}
  }
  const bool gasAlarm=gas&&s.gasAlarms&&!s.diagnosticActive;
  const bool powerAlarm=!gas&&s.scan.phase!=SCAN_RUNNING&&!s.diagnosticActive&&!s.discoveryRunning&&
    esp_timer_get_time()>20000000&&(!s.online||(powerReader(s)&&(!s.rtc||!s.storage)));
  static BuzzerSequence buzzer;
  setBuzzerTone(buzzer.poll(now,s.displaySettingsLoaded,s.display.startupSound,s.muted,gasAlarm||powerAlarm));
  if(idle.sleeping&&!gasAlarm)drawIdleFrame(now);
  else if(now-lastPaint>=300){lastPaint=now;drawOLED(s);}
  delay(5); // Both idle tasks must run; Wi-Fi needs scheduler headroom.
}
