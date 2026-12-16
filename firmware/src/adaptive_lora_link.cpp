// SPDX-License-Identifier: GPL-3.0-only
// The core-0 worker owns the radio and crypto. Core 1 owns flash.
#include "adaptive_lora_link.h"
#include "adaptive_lora_sender.h"
#include <Arduino.h>
#include <esp_random.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
#include <atomic>
#include <new>
#include <optional>
#include "app/multiclient_link.h"
#include "app/nvs_config_store.h"
#include "app/payload_port.h"
#include "app/secure_link.h"
#include "common/radio/radio_driver.h"
#include "common/radio/sx1262_hardware.h"
#include <esp_heap_caps.h>

static_assert(adaptive_lora::multiclient::kWireVersion==7,"Adaptive-LoRa wire version must be 7");
static_assert(adaptive_lora::multiclient::kScheduleVersion==4,"Adaptive-LoRa schedule version must be 4");
static_assert(adaptive_lora::kDefaultPayloadCeiling==fort::lora_app::PAYLOAD_CEILING,
              "LoRa application payload ceiling must equal the gateway's default ceiling");

namespace fort { namespace adaptive {
namespace {
using namespace adaptive_lora;

constexpr uint32_t VIEW_PERIOD_MS=500, RADIO_RETRY_MS=30000;
constexpr UBaseType_t TASK_PRIORITY=5; // above loopTask and the HTTPS worker, below Wi-Fi
constexpr uint32_t TASK_STACK=12288;
constexpr uint32_t BEACON_SYNC_MS=35000; // two 15 s Beacon periods and a guard

std::atomic<uint32_t> pendingFloor{0};
AirtimeHandoff handoff;
static_assert(AirtimeHandoff::TOTAL_US<airtime_ledger::kFlashGapUs);
std::atomic<bool> waiverRequested{false};
QueueHandle_t offerQ=nullptr,resultQ=nullptr,viewQ=nullptr;
std::atomic<TaskHandle_t> worker{nullptr};
std::atomic<bool> httpsHealthy{false};
LinkView view{};

// Read-only view of the two blobs copied from NVS by core 1.
class MemoryConfigStorage final : public ConfigStorage {
 public:
  explicit MemoryConfigStorage(const BootConfig &boot):boot_(boot){}
  bool begin(const char *name,bool readOnly) override{
    if(open_)return false;
    if(!strcmp(name,"alora_ses")){open_=readOnly?3:4;return true;}
    if(!readOnly)return false;
    if(!strcmp(name,CONFIG_NAMESPACE))open_=1;
    else if(!strcmp(name,CREDENTIAL_NAMESPACE))open_=2;
    else return false;
    return true;
  }
  size_t getBytesLength(const char *key) override{const uint8_t *p;size_t n;return find(key,p,n)?n:0;}
  size_t getBytes(const char *key,void *bytes,size_t capacity) override{
    const uint8_t *p;size_t n;
    if(!bytes||!find(key,p,n)||capacity<n)return 0;
    memcpy(bytes,p,n);return n;
  }
  size_t putBytes(const char *key,const void *data,size_t size) override{
    // The link keeps the confirmed floor in RAM. Never acknowledge a queued
    // update as persistent. Core 1 verifies it outside radio deadlines.
    if(open_==4&&!strcmp(key,"floor")&&size==4)
      pendingFloor.store(lora::get32(static_cast<const uint8_t *>(data)));
    return 0;
  }
  void end() override{open_=0;}
 private:
  bool find(const char *key,const uint8_t *&p,size_t &n) const{
    if(open_==3&&!strcmp(key,"floor")){
      p=reinterpret_cast<const uint8_t *>(&boot_.floor);n=4;return true;
    }
    if(open_==1&&!strcmp(key,CONFIG_KEY)){p=boot_.device;n=sizeof(boot_.device);return true;}
    if(open_==2&&!strcmp(key,CREDENTIAL_KEY)){p=boot_.record;n=sizeof(boot_.record);return true;}
    return false;
  }
  const BootConfig &boot_;
  uint8_t open_=0;
};

// Same contract as upstream Esp32Firmware::startupEntropy, without
// bootloader_random_enable(): ESP-IDF forbids it while Wi-Fi runs, and this
// firmware starts Wi-Fi at boot, which is the condition under which
// esp_fill_random() draws from the hardware RNG with RF noise.
int entropy(void *,unsigned char *bytes,size_t size){
  esp_fill_random(bytes,size);
  for(size_t i=1;i<size;++i)if(bytes[i]!=bytes[0])return 0;
  return -1; // a stuck output is rejected, as upstream does
}
uint64_t nowUs(){return uint64_t(esp_timer_get_time());}
struct LastRx {
  bool seen=false;uint8_t length=0,type=0;uint16_t network=0,source=0,config=0,schedule=0;
  uint32_t boot=0,frame=0;float rssi=0,snr=0;
} lastRx;

BootConfig boot{};
// Shared upstream state (including Gateway history and the bounded
// log queue, the credential record). Allocated once, only when this stack is
// selected, so a wire-v1 station keeps its RAM for TLS and the dashboard.
struct Runtime {
  MemoryConfigStorage storage{boot};
  Sx1262Hardware hardware;
  RadioDriver radio{hardware};
  airtime_ledger::Transport<> transport{radio, nowUs};
  SerialLogger logger;
  SecureLink security;
  PayloadPort payload{}; // a client never receives application payloads
  std::optional<MulticlientLink> link;
};
Runtime *rt=nullptr;

void publish(){if(viewQ)xQueueOverwrite(viewQ,&view);}
void fail(uint8_t phase,const char *error,int16_t code=0){
  view.phase=phase;view.radioCode=code;
  strlcpy(view.error,error,sizeof(view.error));
  publish();
  if(*error)Serial.printf("[Adaptive] %s (%d)\n",error,int(code));
}
void post(uint32_t id,uint8_t outcome){
  if(!id)return;
  Result r;r.id=id;r.outcome=outcome;
  xQueueSend(resultQ,&r,0); // the only producer reserves space before removing an offer
}
uint8_t outcomeOf(PayloadResult result){
  switch(result){
    case PayloadResult::ACCEPTED:return RESULT_ACCEPTED;
    case PayloadResult::MISSING:return RESULT_MISSING;
    case PayloadResult::NOT_ADMITTED:return RESULT_NOT_ADMITTED;
    default:return RESULT_UNKNOWN;
  }
}

void rejectInactiveOffer(){
  Offer o;
  if(!uxQueueSpacesAvailable(resultQ))vTaskDelay(pdMS_TO_TICKS(VIEW_PERIOD_MS));
  else if(xQueueReceive(offerQ,&o,pdMS_TO_TICKS(VIEW_PERIOD_MS))==pdTRUE)post(o.id,RESULT_INACTIVE);
}
// Without a usable configuration or radio, answer every offer so core 1
// never waits forever, and keep the reason visible.
[[noreturn]] void idleForever(){
  worker.store(xTaskGetCurrentTaskHandle());
  for(;;){
    if(esp_task_wdt_status(nullptr)==ESP_OK)esp_task_wdt_reset();
    rejectInactiveOffer();
    view.httpsHealthy=httpsHealthy.load(std::memory_order_relaxed);
    view.stackHighWater=uxTaskGetStackHighWaterMark(nullptr);
    publish();
  }
}

[[noreturn]] void startupFailed(uint8_t phase,const char *error,int16_t code=0){
  memset(boot.record,0,sizeof(boot.record));
  if(boot.httpsFallback){
    delete rt;
    rt=nullptr;
    if(esp_task_wdt_status(nullptr)==ESP_OK)esp_task_wdt_delete(nullptr);
    view.startupFailed=true;
    fail(phase,error,code);
    vTaskDelete(nullptr);
  }
  fail(phase,error,code);
  idleForever();
}

// RadioLib may repeat chip detection ten times. Run only this bounded
// setup/recovery step at idle priority, outside the worker's 8 s subscription.
// Keep both idle tasks, the acquisition worker and the HTTP loop supervised.
int16_t probeRadio(RadioDriver &radio,const phy::RfSettings &rf,bool starting=false){
  const bool subscribed=esp_task_wdt_status(nullptr)==ESP_OK;
  if(subscribed&&esp_task_wdt_delete(nullptr)!=ESP_OK)return RADIOLIB_ERR_UNKNOWN;
  vTaskPrioritySet(nullptr,tskIDLE_PRIORITY);
  const int16_t result=radio.begin(rf);
  vTaskPrioritySet(nullptr,TASK_PRIORITY);
  if(esp_task_wdt_add(nullptr)!=ESP_OK){
    if(starting)startupFailed(LINK_RADIO_ERROR,"radio_watchdog_failed");
    fail(LINK_RADIO_ERROR,"radio_watchdog_failed");
    idleForever();
  }
  return result;
}

void run(void *){
  if(esp_task_wdt_add(nullptr)!=ESP_OK)startupFailed(LINK_RADIO_ERROR,"radio_watchdog_failed");
  view.started=true;
  auto &storage=rt->storage;auto &radio=rt->radio;auto &logger=rt->logger;
  auto &security=rt->security;auto &payload=rt->payload;auto &link=rt->link;
  auto &transport=rt->transport;auto &ledger=transport.ledger;
  DeviceConfig config{};
  const char *error=NvsConfigStore(storage).load(config);
  if(!error&&config.role!=DeviceRole::CLIENT)error="station_requires_client_role";
  if(!error)error=security.load(storage,config,entropy);
  airtime_ledger::Binding binding;
  memcpy(binding.credential.data(),boot.record,binding.credential.size());
  memset(boot.record,0,sizeof(boot.record)); // the upstream SecureLink keeps its own copy
  if(error)startupFailed(LINK_CONFIG_ERROR,error);
  view.population=security.population();
  const auto &profile=*regulatory::find(config.site.profile);
  const auto rules=regulatory::accessRules(profile,false);
  const uint64_t bootUs=nowUs();
  binding.profile=uint8_t(config.site.profile);
  binding.revision=config.site.revision;
  using airtime_ledger::Restore;
  ledger.configure(rules,binding,bootUs,boot.airtimeRead==Restore::RESTORED?&boot.airtime:nullptr,boot.airtimeRead);
  ledger.expectFrame(multiclient::clientFrameTxUs(config.payloadCeiling));
  const uint64_t chargeClearsUs=ledger.readyAtUs(bootUs);
  const uint64_t remaining=chargeClearsUs>bootUs?(chargeClearsUs-bootUs+999999)/1000000ULL:0;
  Serial.printf("[Adaptive] %s airtime ledger %s (%s), wait %lu s\n",
                regionalProfileName(config.site.profile),
                ledger.result()==Restore::RESTORED?"restored from flash":ledger.limited()?"fallback":"unlimited",
                airtime_ledger::restoreName(ledger.result()),(unsigned long)remaining);
  logger.begin(config);
  int16_t code=probeRadio(radio,config.rf,true);
  if(code&&boot.httpsFallback)startupFailed(LINK_RADIO_ERROR,"radio_init_failed",code);
  while(code){
    fail(LINK_RADIO_ERROR,"radio_init_failed",code);
    const uint32_t started=millis();
    while(uint32_t(millis()-started)<RADIO_RETRY_MS){
      esp_task_wdt_reset();
      rejectInactiveOffer();
    }
    code=probeRadio(radio,config.rf);
  }
  link.emplace(config,transport,logger,payload,security.population(),config.payloadCeiling,security,true);
  // Diagnostics may retain this handle. Publish it only after the startup
  // failure path can no longer delete the task.
  worker.store(xTaskGetCurrentTaskHandle());
  fail(LINK_SEARCHING,"");
  uint32_t inFlight=0,lastView=0,lastHeapLog=millis();
  uint64_t nextLeaseAttempt=0,nextCheckpoint=0,lastBeaconUs=0;
  uint32_t beaconSession=0,beaconFrame=0;
  bool checkpointOpen=false;
  const char *airtimeError="";
  int16_t restart=0;
  for(;;){
    esp_task_wdt_reset();
    const auto lease=handoff.poll(nowUs());
    if(lease==AirtimeHandoff::REQUESTED||lease==AirtimeHandoff::WRITING){
      vTaskDelay(1);
      continue;
    }
    if(lease!=AirtimeHandoff::IDLE){
      const bool verified=lease==AirtimeHandoff::VERIFIED;
      ledger.confirm(verified); // no-op for a wait checkpoint
      airtimeError=verified?"":lease==AirtimeHandoff::UNCLAIMED?"airtime_write_unclaimed":
          lease==AirtimeHandoff::EXPIRED?"airtime_write_timeout":"airtime_write_unverified";
      if(checkpointOpen)nextCheckpoint=nowUs()+(verified?60000000ULL:5000000ULL);
      else if(!verified)nextLeaseAttempt=nowUs()+1000000;
      checkpointOpen=false;
    }
    if(waiverRequested.exchange(false)){
      const bool ok=ledger.waive(nowUs());
      Serial.printf("[Adaptive] operator airtime waiver %s\n",ok?"applied":"refused (this boot already transmitted or no wait remains)");
      nextCheckpoint=0;
    }
    if(restart||!radio.healthy()){
      fail(LINK_RADIO_ERROR,restart?"radio_restart_failed":"radio_fault",restart);
      const uint32_t since=millis();
      while(uint32_t(millis()-since)<RADIO_RETRY_MS){
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(250));
      }
      // Keep the link, outstanding offer and airtime charges across restart.
      restart=probeRadio(radio,config.rf);
      if(!restart)link->radioRestarted();
      continue;
    }
    const RadioEvent event=transport.poll(nowUs());
    if(event.type==RadioEventType::RX_DONE){
      // Public header of the last received frame for the bench log; never payload or keys.
      lastRx.seen=true;lastRx.length=uint8_t(event.length);
      if(event.length>=26){
        const uint8_t *b=event.bytes;lastRx.type=b[3];
        lastRx.network=uint16_t(b[6]|b[7]<<8);lastRx.source=uint16_t(b[8]|b[9]<<8);
        lastRx.boot=uint32_t(b[12]|b[13]<<8|b[14]<<16|uint32_t(b[15])<<24);
        lastRx.frame=uint32_t(b[16]|b[17]<<8|b[18]<<16|uint32_t(b[19])<<24);
        lastRx.config=uint16_t(b[22]|b[23]<<8);lastRx.schedule=uint16_t(b[24]|b[25]<<8);
      }
      lastRx.rssi=event.rssi;lastRx.snr=event.snr;
    }
    // A later offer supersedes a snapshot or an abandoned stream. Never
    // change bytes between Request and the end of its authenticated turn.
    // Reserve a result slot for the current turn and one for a new offer.
    if(!payload.committed()&&uxQueueSpacesAvailable(resultQ)>1){
      Offer o;
      if(xQueueReceive(offerQ,&o,0)==pdTRUE){
        const SubmitResult submitted=o.length>kDefaultPayloadCeiling?SubmitResult::TOO_LARGE:
          payload.pending()?(payload.replace(o.bytes,o.length)?SubmitResult::QUEUED:SubmitResult::BUSY):
          payload.submit(o.bytes,o.length);
        if(submitted==SubmitResult::QUEUED){
          if(inFlight)post(inFlight,RESULT_INACTIVE);
          inFlight=o.id;++view.submitted;
        }
        else post(o.id,submitted==SubmitResult::TOO_LARGE||submitted==SubmitResult::INVALID_BYTES?
                      RESULT_TOO_LARGE:RESULT_INACTIVE);
      }
    }
    link->update(nowUs(),event,true);
    const uint64_t quietNow=nowUs();
    // A Request withheld for lack of a lease opens no local Grant or DATA
    // window. Refill then if the usual inter-frame quiet interval is short.
    const bool quiet=link->safeToRefreshDisplay(quietNow,airtime_ledger::kFlashGapUs)||
        (link->idleForDelivery()&&ledger.deferredForLease(quietNow));
    if(handoff.available()&&!radio.irqPending()){
      if(quietNow>=nextLeaseAttempt&&quiet&&ledger.prepare(quietNow,boot.airtime)){
        handoff.request(quietNow);
      }else if(quietNow>=nextCheckpoint&&link->safeToRefreshDisplay(quietNow,airtime_ledger::kFlashGapUs)&&
               ledger.checkpoint(quietNow,boot.airtime)){
        checkpointOpen=true;
        handoff.request(quietNow);
      }
    }
    if(inFlight&&!payload.pending()){
      const uint8_t outcome=outcomeOf(payload.result());
      if(outcome==RESULT_ACCEPTED)++view.accepted;
      else if(outcome==RESULT_MISSING)++view.missing;
      else if(outcome==RESULT_NOT_ADMITTED)++view.notAdmitted;
      else ++view.unknown;
      post(inFlight,outcome);
      inFlight=0;
    }
    logger.drain();
    const uint32_t now=millis();
    if(uint32_t(now-lastView)>=VIEW_PERIOD_MS){
      lastView=now;
      const uint64_t us=nowUs();
      const MulticlientTelemetry t=link->telemetry();
      const LinkFreshness fresh=t.freshness(us);
      // A Client hears authenticated Beacons long before its first Grant; the
      // upstream peer age only follows Grants and bitmaps.
      if(t.session&&(t.session!=beaconSession||t.frame!=beaconFrame)){
        beaconSession=t.session;beaconFrame=t.frame;lastBeaconUs=us;
        view.lastBeaconMs=us/1000;
      }
      view.beaconAgeMs=lastBeaconUs?uint32_t(std::min<uint64_t>((us-lastBeaconUs)/1000,UINT32_MAX)):UINT32_MAX;
      const bool synced=view.beaconAgeMs<=BEACON_SYNC_MS;
      view.phase=fresh==LinkFreshness::ONLINE||synced?LINK_ONLINE:
                 fresh==LinkFreshness::STALE||lastBeaconUs?LINK_STALE:LINK_SEARCHING;
      view.frame=t.frame;
      view.peerSeen=t.peer.seen;view.metrics=t.peer.metrics;
      view.peerAgeMs=t.peer.seen&&us>=t.peer.atUs?uint32_t(std::min<uint64_t>((us-t.peer.atUs)/1000,UINT32_MAX)):0;
      view.rssi=t.peer.rssi;view.snr=t.peer.snr;
      view.dataSf=t.lastDataSf;view.scheduleIssue=uint8_t(t.clientIssue);
      view.authDrops=t.authDrops;view.cryptoLate=t.cryptoLate;view.radioErrors=t.radioErrors;
      view.airtimeWaiting=t.airtimeWaiting;
      {
        const uint64_t ready=ledger.readyAtUs(us);
        view.airtimeLimited=ledger.limited();
        view.airtimeWaitS=ready==UINT64_MAX?UINT32_MAX:ready>us?uint32_t((ready-us+999999)/1000000ULL):0;
        view.airtimeCheckpoints=ledger.checkpoints();view.airtimeWaived=ledger.waived();
        view.transmissions=ledger.totals().transmissions;
      }
      view.logDropped=logger.dropped();
      view.payloadPending=payload.pending();
      view.httpsHealthy=httpsHealthy.load(std::memory_order_relaxed);
      view.stackHighWater=uxTaskGetStackHighWaterMark(nullptr);
      view.radioCode=0;
      strlcpy(view.error,*airtimeError?airtimeError:
          view.airtimeWaitS==UINT32_MAX?"airtime_frame_exceeds_budget":
          t.beaconMissedPeriods>=2?"gateway_beacon_timeout":"",sizeof(view.error));
      publish();
      // Bench evidence for heap headroom with Wi-Fi, HTTPS, dashboard and radio
      // active together. One bounded line every 30 s from this worker.
      if(uint32_t(now-lastHeapLog)>=30000){
        lastHeapLog=now;
        constexpr uint32_t heapCaps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
        const uint64_t waitS=view.airtimeWaitS;
        Serial.printf("[Adaptive] %s heap=%u/%u/%u stack=%u phase=%u frame=%lu floor=%lu airtime_s=%lu\n",
                      *view.error?view.error:"status",
                      unsigned(heap_caps_get_free_size(heapCaps)),unsigned(heap_caps_get_largest_free_block(heapCaps)),
                      unsigned(heap_caps_get_minimum_free_size(heapCaps)),unsigned(view.stackHighWater),
                      unsigned(view.phase),(unsigned long)view.frame,(unsigned long)security.sessionFloor(),(unsigned long)waitS);
        Serial.printf("[Adaptive] radio rx=%lu auth=%lu auth_drop=%lu stale=%lu radio_err=%lu submitted=%lu accepted=%lu\n",
                      (unsigned long)t.rxPackets,(unsigned long)t.authenticated,(unsigned long)t.authDrops,
                      (unsigned long)t.staleBeacons,(unsigned long)t.radioErrors,
                      (unsigned long)view.submitted,(unsigned long)view.accepted);
        if(lastRx.seen)
          Serial.printf("[Adaptive] last rx len=%u type=%u net=%u src=%u boot=%lu frame=%lu cfg=%u sched=%u rssi=%.1f snr=%.1f\n",
                        lastRx.length,lastRx.type,lastRx.network,lastRx.source,(unsigned long)lastRx.boot,
                        (unsigned long)lastRx.frame,lastRx.config,lastRx.schedule,lastRx.rssi,lastRx.snr);
      }
    }
    vTaskDelay(1); // 1 ms at CONFIG_FREERTOS_HZ=1000; DIO1 completion times are latched in the ISR
  }
}
} // namespace

const char *schedulerPreset(){
  return multiclient::schedulerRuleName(multiclient::kFirmwareSchedulerRule);
}
uint32_t requestedFloor(){return pendingFloor.load();}

const airtime_ledger::Record *claimAirtimeWrite(){
  return handoff.claim(nowUs())?&boot.airtime:nullptr;
}
void requestAirtimeWaiver(){waiverRequested.store(true);}
void finishAirtimeWrite(bool verified){
  handoff.finish(verified,nowUs());
}

bool initAdaptiveLoRa(){
  viewQ=xQueueCreate(1,sizeof(LinkView));
  if(!viewQ)return false;
  publish();
  return true;
}
bool configureAdaptiveLoRa(const BootConfig &config){
  static bool configured=false;
  if(configured||!viewQ)return false;
  configured=true;
  offerQ=xQueueCreate(1,sizeof(Offer));
  resultQ=xQueueCreate(2,sizeof(Result));
  auto releaseQueues=[](){
    if(offerQ)vQueueDelete(offerQ);
    if(resultQ)vQueueDelete(resultQ);
    offerQ=nullptr;resultQ=nullptr;
  };
  if(!offerQ||!resultQ){
    releaseQueues();
    fail(LINK_CONFIG_ERROR,"queue_allocation_failed");
    return false;
  }
  boot=config;
  constexpr uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
  Serial.printf("[Adaptive] runtime=%u queues=%u stack=%u free=%u largest=%u minimum=%u\n",
    unsigned(sizeof(Runtime)),unsigned(sizeof(Offer)+2*sizeof(Result)+sizeof(LinkView)),
    unsigned(TASK_STACK),unsigned(heap_caps_get_free_size(caps)),
    unsigned(heap_caps_get_largest_free_block(caps)),unsigned(heap_caps_get_minimum_free_size(caps)));
  rt=new (std::nothrow) Runtime;
  if(!rt){
    releaseQueues();
    memset(boot.record,0,sizeof(boot.record));
    fail(LINK_CONFIG_ERROR,"runtime_allocation_failed");
    return false;
  }
  if(xTaskCreatePinnedToCore(run,"adaptive-lora",TASK_STACK,nullptr,TASK_PRIORITY,nullptr,0)!=pdPASS){
    releaseQueues();memset(boot.record,0,sizeof(boot.record));
    delete rt;rt=nullptr;
    fail(LINK_CONFIG_ERROR,"task_allocation_failed");
    return false;
  }
  return true;
}
bool offerAdaptive(const Offer &offer){return offerQ&&xQueueSend(offerQ,&offer,0)==pdTRUE;}
bool takeAdaptiveResult(Result &result){return resultQ&&xQueueReceive(resultQ,&result,0)==pdTRUE;}
void setAdaptiveHttpsHealthy(bool healthy){httpsHealthy.store(healthy,std::memory_order_relaxed);}
LinkView readAdaptiveView(){
  LinkView copy;
  if(viewQ)xQueuePeek(viewQ,&copy,0);
  copy.httpsHealthy=httpsHealthy.load(std::memory_order_relaxed);
  return copy;
}
TaskHandle_t adaptiveTaskHandle(){return worker.load();}
const char *upstreamCommit(){return "c95ee94bd9d8a8faf2d600e053f406cc01cbeabe";}

}} // namespace fort::adaptive
