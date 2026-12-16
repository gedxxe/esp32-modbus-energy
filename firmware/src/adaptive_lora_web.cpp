// SPDX-License-Identifier: GPL-3.0-only
#include "adaptive_lora_web.h"
#include "adaptive_lora_profile.h"
#include "json_text.h"
#include "adaptive_lora_sender.h"
#include <esp_timer.h>
#include <string.h>

namespace fort {
namespace {
AdaptiveLoRaHooks hooks;

bool number(const String &s,uint32_t low,uint32_t high,uint32_t &out){
  if(!s.length()||s.length()>10)return false;
  uint64_t n=0;
  for(char c:s){if(c<'0'||c>'9')return false;n=n*10+unsigned(c-'0');}
  if(n<low||n>high)return false;
  out=uint32_t(n);return true;
}
const char *stackName(uint8_t stack){return stack==adaptive::STACK_ADAPTIVE?"adaptive":"v1";}
const char *policyName(uint8_t policy){
  return policy==adaptive::TELEMETRY_OFF?"off":policy==adaptive::TELEMETRY_ALWAYS?"always":"https_offline";
}
const char *phaseName(uint8_t phase){
  switch(phase){
    case adaptive::LINK_CONFIG_ERROR:return "config_error";
    case adaptive::LINK_RADIO_ERROR:return "radio_error";
    case adaptive::LINK_SEARCHING:return "searching";
    case adaptive::LINK_ONLINE:return "online";
    case adaptive::LINK_STALE:return "stale";
    default:return "off";
  }
}
const char *resultName(uint8_t result){
  switch(result){
    case adaptive::RESULT_ACCEPTED:return "accepted";
    case adaptive::RESULT_MISSING:return "missing";
    case adaptive::RESULT_UNKNOWN:return "unknown";
    case adaptive::RESULT_NOT_ADMITTED:return "not_admitted";
    case adaptive::RESULT_INACTIVE:return "inactive";
    case adaptive::RESULT_TOO_LARGE:return "too_large";
    default:return "none";
  }
}
} // namespace

void addAdaptiveLoRaJSON(JsonObject d,const adaptive::AdaptiveStatus &a,uint64_t lastHttpsSuccessMs){
  d["upstreamCommit"]=adaptive::upstreamCommit();
  d["clientPreset"]=adaptive::schedulerPreset();
  d["scheduleVersion"]=4;
  d["payloadCeiling"]=lora_app::PAYLOAD_CEILING;
  d["storedStack"]=stackName(a.storedStack);d["activeStack"]=stackName(a.bootStack);
  d["rebootRequired"]=a.storedStack!=a.bootStack||(a.bootStack==adaptive::STACK_ADAPTIVE&&a.credentialChanged);d["stackCorrupt"]=a.stackCorrupt;d["stackGeneration"]=a.stackGeneration;
  d["telemetryPolicy"]=policyName(a.policy);d["telemetryMinutes"]=a.minutes;
  d["active"]=a.active;d["sessionFloorPending"]=a.floorPending;
  JsonObject c=d["credential"].to<JsonObject>();
  c["stored"]=a.credentialStored;c["error"]=jsonText(a.credentialError);
  if(a.credentialStored){
    c["networkId"]=a.network;c["gatewayId"]=a.gateway;c["nodeId"]=a.node;c["registered"]=a.clients;
    char tag[9];snprintf(tag,sizeof(tag),"%08lx",(unsigned long)a.tag);c["tag"]=jsonText(tag);
  }
  JsonObject delivery=d["delivery"].to<JsonObject>();
  delivery["stream"]=a.stream==adaptive::STREAM_GAS?"gas_hourly":a.stream==adaptive::STREAM_POWER?"power_checkpoints":"none";
  delivery["cursorKnown"]=a.cursorKnown;
  if(a.cursorKnown){delivery["cursorDay"]=a.cursorDay;delivery["cursorIndex"]=a.cursorIndex;}
  delivery["pending"]=a.pending;delivery["waiting"]=a.waiting;
  if(a.pending){delivery["pendingKind"]=a.pendingKind?"telemetry":"durable";delivery["pendingDay"]=a.pendingDay;delivery["pendingIndex"]=a.pendingIndex;}
  delivery["offered"]=a.offered;delivery["accepted"]=a.accepted;delivery["retried"]=a.retried;
  delivery["telemetrySent"]=a.telemetrySent;delivery["telemetryDropped"]=a.droppedTelemetry;
  delivery["skippedInvalid"]=a.skippedInvalid;delivery["cursorWrites"]=a.cursorWrites;delivery["cursorWriteFailures"]=a.cursorWriteFailures;
  delivery["lastResult"]=resultName(a.lastResult);delivery["error"]=jsonText(a.deliveryError);
  const adaptive::LinkView v=adaptive::readAdaptiveView();
  const auto transport=adaptive::preferredTransport(true,v.httpsHealthy,
      a.active&&v.phase==adaptive::LINK_ONLINE&&!a.deliveryStopped);
  delivery["transport"]=transport==adaptive::Transport::Https?"HTTPS":
      transport==adaptive::Transport::LoRa?"LoRa":"";
  const uint64_t now=esp_timer_get_time()/1000;
  if(lastHttpsSuccessMs)delivery["httpsAgeS"]=(now-lastHttpsSuccessMs)/1000;
  if(a.accepted)delivery["loraAgeS"]=(now-a.lastAcceptedMs)/1000;
  JsonObject link=d["link"].to<JsonObject>();
  link["started"]=v.started;link["phase"]=phaseName(v.phase);link["error"]=jsonText(v.error);link["radioCode"]=v.radioCode;
  link["registered"]=v.population;link["frame"]=v.frame;link["gatewaySeen"]=v.peerSeen;
  if(v.peerSeen){link["gatewayAgeMs"]=v.peerAgeMs;if(v.metrics){link["rssi"]=v.rssi;link["snr"]=v.snr;}}
  link["airtimeWaiting"]=v.airtimeWaiting;
  link["airtimeLimited"]=v.airtimeLimited;link["airtimeWaitS"]=v.airtimeWaitS;
  link["airtimeCheckpoints"]=v.airtimeCheckpoints;link["airtimeWaived"]=v.airtimeWaived;link["transmissions"]=v.transmissions;
  link["dataSf"]=v.dataSf;link["scheduleIssue"]=v.scheduleIssue;link["payloadPending"]=v.payloadPending;
  link["submitted"]=v.submitted;link["accepted"]=v.accepted;link["missing"]=v.missing;link["unknown"]=v.unknown;link["notAdmitted"]=v.notAdmitted;
  link["authDrops"]=v.authDrops;link["cryptoLate"]=v.cryptoLate;link["radioErrors"]=v.radioErrors;link["logDropped"]=v.logDropped;
  link["httpsHealthy"]=v.httpsHealthy;link["stackFreeMin"]=v.stackHighWater;
}

void setupAdaptiveLoRaWeb(WebServer &server,const AdaptiveLoRaHooks &input){
  hooks=input;
  server.on("/api/lora/stack",HTTP_POST,[&server](){
    if(!hooks.authorized||!hooks.authorized())return;
    adaptive::StackSettings s;uint32_t policy=0,minutes=0;
    const String stack=server.arg("stack");
    if(stack=="adaptive")s.stack=adaptive::STACK_ADAPTIVE;else if(stack=="v1")s.stack=adaptive::STACK_V1;
    else{hooks.reply(400,"invalid_lora_stack");return;}
    const String policyText=server.arg("telemetryPolicy");
    if(policyText=="off")policy=adaptive::TELEMETRY_OFF;else if(policyText=="https_offline")policy=adaptive::TELEMETRY_WHEN_HTTPS_OFFLINE;
    else if(policyText=="always")policy=adaptive::TELEMETRY_ALWAYS;else{hooks.reply(400,"invalid_lora_stack");return;}
    if(!number(server.arg("telemetryMinutes"),adaptive::MIN_TELEMETRY_MINUTES,adaptive::MAX_TELEMETRY_MINUTES,minutes)){
      hooks.reply(400,"invalid_lora_stack");return;
    }
    s.policy=uint8_t(policy);s.minutes=uint16_t(minutes);
    hooks.stack(s);
  });
  server.on("/api/lora/adaptive/credential",HTTP_POST,[&server](){
    if(!hooks.authorized||!hooks.authorized())return;
    const String csv=server.arg("csv");
    adaptive::Credential parsed;
    const char *error=adaptive::parseCredentialCsv(csv.c_str(),csv.length(),parsed);
    if(!error&&parsed.device[4]!=3)error="rf_profile_required";
    if(!error)error=adaptive::validateProfile(parsed);
    if(error){hooks.reply(strcmp(error,"gateway_credential_refused")?400:422,error);return;}
    hooks.credential(parsed);
    memset(parsed.record,0,sizeof(parsed.record));
  });
  // Operator attestation; an atomic flag for the radio worker, no NVS access here.
  server.on("/api/lora/adaptive/airtime/waive",HTTP_POST,[&server](){
    if(!hooks.authorized||!hooks.authorized())return;
    if(server.arg("attestation")!="SILENT_ONE_WINDOW"){hooks.reply(400,"attestation_required");return;}
    const auto view=adaptive::readAdaptiveView();
    if(!view.airtimeWaitS||view.airtimeWaitS==UINT32_MAX||view.transmissions||view.airtimeWaived||
       (view.phase!=adaptive::LINK_SEARCHING&&view.phase!=adaptive::LINK_ONLINE&&view.phase!=adaptive::LINK_STALE)){
      hooks.reply(409,"alora_waiver_unavailable");return;
    }
    adaptive::requestAirtimeWaiver();
    hooks.reply(202,"alora_waiver_queued");
  });
  server.on("/api/lora/adaptive/credential/erase",HTTP_POST,[&server](){
    if(!hooks.authorized||!hooks.authorized())return;
    if(server.arg("confirm")!="erase"){hooks.reply(400,"confirmation_required");return;}
    hooks.erase();
  });
}
} // namespace fort
