// SPDX-License-Identifier: GPL-3.0-only
// Native tests for the core-1 Adaptive-LoRa delivery policy (C++11).
#include "adaptive_lora_sender.h"
#include <cstdlib>
#include <iostream>
static unsigned checks=0;
#undef assert
#define assert(x) do{++checks;if(!(x)){std::cerr<<"FAIL adaptive sender line "<<__LINE__<<": "<<#x<<"\n";std::exit(1);}}while(0)
using namespace fort::adaptive;

int main(){
  {
    using T = Transport;
    using S = TransportSwitch;
    constexpr uint64_t m=60000;
    constexpr uint32_t wifi=uint32_t(T::Https),lora=uint32_t(T::LoRa);
    assert(bootTransport(true,true,false,TRANSPORT_MAGIC,lora)==T::Https);
    assert(bootTransport(true,false,false,TRANSPORT_MAGIC,wifi)==T::LoRa);
    assert(bootTransport(false,true,false,TRANSPORT_MAGIC,wifi)==T::LoRa);
    assert(bootTransport(false,false,false,TRANSPORT_MAGIC,wifi)==T::LoRa);
    assert(bootTransport(true,true,true,TRANSPORT_MAGIC,lora)==T::LoRa);
    assert(bootTransport(true,true,true,TRANSPORT_MAGIC,wifi)==T::Https);
    assert(bootTransport(true,false,true,TRANSPORT_MAGIC,wifi)==T::LoRa);
    assert(bootTransport(false,true,true,TRANSPORT_MAGIC,wifi)==T::LoRa);
    assert(bootTransport(true,true,true,0,lora)==T::Https);
    assert(bootTransport(true,true,true,TRANSPORT_MAGIC,99)==T::Https);
    assert(!suspendHttps(true,false));
    assert(!suspendHttps(false,true));
    assert(suspendHttps(true,true));
    assert(retainedTransport(T::Https,false)==T::LoRa);
    assert(retainedTransport(T::Https,true)==T::Https);
    assert(retainedTransport(T::LoRa,true)==T::LoRa);

    assert(!wifiHeartbeatSuccess(false,12*m,false,0));
    assert(wifiHeartbeatSuccess(true,12*m,false,0));
    assert(wifiHeartbeatSuccess(true,12*m,true,2*m));
    assert(!wifiHeartbeatSuccess(true,12*m+1,true,2*m));
    assert(leaveWifi(10*m-1,0,true,false,0)==S::Stay);
    assert(leaveWifi(10*m,0,true,false,0)==S::WifiUnhealthy);
    assert(leaveWifi(18*m,9*m,true,false,0)==S::Stay);
    assert(leaveWifi(19*m,9*m,true,false,0)==S::WifiUnhealthy);
    assert(leaveWifi(19*m,0,false,false,0)==S::Stay);
    assert(leaveWifi(10*m-1,9*m,true,true,0)==S::Stay);
    assert(leaveWifi(19*m-1,18*m,true,true,9*m)==S::Stay);
    assert(leaveWifi(19*m,18*m,true,true,9*m)==S::DurableWaiting);
    assert(leaveWifi(25*m,24*m,false,true,0)==S::Stay);

    OfflineBackoff backoff{};
    backoff=finishTransportTurn(backoff,T::LoRa,false); // A cold LoRa turn has no Wi-Fi predecessor.
    assert(!backoff.wifiFailed&&transportFailureWindow(backoff)==10*m);
    for(uint64_t minutes : {10,20,40,60,60}){
      const uint64_t window=minutes*m;
      assert(transportFailureWindow(backoff)==window);
      backoff=finishTransportTurn(backoff,T::Https,false);
      assert(backoff.wifiFailed&&transportFailureWindow(backoff)==window);
      assert(leaveWifi(window-1,0,true,true,0,window)==S::Stay);
      assert(leaveWifi(window,window-1,true,true,0,window)==S::DurableWaiting);
      // A turn with a Beacon keeps the growing window.
      const uint64_t heard=1;
      assert(leaveLoRa(window,heard,false,0,true,window)==(window<LORA_MAX_TURN_MS?S::Stay:S::WifiTrial));
      assert(leaveLoRa(window+heard,heard,false,0,true,window)==S::BeaconMissing);
      assert(leaveLoRa(window,window-1,true,0,true,window)==S::DurableWaiting);
      // A turn without any Beacon gives up after 10 minutes, whatever the window.
      assert(leaveLoRa(TRANSPORT_FAIL_MS-1,0,false,0,true,window)==S::Stay);
      assert(leaveLoRa(TRANSPORT_FAIL_MS,0,false,0,true,window)==S::BeaconMissing);
      assert(leaveLoRa(TRANSPORT_FAIL_MS,0,true,0,true,window)==S::BeaconMissing);
      backoff=finishTransportTurn(backoff,T::LoRa,false);
      assert(!backoff.wifiFailed);
    }
    const auto wifiRecovery=finishTransportTurn(backoff,T::Https,true);
    assert(!wifiRecovery.wifiFailed&&transportFailureWindow(wifiRecovery)==10*m);
    backoff=finishTransportTurn(backoff,T::Https,false);
    const auto loraRecovery=finishTransportTurn(backoff,T::LoRa,true);
    assert(!loraRecovery.wifiFailed&&transportFailureWindow(loraRecovery)==10*m);
    assert(leaveLoRa(60*m,59*m,false,0,true,transportFailureWindow(backoff))==S::WifiTrial);

    assert(!loraTurnSuccess(1,0,false,0));
    assert(!loraTurnSuccess(15*m,5*m,false,0));
    assert(!loraTurnSuccess(15*m,14*m,true,5*m));
    assert(loraTurnSuccess(15*m,14*m,true,5*m+1));
    assert(loraTurnSuccess(15*m,14*m,false,0));
    assert(leaveLoRa(10*m-1,0,false,0,true)==S::Stay);
    assert(leaveLoRa(10*m,0,false,0,true)==S::BeaconMissing);
    assert(leaveLoRa(20*m,11*m,false,0,true)==S::Stay);
    assert(leaveLoRa(20*m,10*m,false,0,true)==S::BeaconMissing);
    assert(leaveLoRa(20*m-1,19*m,true,10*m,true)==S::Stay);
    assert(leaveLoRa(20*m,19*m,true,10*m,true)==S::DurableWaiting);
    assert(leaveLoRa(60*m-1,59*m,false,0,true)==S::Stay);
    assert(leaveLoRa(60*m,59*m,false,0,true)==S::WifiTrial);
    assert(leaveLoRa(60*m,0,true,0,false)==S::Stay);
    assert(durableWaitSince(12*m,720,660)==11*m);
    assert(durableWaitSince(12*m,720,721)==12*m);
    assert(durableWaitSince(12*m,1000,1)==0);

    const uint64_t rollover=uint64_t(UINT32_MAX)+1;
    assert(leaveWifi(rollover+1,rollover+1-10*m,true,false,0)==S::WifiUnhealthy);
    assert(leaveLoRa(rollover+1,rollover-1,true,rollover+1-10*m,true)==S::DurableWaiting);
    assert(leaveLoRa(rollover+1,rollover+1-10*m,false,0,true)==S::BeaconMissing);
    assert(!restartDelayElapsed(99,100));
    assert(!restartDelayElapsed(101,100));
    assert(!restartDelayElapsed(899,100));
    assert(restartDelayElapsed(900,100));
    assert(!restartDelayElapsed(699,UINT32_MAX-99));
    assert(restartDelayElapsed(700,UINT32_MAX-99));
  }
  {
    using H = AirtimeHandoff;
    H h;
    assert(h.available()&&!h.claim(0));
    h.request(1000000);
    assert(h.poll(1100000)==H::REQUESTED&&h.claim(1100000)); // acquisition slept 100 ms
    assert(h.poll(1749999)==H::WRITING);
    h.finish(true,1749999);
    assert(h.poll(1750000)==H::VERIFIED&&h.available());

    h.request(2000000);
    assert(h.poll(2250000)==H::UNCLAIMED&&h.available()&&!h.claim(2250001));
    h.request(3000000);
    assert(!h.claim(3250000)&&h.poll(3250001)==H::FAILED&&h.available());

    h.request(4000000);
    assert(h.claim(4010000));
    assert(h.poll(4750000)==H::EXPIRED&&!h.available());
    assert(h.poll(4750001)==H::IDLE&&!h.available()); // radio can run; buffer is pinned
    h.finish(true,4750002);
    assert(h.poll(4750003)==H::IDLE&&h.available()); // late success does not grant a lease

    h.request(5000000);
    assert(h.claim(5100000));
    h.finish(true,5750000);
    assert(h.poll(5750001)==H::FAILED&&h.available()); // also late if core 1 completes first
  }
  const uint8_t bytes[17]={0x4d,1,1,0,3,0x10,0x51,1,2,0,0,0,0,0,0,0,0};
  // ---- durable record: never skipped, re-offered with the same bytes -------
  {
    Sender s;
    assert(s.idle()&&!s.readyToOffer(0));
    assert(s.begin(KIND_DURABLE,STREAM_POWER,20809,3,bytes,sizeof(bytes)));
    assert(!s.begin(KIND_DURABLE,STREAM_POWER,20809,4,bytes,sizeof(bytes))); // one in flight
    assert(s.readyToOffer(0));
    const uint32_t first=s.pending.id;s.offeredNow();
    assert(!s.readyToOffer(0)&&s.offered==1);
    assert(s.onResult(first+7,RESULT_ACCEPTED,0)==EVENT_NONE&&s.pending.waiting); // unrelated ID ignored
    assert(s.onResult(first,RESULT_MISSING,1000)==EVENT_NONE);
    assert(s.pending.active&&s.pending.retryArmed&&s.pending.id!=first&&s.retried==1);
    assert(!memcmp(s.pending.bytes,bytes,sizeof(bytes))&&s.pending.length==sizeof(bytes));
    assert(!s.readyToOffer(1000+RETRY_MS-1)&&s.readyToOffer(1000+RETRY_MS));
    s.offeredNow();
    assert(s.onResult(first,RESULT_ACCEPTED,20000)==EVENT_NONE&&s.pending.waiting); // late result of the old ID
    const uint32_t second=s.pending.id;
    assert(s.onResult(second,RESULT_UNKNOWN,20000)==EVENT_NONE&&s.pending.active);
    s.offeredNow();assert(s.onResult(s.pending.id,RESULT_INACTIVE,40000)==EVENT_NONE&&s.pending.active);
    s.offeredNow();
    assert(s.onResult(s.pending.id,RESULT_ACCEPTED,60000)==EVENT_SAVE_CURSOR&&s.pending.saving&&s.accepted==1);
    assert(!s.readyToOffer(60000)&&s.cursorSaveDue(60000));
    s.cursorSaveFailed(60000);
    assert(!s.cursorSaveDue(60000+CURSOR_RETRY_MS-1)&&s.cursorSaveDue(60000+CURSOR_RETRY_MS));
    s.abandon();assert(s.pending.saving); // an accepted record is never abandoned before its cursor is saved
    s.cursorSaved();assert(s.idle());
  }
  // ---- retry timing survives millis() wrap ---------------------------------
  {
    Sender s;assert(s.begin(KIND_DURABLE,STREAM_GAS,20809,23,bytes,sizeof(bytes)));
    s.offeredNow();const uint32_t now=0xffffffffu-1000;
    s.onResult(s.pending.id,RESULT_MISSING,now);
    assert(!s.readyToOffer(now+RETRY_MS-1)&&s.readyToOffer(now+RETRY_MS));
  }
  // ---- three NOT_ADMITTED in a row: reported, then one offer every 15 minutes
  {
    Sender s;assert(s.begin(KIND_DURABLE,STREAM_POWER,1,0,bytes,sizeof(bytes)));
    for(unsigned i=0;i<NOT_ADMITTED_LIMIT-1;++i){s.offeredNow();s.onResult(s.pending.id,RESULT_NOT_ADMITTED,0);assert(!s.stop);}
    s.offeredNow();s.onResult(s.pending.id,RESULT_NOT_ADMITTED,0);
    assert(s.stop==STOP_NOT_ADMITTED&&!s.readyToOffer(STOP_RETRY_MS-1)&&s.pending.active);
    assert(!s.begin(KIND_TELEMETRY,STREAM_POWER,0,0,bytes,sizeof(bytes)));
    // One offer with the same bytes and a new ID. Refused again: the next one after 15 minutes.
    for(uint32_t at=STOP_RETRY_MS;at<=4*STOP_RETRY_MS;at+=STOP_RETRY_MS){
      s.tick(at-1);assert(s.held()&&!s.readyToOffer(at-1));
      s.tick(at);assert(!s.held()&&s.readyToOffer(at)&&s.stop==STOP_NOT_ADMITTED);
      const uint32_t id=s.pending.id;
      s.offeredNow();s.onResult(id,RESULT_NOT_ADMITTED,at);
      assert(s.stop==STOP_NOT_ADMITTED&&s.held()&&s.pending.id!=id&&!memcmp(s.pending.bytes,bytes,sizeof(bytes)));
    }
    // A radio that was busy says nothing about admission: the stop stays, the offer comes again soon.
    uint32_t at=5*STOP_RETRY_MS;
    s.tick(at);s.offeredNow();s.onResult(s.pending.id,RESULT_INACTIVE,at);
    assert(s.stop&&!s.readyToOffer(at+RETRY_MS-1)&&s.readyToOffer(at+RETRY_MS));
    // Admitted, also without a receipt: normal delivery again.
    at+=RETRY_MS;s.offeredNow();s.onResult(s.pending.id,RESULT_MISSING,at);
    assert(!s.stop&&!s.held()&&s.readyToOffer(at+RETRY_MS));
    s.offeredNow();assert(s.onResult(s.pending.id,RESULT_ACCEPTED,at)==EVENT_SAVE_CURSOR);
    Sender reset;assert(reset.begin(KIND_DURABLE,STREAM_POWER,1,0,bytes,sizeof(bytes)));
    reset.offeredNow();reset.onResult(reset.pending.id,RESULT_NOT_ADMITTED,0);
    reset.offeredNow();reset.onResult(reset.pending.id,RESULT_ACCEPTED,0);
    assert(reset.notAdmittedStreak==0&&!reset.stop);
    Sender big;assert(big.begin(KIND_DURABLE,STREAM_POWER,1,0,bytes,sizeof(bytes)));
    big.offeredNow();big.onResult(big.pending.id,RESULT_TOO_LARGE,0);assert(big.stop==STOP_TOO_LARGE);
    // Never skipped: all records of a stream have one size, so the next one would not fit either.
    big.tick(STOP_RETRY_MS-1);assert(!big.readyToOffer(STOP_RETRY_MS-1)&&big.pending.active);
    big.tick(STOP_RETRY_MS);assert(big.readyToOffer(STOP_RETRY_MS));
    big.offeredNow();assert(big.onResult(big.pending.id,RESULT_ACCEPTED,STOP_RETRY_MS)==EVENT_SAVE_CURSOR&&!big.stop);
  }
  // A snapshot does not keep its old value through the hold, and a change of path
  // or meter does not shorten the hold. A stored record may wait in place.
  {
    Sender s;
    for(unsigned i=0;i<NOT_ADMITTED_LIMIT;++i){
      assert(s.begin(KIND_TELEMETRY,STREAM_POWER,0,0,bytes,25));
      s.offeredNow();s.onResult(s.pending.id,RESULT_NOT_ADMITTED,1000);
      assert(s.idle());
    }
    assert(s.stop==STOP_NOT_ADMITTED&&s.held()&&!s.begin(KIND_TELEMETRY,STREAM_POWER,0,0,bytes,25));
    assert(s.begin(KIND_DURABLE,STREAM_POWER,20809,3,bytes,sizeof(bytes)));
    assert(!s.readyToOffer(1000));
    s.abandon();assert(s.held()&&s.begin(KIND_DURABLE,STREAM_POWER,20809,3,bytes,sizeof(bytes)));
    s.tick(1000+STOP_RETRY_MS);assert(s.readyToOffer(1000+STOP_RETRY_MS));
    // A path change while the hold is over: the next offer still decides alone.
    s.offeredNow();s.onResult(s.pending.id,RESULT_INACTIVE,1000+STOP_RETRY_MS);s.abandon();
    assert(s.begin(KIND_DURABLE,STREAM_POWER,20809,3,bytes,sizeof(bytes)));
    s.offeredNow();s.onResult(s.pending.id,RESULT_NOT_ADMITTED,2000+STOP_RETRY_MS);
    assert(s.held());
    // A snapshot that does not fit says nothing about the stored records.
    Sender t;assert(t.begin(KIND_TELEMETRY,STREAM_POWER,0,0,bytes,25));
    t.offeredNow();t.onResult(t.pending.id,RESULT_TOO_LARGE,0);assert(t.idle()&&!t.stop);
  }
  // A Gateway that is away for weeks: a wait that has passed stays passed.
  for(uint8_t result:{RESULT_MISSING,RESULT_NOT_ADMITTED,RESULT_TOO_LARGE}){
    Sender s;assert(s.begin(KIND_DURABLE,STREAM_POWER,1,0,bytes,sizeof(bytes)));
    uint32_t now=0;
    for(unsigned i=0;i<NOT_ADMITTED_LIMIT;++i){
      if(s.readyToOffer(now)){s.offeredNow();s.onResult(s.pending.id,result,now);}
      s.tick(now+=RETRY_MS);
    }
    for(unsigned hour=0;hour<60*24;++hour){
      s.tick(now+=3600000);
      assert(s.readyToOffer(now));
    }
  }
  // ---- the Gateway hears whose station this is before it gets a record ---------
  {
    // The Gateway admits by size: whoever admits a record also admits a status.
    static_assert(fort::lora_app::detail::STATUS_BYTES<=fort::lora_app::detail::CHECKPOINT_BYTES&&fort::lora_app::detail::STATUS_BYTES<=fort::lora_app::detail::GAS_BYTES,"a status must fit where a record fits");
    StationIdentity id;
    assert(!id.open()&&!id.unconfirmed());
    // The first status is lost: records still wait.
    id.result(RESULT_MISSING);assert(!id.open());
    // No turn on the air says nothing.
    for(unsigned i=0;i<300;++i)for(uint8_t none:{RESULT_INACTIVE,RESULT_NOT_ADMITTED,RESULT_TOO_LARGE})id.result(none);
    assert(!id.open());
    id.result(RESULT_ACCEPTED);assert(id.open()&&!id.unconfirmed());
    for(unsigned i=0;i<300;++i)id.result(RESULT_MISSING);
    assert(id.open()&&!id.unconfirmed()); // heard once in this start is enough
    // An old Gateway refuses every status of 17 bytes: the wait has an end and is reported.
    StationIdentity old;
    for(unsigned i=0;i+1<StationIdentity::LIMIT;++i){old.result(i&1?RESULT_MISSING:RESULT_UNKNOWN);assert(!old.open());}
    old.result(RESULT_MISSING);assert(old.open()&&old.unconfirmed());
    for(unsigned i=0;i<300;++i)old.result(RESULT_MISSING);
    assert(old.unconfirmed());
    old.result(RESULT_ACCEPTED);assert(old.open()&&!old.unconfirmed());
  }
  // ---- telemetry is offered once ---------------------------------------------
  {
    Sender s;assert(s.begin(KIND_TELEMETRY,STREAM_POWER,0,0,bytes,25));
    s.offeredNow();assert(s.onResult(s.pending.id,RESULT_MISSING,0)==EVENT_NONE&&s.idle()&&s.droppedTelemetry==1);
    assert(s.begin(KIND_TELEMETRY,STREAM_POWER,0,0,bytes,25));
    s.offeredNow();assert(s.onResult(s.pending.id,RESULT_ACCEPTED,0)==EVENT_TELEMETRY_SENT&&s.idle());
    assert(s.begin(KIND_TELEMETRY,STREAM_POWER,0,0,bytes,25));s.abandon();assert(s.idle());
  }
  // A snapshot waiting for a Beacon cannot hold up a real capture.
  {
    Sender s;
    assert(s.begin(KIND_TELEMETRY,STREAM_POWER,0,0,bytes,12));
    const auto old=s.pending.id;
    s.offeredNow();
    assert(s.canSelect()&&s.begin(KIND_DURABLE,STREAM_POWER,20809,3,bytes,sizeof(bytes)));
    assert(s.droppedTelemetry==1&&s.pending.id!=old&&!s.canSelect());
    s.offeredNow();
    assert(s.onResult(old,RESULT_ACCEPTED,1)==EVENT_NONE&&s.pending.waiting&&!s.pending.saving);
    assert(!s.begin(KIND_TELEMETRY,STREAM_POWER,0,0,bytes,12));
    assert(s.onResult(s.pending.id,RESULT_ACCEPTED,2)==EVENT_SAVE_CURSOR);
    s.abandon();
    assert(s.cursorSaveDue(3)&&!s.canSelect());
  }
  {
    Sender s;
    assert(s.begin(KIND_DURABLE,STREAM_POWER,20809,3,bytes,sizeof(bytes)));
    for(uint8_t result:{RESULT_NOT_ADMITTED,RESULT_UNKNOWN,RESULT_NOT_ADMITTED,RESULT_NOT_ADMITTED}){
      s.offeredNow();s.onResult(s.pending.id,result,0);
    }
    assert(!s.stop&&s.notAdmittedStreak==2);
    s.abandon();
    assert(!s.notAdmittedStreak);
  }
  // ---- clock change ------------------------------------------------------------
  {
    Sender s;
    assert(!s.chosenUnderOtherClock(8));
    assert(s.begin(KIND_DURABLE,STREAM_GAS,20700,3,bytes,sizeof(bytes),7));
    assert(!s.chosenUnderOtherClock(7)&&s.chosenUnderOtherClock(8));
    // The radio has the offer: it may finish. Without an acceptance it is not offered again.
    s.offeredNow();assert(!s.chosenUnderOtherClock(8));
    s.onResult(s.pending.id,RESULT_MISSING,0);
    assert(!s.chosenUnderOtherClock(7)&&s.chosenUnderOtherClock(8));
    s.abandon();assert(s.idle()&&!s.chosenUnderOtherClock(8)&&!s.readyToOffer(0xffffffffu));
    // An accepted record keeps its receipt until the position is saved.
    assert(s.begin(KIND_DURABLE,STREAM_GAS,20700,3,bytes,sizeof(bytes),8));
    s.offeredNow();assert(s.onResult(s.pending.id,RESULT_ACCEPTED,0)==EVENT_SAVE_CURSOR);
    assert(!s.chosenUnderOtherClock(9)&&s.cursorSaveDue(0));
    s.cursorSaved();
    // A live value has no position.
    assert(s.begin(KIND_TELEMETRY,STREAM_POWER,0,0,bytes,sizeof(bytes))&&!s.chosenUnderOtherClock(9));
  }
  // ---- input bounds ------------------------------------------------------------
  {
    Sender s;uint8_t big[fort::lora_app::MAX_BYTES+1]={};
    assert(!s.begin(KIND_DURABLE,STREAM_POWER,1,0,big,sizeof(big))&&!s.begin(KIND_DURABLE,STREAM_POWER,1,0,bytes,0));
    assert(!s.begin(KIND_DURABLE,STREAM_POWER,1,0,nullptr,5));
    s.nextId=0xffffffffu;assert(s.begin(KIND_DURABLE,STREAM_POWER,1,0,bytes,sizeof(bytes))&&s.pending.id==0xffffffffu);
    s.offeredNow();s.onResult(s.pending.id,RESULT_MISSING,0);assert(s.pending.id==1); // the ID skips zero
  }
  // ---- telemetry policy and boot ID partition --------------------------------
  {
    const struct { bool wifi, website, synced; Transport path; } cases[]={
      {false,false,false,Transport::None}, {false,false,true,Transport::LoRa},
      {false,true,false,Transport::None}, {false,true,true,Transport::LoRa},
      {true,false,false,Transport::None}, {true,false,true,Transport::LoRa},
      {true,true,false,Transport::Https}, {true,true,true,Transport::Https}
    };
    for(const auto &c:cases){
      assert(preferredTransport(c.wifi,c.website,c.synced)==c.path);
      assert(loraTelemetryEnabled(TELEMETRY_WHEN_HTTPS_OFFLINE,c.path,c.synced)==(c.path==Transport::LoRa));
      assert(loraTelemetryEnabled(TELEMETRY_ALWAYS,c.path,c.synced)==c.synced);
      assert(!loraTelemetryEnabled(TELEMETRY_OFF,c.path,c.synced));
    }
    assert(!recentHttpsSuccess(0,0,false));
    assert(recentHttpsSuccess(180001,1,false)&&!recentHttpsSuccess(180002,1,false));
    assert(!recentHttpsSuccess(100,99,true)&&recentHttpsSuccess(101,101,false));
    assert(!telemetryDue(false,true,0,false,0,10)&&!telemetryDue(true,false,0,false,0,10));
    assert(telemetryDue(true,true,0,false,0,10));
    assert(!telemetryDue(true,true,599999,true,0,10)&&telemetryDue(true,true,600000,true,0,10));
    assert(telemetryDue(true,true,5,true,0xffffffffu-600000+6,10)); // wrap
    for(uint32_t r:{0u,1u,0x7fffffffu,0x80000000u,0xffffffffu}){
      assert(loraBootId(r)&0x80000000u);assert(!(httpsBootId(r)&0x80000000u)&&httpsBootId(r));
    }
  }
  std::cout<<"PASS "<<checks<<" assertions: Adaptive-LoRa airtime handoff, durable retries, refusal stop, and transport fallback\n";
  return 0;
}
