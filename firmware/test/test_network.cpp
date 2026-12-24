// SPDX-License-Identifier: GPL-3.0-only
// Compile the production station adapter with SDK boundary doubles, not a second adapter.
#include "enterprise_wifi.h"
#include "network_attempt.h"
#include "press_approval.h"
#include "debounce.h"
#include "wifi_scan_radio.h"
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_eap_client.h>
#include <cassert>
#include <iostream>
#include <string>
#include <vector>
using namespace fort;
TestWiFi WiFi;
static wifi_config_t config{};
static std::vector<std::string> calls;
static std::string failAt,identity,username,password,domain;
static bool stationOK=true,caOK=true,bundle=false,timeDisabled=true,autoConnect=false;
static unsigned stationConnectCalls=0,espConnectCalls=0,earlyAssocCalls=0;
static bool corruptReadback=false,corruptFinalReadback=false,stationConfigOK=true,dhcpPrepared=false;
static bool finalConfigWritten=false;
static uint32_t peerAttempt=0;
static PeerCertificate peerExpected;
static int security=0,method=0;
static uint16_t scanRemaining=0;
static unsigned scanReads=0;
static int api(const char *step){calls.emplace_back(step);return failAt==step?1234:ESP_OK;}
bool TestSTA::begin(bool tryConnect){
  calls.emplace_back("station_begin");
  if(tryConnect)++earlyAssocCalls;
  dhcpPrepared=false;
  return stationOK;
}
bool TestSTA::connect(const char *ssid,const char*,int,const uint8_t*,bool connect){
  ++stationConnectCalls;calls.emplace_back("station_config");autoConnect=connect;
  if(!stationOK||!stationConfigOK)return false;
  config=wifi_config_t{};
  memcpy(config.sta.ssid,ssid,strlen(ssid));
  config.sta.threshold.rssi=-127;
  config.sta.pmf_cfg.capable=true;
  finalConfigWritten=false;
  dhcpPrepared=true; // Pinned STA.connect(...,false) configures DHCPC.
  return true;
}
void TestWiFi::setMinSecurity(int value){security=value;}
int esp_wifi_get_config(int,wifi_config_t *out){
  *out=config;
  if(corruptReadback&&!finalConfigWritten)out->sta.bssid_set=true;
  if(corruptFinalReadback&&finalConfigWritten)out->sta.threshold.authmode=WIFI_AUTH_WPA_PSK;
  return api("get_config");
}
int esp_wifi_set_config(int,const wifi_config_t *value){config=*value;finalConfigWritten=true;return api("set_config");}
int esp_wifi_sta_enterprise_enable(){return api("enterprise_enable");}
int esp_wifi_sta_enterprise_disable(){return api("enterprise_disable");}
int esp_wifi_connect(){++espConnectCalls;return dhcpPrepared?api("connect"):4321;}
int esp_wifi_scan_start(const wifi_scan_config_t *scan,bool block){
  assert(!block&&scan->home_chan_dwell_time==50&&scan->scan_type==WIFI_SCAN_TYPE_ACTIVE);
  assert(scan->scan_time.active.min==100&&scan->scan_time.active.max==200);
  return api("scan_start");
}
int esp_wifi_scan_stop(){return api("scan_stop");}
int esp_wifi_scan_get_ap_num(uint16_t *count){*count=scanRemaining;return api("scan_count");}
int esp_wifi_scan_get_ap_record(wifi_ap_record_t *record){
  assert(scanRemaining);
  ++scanReads;
  const int code=api("scan_record");
  if(code==ESP_OK){--scanRemaining;record->rssi=-45;}
  return code;
}
int esp_wifi_clear_ap_list(){scanRemaining=0;return api("scan_clear");}
int esp_eap_client_set_eap_methods(int value){method=value;return api("set_eap_methods");}
int esp_eap_client_set_disable_time_check(bool value){timeDisabled=value;return api("set_disable_time_check");}
int esp_eap_client_set_identity(const uint8_t *p,int size){identity.assign(reinterpret_cast<const char*>(p),size);return api("set_identity");}
int esp_eap_client_set_username(const uint8_t *p,int size){username.assign(reinterpret_cast<const char*>(p),size);return api("set_username");}
int esp_eap_client_set_password(const uint8_t *p,int size){password.assign(reinterpret_cast<const char*>(p),size);return api("set_password");}
int esp_eap_client_set_domain_name(const char *p){domain=p?p:"";return api("set_domain_name");}
int esp_eap_client_use_default_cert_bundle(bool value){bundle=value;return api("use_default_cert_bundle");}
int esp_eap_client_set_ca_cert(const uint8_t*,int){return api("set_ca_cert");}
void esp_eap_client_clear_identity(){identity.clear();}
void esp_eap_client_clear_username(){username.clear();}
void esp_eap_client_clear_password(){password.clear();}
void esp_eap_client_clear_new_password(){}
void esp_eap_client_clear_ca_cert(){}
void esp_eap_client_clear_certificate_and_key(){}
namespace fort {
bool validateEnterpriseCA(const char*,uint8_t hash[32]){memset(hash,1,32);return caOK;}
bool installEnterprisePeerVerifier(uint32_t attempt,const PeerCertificate &expected){
  if(api("install_peer_verifier")!=ESP_OK)return false;
  assert(bundle);
  peerAttempt=attempt;peerExpected=expected;
  return true;
}
void resetEnterprisePeerVerifier(){peerAttempt=0;peerExpected={};}
}
// One millisecond of loop(): the button in the order of main.cpp.
struct ApprovalBench {
  PressApproval approval;
  Debouncer button;
  uint32_t now;
  uint32_t subject=7,paintEvery=1,lastPaint=0;
  unsigned yes=0,no=0,other=0; // other: events that reach the pages and the mute function
  explicit ApprovalBench(uint32_t start):now(start){run(50,false);}
  void step(bool pressed){
    ++now;
    const uint8_t event=button.update(!pressed,now);
    if(!approval.holdsButton()){if(event)++other;return;}
    const auto answer=approval.poll(now,subject,pressed,event);
    if(answer==PressApproval::YES)++yes;
    if(answer==PressApproval::NO)++no;
    if(now-lastPaint>=paintEvery){lastPaint=now;if(approval.open())approval.painted(now);} // drawOLED() ends the pass
  }
  void run(uint32_t ms,bool pressed){while(ms--)step(pressed);}
  void press(uint32_t ms){run(ms,true);run(200,false);}
  bool result(unsigned wantYes,unsigned wantNo,unsigned wantOther)const{
    return yes==wantYes&&no==wantNo&&other==wantOther;
  }
};
static void testPressApproval(){
  for(const uint32_t start:{1000u,0xFFFFFF00u}){ // also across the end of millis()
    {ApprovalBench b(start);b.press(100);b.press(1200);assert(b.result(0,0,2)&&!b.approval.open());} // nothing asked
    {ApprovalBench b(start);assert(!b.approval.ask(b.now,0)&&b.approval.ask(b.now,7)&&!b.approval.ask(b.now,8));
      assert(b.approval.secondsLeft(b.now)==60);
      b.run(3000,false);b.press(100);assert(b.result(1,0,0)&&!b.approval.holdsButton());
      b.press(100);assert(b.result(1,0,1));} // the next press belongs to the pages again
    {ApprovalBench b(start);b.approval.ask(b.now,7);b.run(3000,false);b.press(1200);assert(b.result(0,1,0));b.press(100);assert(b.result(0,1,1));}
    {ApprovalBench b(start);b.approval.ask(b.now,7);b.run(500,false);b.press(100);b.press(1000);assert(b.result(0,0,0)&&b.approval.open());} // too early to have read it
    {ApprovalBench b(start);b.run(300,true);b.approval.ask(b.now,7);b.run(400,true);b.run(100,false);assert(b.result(0,0,0));} // pressed before the question
    {ApprovalBench b(start);b.approval.ask(b.now,7);b.run(1900,false);b.run(500,true);b.run(300,false);assert(b.result(0,0,0)&&b.approval.open());
      b.press(100);assert(b.result(1,0,0));}
    {ApprovalBench b(start);b.approval.ask(b.now,7);b.run(60000,false);assert(b.approval.open()&&b.approval.secondsLeft(b.now)==1);
      b.step(false);assert(b.result(0,1,0)&&!b.approval.open()&&!b.approval.secondsLeft(b.now));b.run(200,false);b.press(100);assert(b.result(0,1,1));}
    {ApprovalBench b(start);b.approval.ask(b.now,7);b.run(59900,false);b.press(300);assert(b.result(0,1,0));} // released too late
    {ApprovalBench b(start);b.approval.ask(b.now,7);b.run(59900,false);b.press(5000);assert(b.result(0,1,0));} // and it mutes nothing
    {ApprovalBench b(start);b.approval.ask(b.now,7);b.run(3000,false);b.run(100,true);b.subject=8;b.press(100);assert(b.result(0,1,0));} // other certificate
    {ApprovalBench b(start);b.approval.ask(b.now,7);b.run(3000,false);b.subject=0;b.press(100);assert(b.result(0,1,0));} // nothing left to approve
    {ApprovalBench b(start);b.approval.ask(b.now,7);b.now+=5000;b.run(500,false);b.press(100);assert(b.result(0,0,0)&&b.approval.open());} // loop() was held, nothing was on the screen
    {ApprovalBench b(start);b.approval.ask(b.now,7);b.run(1800,false);b.run(50,true);b.now+=400;b.run(300,false);assert(b.result(0,0,0)&&b.approval.open());} // loop() was held during an early press
    // loop() was held between the first pass and the first paint: the question appears only afterwards.
    for(uint32_t wait=0;wait<300;wait+=7){ApprovalBench b(start);b.paintEvery=300;b.lastPaint=b.now-wait;b.approval.ask(b.now,7);
      b.step(false);b.now+=4000;b.step(false);b.press(100);
      assert(b.result(0,0,0)&&b.approval.open());
      b.run(2500,false);b.press(100);assert(b.result(1,0,0));}
    {ApprovalBench b(start);b.paintEvery=0xFFFFFFFFu;b.lastPaint=b.now;b.approval.ask(b.now,7);b.run(3000,false);b.press(100);assert(b.result(0,0,0)); // never painted
      b.run(60000,false);assert(b.result(0,1,0));}
    {ApprovalBench b(start);b.approval.ask(b.now,7);b.run(3000,false);b.press(20);assert(b.result(0,0,0)&&b.approval.open());} // contact noise
  }
  // Random presses against the rule itself.
  uint32_t seed=0x5EED1234u;
  const auto random=[&seed](uint32_t limit){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed%limit;};
  unsigned confirmed=0,refused=0;
  for(unsigned round=0;round<400;++round){
    ApprovalBench b(seed);
    if(random(2))b.run(random(1500),true);
    b.approval.ask(b.now,7);
    const uint32_t start=b.now+1; // the first poll
    enum {OPEN,YES,NO,EDGE} expected=OPEN; // EDGE: within the debounce time of a limit, tested above
    for(unsigned i=0;i<20&&expected==OPEN;++i){
      const uint32_t gap=200+random(5000),hold=60+random(1500),from=b.now-start+gap,to=from+hold;
      b.run(gap,false);b.run(hold,true);b.run(200,false);
      if(from<PressApproval::READ_MS)continue;
      if(from>=PressApproval::ANSWER_MS)expected=NO;
      else if((hold>850&&hold<950)||(to+50>PressApproval::ANSWER_MS&&to<PressApproval::ANSWER_MS))expected=EDGE;
      else expected=hold<900&&to<PressApproval::ANSWER_MS?YES:NO;
    }
    if(expected==OPEN||expected==EDGE)continue;
    assert(b.yes==(expected==YES?1u:0u)&&b.no==(expected==NO?1u:0u));
    ++(expected==YES?confirmed:refused);
  }
  assert(confirmed>50&&refused>50);
  {ApprovedDownload d;const uint32_t me=0xC0A80402u,other=0xC0A80403u;const uint64_t now=0xFFFFFFF0ull; // across 32 bits
    assert(!d.asked(0)&&!d.allows(now,0)&&!d.allows(now,me));
    d.askedBy(me);assert(d.client()==me&&d.asked(me)&&!d.asked(other)&&!d.allows(now,me)); // asked is not approved
    d.approve(now);assert(d.allows(now,me)&&d.allows(now+59999,me)&&!d.allows(now+60000,me)&&!d.allows(now,other)&&!d.allows(now,0));
    assert(!d.allows(now+(uint64_t(1)<<32),me));
    d.askedBy(other);assert(d.client()==other&&!d.allows(now,me)&&!d.allows(now,other)); // a new question ends the old answer
    d.approve(now);d.end();assert(!d.asked(other)&&!d.allows(now,other));}
  std::cout<<"PASS: only a new short press within 60 s approves; early, long, late and unrelated presses never do\n";
}
// A refused certificate must not keep the station offline, and must never cost a login.
static void testPeerRetry(){
  PeerCertificate leaf[4];for(uint8_t i=1;i<4;++i)leaf[i].hash[0]=i; // 0 is an empty one
  // Every order of six certificates in one attempt, with leaf 1 or nothing stored. The supplicant
  // sends the login only after verifyPeerPin() returned true.
  for(unsigned pin=0;pin<2;++pin)for(unsigned order=0;order<4096;++order){
    PeerObservation seen;bool login=false;
    for(unsigned i=0,rest=order;i<6;++i,rest/=4){
      const bool accepted=verifyPeerPin(leaf[pin],leaf[rest%4],seen);
      assert(!accepted||(pin&&rest%4==1)); // a refused server never gets the login
      login|=accepted;
    }
    const bool due=peerRetryDue(seen,false,PEER_RETRY_MS,0);
    assert(due==(seen.changed.present()&&!login));
    assert(!peerRetryDue(seen,true,PEER_RETRY_MS,0)&&!peerRetryDue(seen,false,PEER_RETRY_MS-1,0));
  }
  // Six hours with tickNetwork()'s rules: servers change at random, the password can be wrong,
  // strangers ask for approvals that nobody answers.
  uint32_t seed=0x7EE12024u;
  const auto random=[&seed](uint32_t limit){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed%limit;};
  unsigned online=0,stopped=0,questions=0;
  for(unsigned round=0;round<300;++round){
    const bool wrongPassword=round%3==0;
    const uint32_t begin=seed,calm=random(4)*3600; // from this second on only the right server
    NetworkAttempt attempt;PressApproval question;PeerObservation seen;
    bool paused=false,up=false,refused=false;unsigned rejected=0;uint32_t refusedAt=0,upAt=0;
    attempt.prepare(begin,true);
    for(uint32_t second=1;second<=6*3600&&!up;++second){
      const uint32_t now=begin+second*1000;
      if(!random(400)&&attempt.stage==NetworkAttempt::FAILED&&question.ask(now,attempt.id))++questions;
      if(paused&&peerRetryDue(seen,question.holdsButton(),now,attempt.failedAt)){
        assert(!question.holdsButton()&&refused&&uint32_t(now-refusedAt)>=PEER_RETRY_MS);
        paused=false;attempt.prepare(now,true);
      }
      if(attempt.stage==NetworkAttempt::PREPARING){
        attempt.connecting(now);seen=PeerObservation{};refused=false;
        for(unsigned i=0,servers=1+random(3);i<servers&&!up&&!paused;++i){
          const unsigned server=second>=calm?1:1+random(3);
          if(!verifyPeerPin(leaf[1],leaf[server],seen))continue;
          if(!wrongPassword)up=true;
          else{++rejected;paused=pauseEnterpriseRetry(NETWORK_PEAP,23);if(random(2))verifyPeerPin(leaf[1],leaf[2],seen);}
        }
        if(up){upAt=second;break;}
        paused=true;refused=seen.changed.present();refusedAt=now;attempt.fail(now,"enterprise_authentication_rejected",23);
      }
      if(question.open())question.painted(now);
      if(question.holdsButton())question.poll(now,attempt.id,false,0);
    }
    assert(rejected<=1&&up==!wrongPassword); // one wrong login at most, then the pause of W3 stays
    if(up){++online;assert(upAt<=calm+2*PEER_RETRY_MS/1000);}else{++stopped;assert(rejected==1&&paused);}
  }
  assert(online&&stopped&&questions>100);
  std::cout<<"PASS: a refused certificate starts one attempt in 5 minutes, closes no question and sends no login; a rejected login stays paused\n";
}
int main(){
  testPressApproval();
  testPeerRetry();
  {
    calls.clear();
    assert(startWiFiScanRadio()==ESP_OK&&calls==std::vector<std::string>{"scan_start"});
    unsigned accepted=0;
    const auto collect=[&](const wifi_ap_record_t &record){assert(record.rssi==-45);++accepted;};
    const auto allow=[](){return true;};
    scanRemaining=300;
    assert(readWiFiScanRecords(collect,allow)==ESP_OK);
    assert(accepted==300&&scanReads==300&&!scanRemaining&&calls.back()=="scan_clear");
    scanRemaining=9;
    assert(readWiFiScanRecords(collect,[&](){return accepted<302;})==ESP_ERR_TIMEOUT);
    assert(accepted==302&&scanReads==302&&!scanRemaining&&calls.back()=="scan_clear");
    for(const char *step:{"scan_count","scan_record"}){
      failAt=step;scanRemaining=5;
      assert(readWiFiScanRecords(collect,allow)==1234&&!scanRemaining&&calls.back()=="scan_clear");
      assert(accepted==302);
    }
    failAt.clear();
    calls.clear();scanRemaining=3;
    clearWiFiScanRadio();
    assert(!scanRemaining&&(calls==std::vector<std::string>{"scan_stop","scan_clear"}));
    calls.clear();
    std::cout<<"PASS: asynchronous Wi-Fi scan reads one IDF record at a time and releases results on success, error, deadline and cancellation\n";
  }
  NetworkSettings s{};s.mode=NETWORK_DUAL;s.auth=NETWORK_PEAP;
  strcpy(s.ssid,"Arbitrary company SSID");strcpy(s.username,"device-user");strcpy(s.eapPassword,"test-secret");
  assert(validNetwork(s));
  assert(!peapServerNameConfigured(s)); // Legacy PEAP is readable but lacks server-name binding.
  NetworkSettings pinned=s;strcpy(pinned.serverName,"radius.example.org");
  assert(validNetwork(pinned)&&peapServerNameConfigured(pinned));
  NetworkSettings personal=s;personal.auth=NETWORK_PERSONAL;strcpy(personal.password,"test-personal");
  assert(peapServerNameConfigured(personal));
  assert(canReuseEnterprise(s,s));
  // A legacy unpinned PEAP login remains boot-decodable and retryable, but
  // cannot be re-provisioned, moved, rekeyed or re-trusted without a server
  // certificate DNS name. The UI remains a recovery path for existing login.
  {
    NetworkSettings fresh{};
    assert(!peapProvisioningAllowed(fresh,s,false,true));
    assert(!peapProvisioningAllowed(s,s,false,true));
    assert(peapProvisioningAllowed(s,s,true,false));
    assert(!peapProvisioningAllowed(s,s,true,true));
    NetworkSettings renamed=s;strcpy(renamed.ssid,"Corporate replacement");
    assert(!peapProvisioningAllowed(s,renamed,true,false));
    NetworkSettings changedEap=s;strcpy(changedEap.eapPassword,"new-secret");
    assert(!peapProvisioningAllowed(s,changedEap,true,false));
    NetworkSettings changedCA=s;changedCA.caHash[0]=42;
    assert(!peapProvisioningAllowed(s,changedCA,true,false));
    NetworkSettings upgraded=s;strcpy(upgraded.serverName,"radius.example.org");
    assert(peapProvisioningAllowed(s,upgraded,false,true));
    assert(peapProvisioningAllowed(fresh,upgraded,false,true));
    NetworkSettings apOnly=s;apOnly.mode=NETWORK_AP;
    assert(peapProvisioningAllowed(fresh,apOnly,false,true));
  }
  NetworkSettings newSsid=s;strcpy(newSsid.ssid,"New plant WiFi");
  assert(!canReuseEnterprise(s,newSsid));
  NetworkSettings changedTrust=s;strcpy(changedTrust.serverName,"radius.example.org");
  assert(!canReuseEnterprise(s,changedTrust));
  {
    NetworkSettings tofu=s;tofu.pinServer=true;
    assert(validNetwork(tofu)&&peapProvisioningAllowed(s,tofu,false,true));
    assert(!sameNetwork(s,tofu)&&!canReuseEnterprise(s,tofu));
    uint8_t bytes[NETWORK_RECORD_SIZE];
    encodeNetwork(s,bytes);
    NetworkSettings restored;assert(bytes[2]==3&&decodeNetwork(bytes,sizeof(bytes),restored)&&!restored.pinServer);
    encodeNetwork(tofu,bytes);
    assert(bytes[2]==4&&decodeNetwork(bytes,sizeof(bytes),restored)&&sameNetwork(tofu,restored));
    auto invalid=tofu;invalid.caHash[0]=1;encodeNetwork(invalid,bytes);
    assert(!decodeNetwork(bytes,sizeof(bytes),restored));
    invalid=tofu;invalid.auth=NETWORK_OPEN;encodeNetwork(invalid,bytes);
    assert(!decodeNetwork(bytes,sizeof(bytes),restored));

    PeerCertificate first{},second{},blank{};
    first.hash[0]=1;second.hash[0]=2;
    strcpy(first.commonName,"radius.example.org");strcpy(first.issuer,"CN=Example CA");
    PeerObservation onboarding;
    assert(!verifyPeerPin(blank,blank,onboarding));
    // Without a saved certificate the first one is shown to the operator. It gets no login,
    // and a second one in the same attempt cannot take its place.
    assert(!verifyPeerPin(blank,first,onboarding)&&samePeer(first,onboarding.changed));
    assert(!verifyPeerPin(blank,first,onboarding)&&!onboarding.accepted.present());
    assert(!verifyPeerPin(blank,second,onboarding)&&samePeer(first,onboarding.changed));
    PeerObservation matching;
    assert(verifyPeerPin(first,first,matching));
    PeerObservation rejected;
    assert(!verifyPeerPin(first,second,rejected)&&samePeer(second,rejected.changed));
    assert(!rejected.accepted.present());

    PeerStorage saved;
    assert(peerSaveAllowed(saved,blank,first));
    saved.certificate=first;
    assert(!peerSaveAllowed(saved,blank,second)); // No replacement without the current pin.
    assert(!peerSaveAllowed(saved,second,first));
    assert(peerSaveAllowed(saved,first,second));
    assert(!peerSaveAllowed(saved,first,first));
    saved.healthy=false;
    assert(!peerSaveAllowed(saved,first,second));

    uint8_t record[PEER_RECORD_SIZE];encodePeer(tofu.ssid,first,record);
    PeerCertificate loaded;
    assert(decodePeer(record,sizeof(record),tofu.ssid,loaded)&&samePeer(first,loaded));
    assert(!strcmp(first.commonName,loaded.commonName)&&!strcmp(first.issuer,loaded.issuer));
    assert(!decodePeer(record,sizeof(record),"Different SSID",loaded));
    assert(!decodePeer(record,sizeof(record)-1,tofu.ssid,loaded));
    record[65]^=1;
    assert(!decodePeer(record,sizeof(record),tofu.ssid,loaded));
    std::cout<<"PASS: opt-in PEAP peer settings, exact leaf match, changed-leaf block, SSID-bound pin CRC and guarded replacement\n";
  }
  EnterpriseWiFi driver;
  assert(driver.begin(s,nullptr,true,1793750400));
  assert(driver.attempted&&security==WIFI_AUTH_WPA2_ENTERPRISE);
  // Arduino 3.3.11 STA.begin() defaults to false; STA.connect(...,false)
  // configures SSID and DHCP without associating. The single post-EAP
  // esp_wifi_connect() must see a prepared DHCP client.
  assert(earlyAssocCalls==0&&stationConnectCalls==1&&!autoConnect&&dhcpPrepared&&espConnectCalls==1);
  assert(calls.front()=="station_begin");
  assert(calls[1]=="station_config"&&calls[2]=="get_config");
  assert(calls[3]=="set_config"&&calls[4]=="get_config");
  assert(config.sta.threshold.authmode==WIFI_AUTH_WPA2_ENTERPRISE&&config.sta.threshold.rssi==-127);
  assert(!config.sta.bssid_set&&!config.sta.channel);
  assert(!memcmp(config.sta.ssid,s.ssid,strlen(s.ssid)));
  assert(identity==s.username&&username==s.username&&password==s.eapPassword&&domain.empty());
  assert(method==ESP_EAP_TYPE_PEAP&&!timeDisabled&&bundle);
  assert(calls.back()=="connect"&&calls[calls.size()-2]=="enterprise_enable");
  driver.disconnected(23);assert(driver.authenticationPaused&&!strcmp(driver.error,"enterprise_authentication_rejected"));
  driver.online();assert(!driver.authenticationPaused&&!driver.error[0]);
  assert(driver.reset()&&identity.empty()&&username.empty()&&password.empty());
  for(const char *step:{"get_config","set_config","set_eap_methods","set_disable_time_check","set_identity","set_username","set_password","set_domain_name","use_default_cert_bundle","enterprise_enable","connect"}){
    EnterpriseWiFi trial;calls.clear();failAt=step;
    assert(!trial.begin(s,nullptr,true,1793750400));
    assert(trial.apiCode==1234&&!strcmp(trial.apiStep,step)&&!trial.attempted);
    failAt.clear();assert(trial.reset());
  }
  stationOK=false;assert(!driver.begin(s,nullptr,true,1793750400));assert(!strcmp(driver.error,"station_config_failed")&&!strcmp(driver.apiStep,"station_prepare"));stationOK=true;
  stationConfigOK=false;
  assert(!driver.begin(s,nullptr,true,1793750400)&&!strcmp(driver.apiStep,"station_prepare"));
  stationConfigOK=true;
  corruptReadback=true;
  assert(!driver.begin(s,nullptr,true,1793750400)&&!strcmp(driver.apiStep,"station_verify_ssid"));
  corruptReadback=false;
  corruptFinalReadback=true;
  assert(!driver.begin(s,nullptr,true,1793750400)&&!strcmp(driver.apiStep,"station_verify"));
  corruptFinalReadback=false;
  // Each new Enterprise attempt must overwrite any stale personal SSID and
  // credentials, even if the previous station driver config was different.
  config=wifi_config_t{};
  config.sta.bssid_set=true;config.sta.channel=11;config.sta.threshold.rssi=-40;
  memset(config.sta.password,'X',sizeof(config.sta.password));calls.clear();
  assert(driver.begin(s,nullptr,true,1793750400));
  assert(earlyAssocCalls==0&&dhcpPrepared&&!autoConnect&&!memcmp(config.sta.ssid,s.ssid,strlen(s.ssid)));
  assert(config.sta.channel==0&&!config.sta.bssid_set&&config.sta.threshold.rssi==-127);
  for(unsigned i=0;i<sizeof(config.sta.password);++i)assert(config.sta.password[i]==0);
  assert(calls.back()=="connect"&&espConnectCalls>=2);
  assert(!driver.begin(s,nullptr,false,1793750400)&&!strcmp(driver.error,"enterprise_clock_required"));
  assert(!driver.begin(s,nullptr,true,0)&&!strcmp(driver.error,"enterprise_clock_required"));
  strcpy(s.identity,"anonymous@example.org");strcpy(s.serverName,"radius.example.org");memset(s.caHash,1,32);
  assert(!driver.begin(s,nullptr,true,1793750400)&&!strcmp(driver.error,"enterprise_ca_missing"));
  caOK=false;assert(!driver.begin(s,"test-CA",true,1793750400));caOK=true;
  EnterpriseWiFi badCAAPI;failAt="set_ca_cert";
  assert(!badCAAPI.begin(s,"test-CA",true,1793750400)&&!strcmp(badCAAPI.apiStep,"set_ca_cert")&&!badCAAPI.attempted);
  failAt.clear();assert(badCAAPI.reset());
  assert(driver.begin(s,"test-CA",true,1793750400)&&!bundle&&domain==s.serverName&&identity==s.identity);
  assert(stationConnectCalls>0&&dhcpPrepared&&!autoConnect);
  failAt="enterprise_disable";assert(!driver.begin(s,"test-CA",true,1793750400)&&!driver.attempted);failAt.clear();assert(driver.reset());
  clearEnterprise(s);s.auth=NETWORK_PERSONAL;strcpy(s.password,"personal-test");
  const unsigned personalConnectBase=stationConnectCalls;
  assert(driver.begin(s,nullptr,false,0)&&autoConnect&&security==WIFI_AUTH_WPA_PSK&&
         stationConnectCalls==personalConnectBase+1&&earlyAssocCalls==0);
  {
    NetworkSettings tofu=pinned;tofu.pinServer=true;tofu.serverName[0]=0;
    PeerCertificate expected;expected.hash[0]=13;
    calls.clear();const unsigned before=espConnectCalls;
    assert(!driver.begin(tofu,nullptr,true,1793750400));
    assert(espConnectCalls==before);
    failAt="install_peer_verifier";
    assert(!driver.begin(tofu,nullptr,true,1793750400,&expected,42));
    assert(espConnectCalls==before&&!driver.attempted);
    failAt.clear();
    assert(driver.begin(tofu,nullptr,true,1793750400,&expected,43));
    assert(peerAttempt==43&&samePeer(peerExpected,expected)&&domain.empty()&&!timeDisabled);
    assert(calls[calls.size()-3]=="install_peer_verifier"&&calls[calls.size()-2]=="enterprise_enable"&&calls.back()=="connect");
    assert(driver.reset()&&!peerAttempt&&!peerExpected.present());
    std::cout<<"PASS: pinned PEAP adapter installs leaf verification before association and fails closed on hook error\n";
  }
  NetworkAttempt attempt;attempt.prepare(0xFFFFFF00u,true);assert(attempt.active());
  assert(!attempt.expired(0xFFFFFEFFu)[0]);
  assert(!attempt.expired(0xFFFFFF00u+4999u)[0]);assert(!strcmp(attempt.expired(0xFFFFFF00u+5000u),"station_disconnect_timeout"));
  attempt.connecting(0xFFFFFFF0u);assert(!attempt.accepts(0xFFFFFFEFu));assert(attempt.accepts(16));
  assert(!attempt.expired(0xFFFFFFF0u+59999u)[0]);assert(!strcmp(attempt.expired(0xFFFFFFF0u+60000u),"connection_timeout"));
  assert(!attempt.accepts(0xFFFFFFF0u+60000u));
  attempt.associated(100);assert(attempt.stage==NetworkAttempt::ADDRESSING);
  assert(!attempt.expired(15099)[0]&&attempt.accepts(15099));assert(!attempt.accepts(15100));assert(!strcmp(attempt.expired(15100),"dhcp_timeout"));
  attempt.fail(15100,"dhcp_timeout",0,0);assert(!attempt.retryAllowed(45099)&&attempt.retryAllowed(45100));
  auto previous=attempt.id;attempt.prepare(45100,true);assert(attempt.lastFailedId==previous&&!strcmp(attempt.lastError,"dhcp_timeout"));
  attempt.connecting(45350);attempt.online();assert(attempt.stage==NetworkAttempt::CONNECTING);
  attempt.associated(45360);attempt.online();assert(attempt.stage==NetworkAttempt::ONLINE&&attempt.lastFailedId==previous);
  attempt.idle();assert(!attempt.accepts(46000)&&!attempt.active());
  NetworkPolicy policy;policy.begin(NETWORK_CLIENT,0,60000);
  assert(!policy.update(60000,false,false)&&policy.apWanted(60000));assert(policy.update(90000,false,true));
  assert(wifiEventMatchesSSID("NewCompanySSID","NewCompanySSID"));
  assert(!wifiEventMatchesSSID("NewCompanySSID","OldCompanySSID"));
  assert(wifiEventMatchesSSID("NewCompanySSID","")); // unknown association still gets normal recovery
  assert(wifiEventMatchesSSID("NewCompanySSID",nullptr));
  // Deterministic network recovery tests: per-device jitter, bounded
  // exponential retry, suspended retry, healthy reset, and millis rollover.
  {
    NetworkPolicy first,second;
    first.begin(NETWORK_CLIENT,0,NETWORK_RETRY_MS,1);
    second.begin(NETWORK_CLIENT,0,NETWORK_RETRY_MS,2);
    assert(first.retryWaitMs()>=30000&&first.retryWaitMs()<=40000);
    assert(second.retryWaitMs()>=30000&&second.retryWaitMs()<=40000);
    assert(first.retryWaitMs()!=second.retryWaitMs()); // fleet desynchronization
    const uint32_t initial=first.retryWaitMs();
    assert(!first.update(initial-1,false,true));
    assert(first.retryRemainingMs(initial-1)==1);
    assert(!first.update(initial,false,false)); // a radio scan owns the station
    assert(first.retryRemainingMs(initial)==0);
    assert(first.update(initial,false,true));
    assert(first.retryStreak()==1&&first.retryWaitMs()>=60000&&first.retryWaitMs()<=70000);
    uint32_t clock=initial;
    for(unsigned i=0;i<8;++i){
      const uint32_t wait=first.retryWaitMs();
      assert(wait>=60000&&wait<=300000);
      assert(!first.update(clock+wait-1,false,true));
      clock+=wait;assert(first.update(clock,false,true));
      assert(first.retryWaitMs()<=300000);
    }
    assert(first.retryStreak()==4&&first.retryWaitMs()>=240000&&first.retryWaitMs()<=250000);
    // PEAP's 60-second base reaches the five-minute capped window, including
    // bounded jitter. Personal's 30-second base saturates below that cap.
    NetworkPolicy peap;peap.begin(NETWORK_CLIENT,0,60000,7);
    uint32_t peapNow=0;
    for(unsigned i=0;i<3;++i){
      peapNow+=peap.retryWaitMs();
      assert(peap.update(peapNow,false,true));
    }
    assert(peap.retryWaitMs()>=290000&&peap.retryWaitMs()<=300000);
    assert(!first.update(clock+100,true,true));
    assert(first.retryStreak()==0&&first.retryRemainingMs(clock+100)==0);
    assert(!first.update(clock+200,false,true));
    assert(first.retryStreak()==0); // a new outage starts at the base interval
    assert(first.retryRemainingMs(clock+200)>0);
    const uint32_t nearWrap=UINT32_MAX-200u;
    NetworkPolicy rollover;rollover.begin(NETWORK_DUAL,nearWrap,60000,3);
    const uint32_t due=rollover.retryWaitMs();
    assert(!rollover.update(nearWrap+due-1u,false,true));
    assert(rollover.update(nearWrap+due,false,true));
    assert(rollover.retryWaitMs()>=120000&&rollover.retryWaitMs()<=130000);
    assert(rollover.apWanted(nearWrap+due)); // AP fallback persists
  }
  // One-year software timeline: the station retry budget must keep recovering
  // across seven 49.7-day millis() wraps without relying on a reboot.
  // Reconnects remain bounded by the policy, not a signed absolute deadline.
  {
    constexpr uint64_t HOUR=3600000ULL, YEAR=365ULL*24ULL*HOUR;
    const uint32_t begin=0xFFFFFF00u;
    NetworkPolicy year;year.begin(NETWORK_CLIENT,begin,NETWORK_RETRY_MS);
    unsigned retries=0;
    for(uint64_t elapsed=HOUR;elapsed<=YEAR;elapsed+=HOUR){
      const uint32_t now=begin+uint32_t(elapsed);
      if(year.update(now,false,true))++retries;
      assert(year.apWanted(now)); // recovery hotspot remains available
    }
    assert(retries==365u*24u);
    NetworkAttempt attempt;
    for(uint64_t elapsed=HOUR;elapsed<=YEAR;elapsed+=31ULL*24ULL*HOUR){
      const uint32_t now=begin+uint32_t(elapsed);
      attempt.prepare(now,true);
      assert(attempt.active()&&!attempt.expired(now+4999u)[0]);
      attempt.connecting(now+500u);
      attempt.associated(now+800u);
      assert(attempt.accepts(now+2000u));
      attempt.online();assert(attempt.stage==NetworkAttempt::ONLINE);
    }
  }
  std::cout<<"PASS: production Enterprise adapter: correct pinned Arduino 3.3.11 non-associating STA setup with DHCP, one post-EAP association, public/custom CA, SDK faults, Personal fallback and rollover-safe deadlines\n";
}
