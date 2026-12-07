#include "iot_contract.h"
#include "iot_gas_contract.h"
#include "gas_live_status.h"
#include "flow_alarms.h"
#include "iot_archive_path.h"
#include "iot_provision.h"
#include "iot_tls_diagnostics.h"
#include "clock_skew.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <string>
using namespace fort;
int main(){
  {
    iot::GasLiveStatus live;
    iot::LiveDecisionObservation observation;
    using Decision=iot::LiveDecision;
    assert(observation.observe(live,Decision::NoSample,0));
    assert(!observation.observe(live,Decision::NoSample,0)&&live.noSample==1);
    assert(observation.observe(live,Decision::NoLease,100));
    assert(!observation.observe(live,Decision::NoLease,100)&&live.noLease==1);
    assert(!observation.observe(live,Decision::NoLease,101)&&live.noLease==2);
    assert(observation.observe(live,Decision::Stale,101)&&live.stale==1);
    assert(observation.observe(live,Decision::Selected,102));
    assert(observation.observe(live,Decision::SameSample,102));
    assert(!observation.observe(live,Decision::SameSample,102)&&live.sameSample==1);
    assert(observation.observe(live,Decision::Clock,0)&&live.liveAttempts==0);
  }
  iot::Binding b;strcpy(b.device,"dev_source");strcpy(b.meter,"meter_1");strcpy(b.profile,"fort");
  assert(iot::valid(b)&&iot::identifier("n-0_1"));
  // The same validator runs on ESP32 and native CI with synthetic credentials.
  assert(iot::tlsAllocationFailure(32512));
  assert(iot::tlsAllocationFailure(-32512));
  assert(!iot::tlsAllocationFailure(0));
  assert(!iot::tlsAllocationFailure(0x2700)); // X509 error is not a memory error.
  assert(!iot::tlsAllocationFailure(0x7200)); // Invalid record is not a memory error.
  const std::string fakeKey(43,'A');
  const char *validEndpoint="https://synthetic.invalid/api/iot-ingest";
  assert(iot::validateProvision(true,b,fakeKey.c_str(),validEndpoint,true)==nullptr);
  assert(!strcmp(iot::validateProvision(true,b,fakeKey.c_str(),validEndpoint,false),"iot_header_not_compiled"));
  assert(!strcmp(iot::validateProvision(true,b,"short",validEndpoint,true),"iot_bearer_length_invalid"));
  std::string badKey=fakeKey;badKey[8]='.';
  assert(!strcmp(iot::validateProvision(true,b,badKey.c_str(),validEndpoint,true),"iot_bearer_format_invalid"));
  assert(!strcmp(iot::validateProvision(true,b,fakeKey.c_str(),"http://synthetic.invalid/api/iot-ingest",true),"iot_endpoint_https_required"));
  assert(!strcmp(iot::validateProvision(true,b,fakeKey.c_str(),"https://synthetic.invalid/wrong",true),"iot_endpoint_path_invalid"));
  assert(!strcmp(iot::validateProvision(true,b,fakeKey.c_str(),"https://synthetic.invalid/api/iot-ingest?x=1",true),"iot_endpoint_path_invalid"));
  assert(!strcmp(iot::validateProvision(true,b,fakeKey.c_str(),"https://user@synthetic.invalid/api/iot-ingest",true),"iot_endpoint_url_invalid"));

  // Regression: main.cpp stores /c<day>.bin and /c<day>.bin.bak.
  char archive[40]={};
  assert(iot::archivePath(20762,false,archive,sizeof(archive)));
  assert(!strcmp(archive,"/c20762.bin"));
  assert(iot::archivePath(20762,true,archive,sizeof(archive)));
  assert(!strcmp(archive,"/c20762.bin.bak"));
  assert(!iot::archivePath(0,false,archive,sizeof(archive)));
  char tiny[5];
  assert(!iot::archivePath(20762,false,tiny,sizeof(tiny)));
  assert(!iot::identifier("_bad")&&!iot::identifier("space invalid"));
  char date[21];assert(iot::utcText(1793836800UL,date)&&!strcmp(date,"2026-11-05T00:00:00Z"));
  assert(iot::utcText(1793836802UL,date)&&!strcmp(date,"2026-11-05T00:00:02Z"));
  assert(!iot::utcText(0,date));
  char decimal[40];assert(iot::primaryText(7838.9,decimal)&&!strcmp(decimal,"7838.900000"));
  assert(!iot::primaryText(-1,decimal)&&!iot::primaryText(NAN,decimal));
  CaptureTracker tracker;tracker.newDay(20762);
  CaptureSource src;src.profile=profiles::FORT;src.meterId=1;src.slave=1;src.parity='N';src.baud=9600;src.ptNum=src.ptDen=src.ct=1;
  const uint32_t scheduled=captureTarget(20762,4);
  assert(scheduled==1793840400UL); // 08:00 WIB is 01:00 UTC.
  assert(!iot::checkpointWindowProtected(scheduled-16));
  assert(iot::checkpointWindowProtected(scheduled-15));
  assert(iot::checkpointWindowProtected(scheduled));
  assert(iot::checkpointWindowProtected(scheduled+CAPTURE_WINDOW+15));
  assert(!iot::checkpointWindowProtected(scheduled+CAPTURE_WINDOW+16));
  assert(tracker.sample(scheduled+1,scheduled+2,1000,src));
  iot::Event e;assert(iot::checkpoint(tracker.day,4,b,e));
  const char *powerCheckpointFixture=R"({"schema_version":1,"event_id":"cp_20762_04","device_id":"dev_source","meter_id":"meter_1","meter_profile":"fort","event_type":"checkpoint","captured_at":"2026-11-05T01:00:02Z","quality":"valid","readings":{"active_energy_kwh":"1.000000"},"scheduled_at":"2026-11-05T01:00:00Z","started_at":"2026-11-05T01:00:01Z"})";
  assert(!strcmp(e.json,powerCheckpointFixture));
  assert(!strcmp(e.id,"cp_20762_04")&&e.size==strlen(e.json));
  assert(std::string(e.json).find("\"active_energy_kwh\":\"1.000000\"")!=std::string::npos);
  assert(std::string(e.json).find("\"scheduled_at\":\"2026-11-05T01:00:00Z\"")!=std::string::npos);
  assert(std::string(e.json).find("\"started_at\":\"2026-11-05T01:00:01Z\"")!=std::string::npos);
  assert(std::string(e.json).find("\"captured_at\":\"2026-11-05T01:00:02Z\"")!=std::string::npos);
  assert(std::string(e.json).find("reactive_energy_kvarh")==std::string::npos);
  iot::Event repeat;assert(iot::checkpoint(tracker.day,4,b,repeat));
  assert(!strcmp(e.json,repeat.json)); // deterministic retries
  assert(!iot::checkpoint(tracker.day,3,b,e));
  iot::Binding mismatched=b;strcpy(mismatched.profile,"habuer");
  assert(!iot::checkpoint(tracker.day,4,mismatched,e)); // refuse mismatched meter binding
  auto bad=tracker.day;bad.points[4].capturedUTC=scheduled+7;
  assert(!iot::checkpoint(bad,4,b,e)); // cannot substitute a late sample
  bad=tracker.day;bad.points[4].startedUTC=scheduled-1;
  assert(!iot::checkpoint(bad,4,b,e));
  {
    CaptureTracker archive;
    archive.newDay(20762);
    auto direct=src;
    direct.profile=profiles::SCHNEIDER_PM5100_DR;
    const char *profile=profiles::get(direct.profile).key;
    const float huge=2e12f;
    uint32_t raw;
    memcpy(&raw,&huge,sizeof(raw));
    assert(archive.sample(scheduled,scheduled,raw,direct));
    const uint32_t next=captureTarget(archive.day.number,5);
    assert(archive.sample(next,next,0x48C98260UL,direct)); // Meter counter may reset.
    uint8_t bytes[CAPTURE_RECORD_SIZE];
    encodeCaptureDay(archive.day,bytes);
    CaptureDay queued;
    assert(decodeCaptureDay(bytes,sizeof(bytes),queued));
    assert(iot::checkpointUpload(queued,4,profile)==iot::CheckpointUpload::Blocked);
    assert(iot::checkpointUpload(queued,4)==iot::CheckpointUpload::Blocked); // Adaptive-LoRa.
    assert(iot::checkpointUpload(queued,4,b.profile)==iot::CheckpointUpload::Skip);
    assert(iot::checkpointUpload(queued,5,profile)==iot::CheckpointUpload::Ready);
    assert(iot::checkpointUpload(queued,6,profile)==iot::CheckpointUpload::Skip);
  }
  bad=tracker.day;bad.points[4].energy=NAN;
  assert(!iot::checkpoint(bad,4,b,e));
  assert(iot::later(20762,4,20762,3)&&!iot::later(20762,4,20762,4));
  assert(iot::later(20763,0,20762,9));
  iot::Event live;assert(iot::telemetry(scheduled+2,1000.123456,b,0x1234,1,live));
  assert(std::string(live.json).find("\"event_type\":\"telemetry\"")!=std::string::npos);
  assert(std::string(live.json).find("scheduled_at")==std::string::npos);
  assert(!iot::telemetry(scheduled,1,b,0,1,live));
  // D+R is the sole new Schneider production basis, including website payloads.
  {
    iot::Binding dr=b;strcpy(dr.profile,"schneider-pm5100-dr");
    CaptureTracker capture;capture.newDay(20762);
    CaptureSource source=src;source.profile=profiles::SCHNEIDER_PM5100_DR;
    source.baud=19200;source.parity='E';
    assert(capture.sample(scheduled+1,scheduled+2,0x48C98260UL,source));
    iot::Event record{};
    assert(iot::checkpoint(capture.day,4,dr,record));
    assert(std::string(record.json).find("schneider-pm5100-dr")!=std::string::npos);
    assert(std::string(record.json).find("412691.000000")!=std::string::npos);
    assert(iot::telemetry(scheduled+2,412691.0,dr,0x1234,7,record));
    assert(std::string(record.json).find("412691.000000")!=std::string::npos);
    iot::Binding legacy=dr;strcpy(legacy.profile,"schneider-pm5100");
    assert(!iot::checkpoint(capture.day,4,legacy,record));
    source.profile=profiles::SCHNEIDER_PM5100;
    CaptureTracker old;old.newDay(20762);
    assert(old.sample(scheduled+1,scheduled+2,0x48C8C798UL,source));
    assert(!iot::checkpoint(old.day,4,dr,record));
  }
  iot::Binding different=b;strcpy(different.meter,"meter_2");
  assert(iot::bindingFingerprint(different)!=iot::bindingFingerprint(b));
  // Website v0.11.47 accepts an optional one-channel current_a decimal string.
  iot::Event withCurrent{};
  assert(iot::telemetry(scheduled+2,7838.9,b,0x1234,2,withCurrent,true,12.345678));
  const char *powerTelemetryFixture=R"({"schema_version":1,"event_id":"live_00001234_00000002","device_id":"dev_source","meter_id":"meter_1","meter_profile":"fort","event_type":"telemetry","captured_at":"2026-11-05T01:00:02Z","quality":"valid","readings":{"active_energy_kwh":"7838.900000","current_a":"12.345678"}})";
  assert(!strcmp(withCurrent.json,powerTelemetryFixture));
  assert(std::string(withCurrent.json).find("\"current_a\":\"12.345678\"")!=std::string::npos);
  assert(std::string(withCurrent.json).find("current_l1_a")==std::string::npos);
  assert(std::string(withCurrent.json).find("\"active_energy_kwh\":\"7838.900000\"")!=std::string::npos);
  assert(withCurrent.size==strlen(withCurrent.json));
  const std::string frozen=withCurrent.json;
  // Retry keeps the already-serialized event, even if a later sample changes.
  iot::Event laterSample{};
  assert(iot::telemetry(scheduled+3,7839.0,b,0x1234,3,laterSample,true,40));
  assert(std::string(withCurrent.json)==frozen);
  assert(iot::telemetry(scheduled+2,7838.9,b,0x1234,2,laterSample,true,12.345678));
  assert(std::string(laterSample.json)==frozen); // exact duplicate body and event ID

  iot::Event zero{};
  assert(iot::telemetry(scheduled+2,7838.9,b,0x1234,4,zero,true,0));
  assert(std::string(zero.json).find("\"current_a\":\"0.000000\"")!=std::string::npos);
  iot::Event minusZero{};
  assert(iot::telemetry(scheduled+2,7838.9,b,0x1234,4,minusZero,true,-0.0));
  assert(!strcmp(minusZero.json,zero.json)); // site's decimal grammar rejects a -0 prefix
  const double invalids[]={-1.0,double(NAN),double(INFINITY)};
  for(double invalid:invalids){
    iot::Event absent{};
    assert(iot::telemetry(scheduled+2,7838.9,b,0x1234,5,absent,true,invalid));
    assert(std::string(absent.json).find("current_a")==std::string::npos);
  }
  iot::Event unused{};
  assert(iot::telemetry(scheduled+2,7838.9,b,0x1234,6,unused,false,10));
  assert(std::string(unused.json).find("current_a")==std::string::npos);
  assert(std::string(repeat.json).find("current_a")==std::string::npos); // historical checkpoint stays kWh-only
  assert(!iot::freshCurrent(false,profiles::FORT,10,900,1000));
  assert(!iot::freshCurrent(true,profiles::HABUER,10,900,1000)); // no current register
  assert(!iot::freshCurrent(true,profiles::FORT,10,0,1000));
  assert(!iot::freshCurrent(true,profiles::FORT,-1,900,1000));
  assert(!iot::freshCurrent(true,profiles::FORT,NAN,900,1000));
  assert(!iot::freshCurrent(true,profiles::FORT,10,900,16001));
  assert(iot::freshCurrent(true,profiles::FORT,0,900,1000)); // measured zero is valid
  assert(iot::freshCurrent(true,profiles::ACREL_ADL400_VERIFIED,3,900,1000));
  assert(iot::freshCurrent(true,profiles::ACREL_ACR,3,900,1000));
  assert(iot::freshCurrent(true,profiles::ACREL_APM,3,900,1000));
  assert(iot::freshCurrent(true,profiles::FORT,3,UINT32_MAX-1000,100)); // millis wraparound

  // On-demand telemetry is only emitted for a newer, validated sample;
  // the heartbeat interval and scheduled checkpoint timestamps stay unchanged.
  // Historical backfill must not permanently disable live 10-minute readings
  // or the independent authenticated heartbeat.
  assert(iot::BACKFILL_BURST_LIMIT==3);
  assert(!iot::retryDelayPending(1000,0));
  assert(iot::retryDelayPending(1000,2000));
  assert(!iot::retryDelayPending(2000,2000));
  assert(!iot::retryDelayPending(2001,2000));
  // 64-bit deadlines stay expired even after 25, 50 or 100 days uptime.
  // Live snapshots expire on a 64-bit monotonic timeline, never on RTC edits.
  assert(!iot::liveRetryExpired(1000,1000,600000));
  assert(!iot::liveRetryExpired(600999,1000,600000));
  assert(iot::liveRetryExpired(601000,1000,600000));
  assert(iot::liveRetryExpired(86401000,1000,600000));
  assert(!iot::liveRetryExpired(999,1000,600000));
  assert(!iot::liveRetryExpired(601000,1000,0));
  const uint64_t near32=uint64_t(UINT32_MAX)-20u;
  assert(!iot::liveRetryExpired(near32+599999u,near32,600000));
  assert(iot::liveRetryExpired(near32+600000u,near32,600000));
  assert(iot::retryDelayPending(near32,near32+50u));
  assert(!iot::retryDelayPending(near32+50u,near32+50u));
  assert(!iot::retryDelayPending(near32+uint64_t(100)*86400000u,near32+50u));
  // An RTC backward-day recovery may proceed with disabled IoT, or only
  // after an enabled uploader proves the on-flash ACK cursor/absence.
  assert(iot::rtcRepairAckSafe(false,false));
  assert(iot::rtcRepairAckSafe(false,true));
  assert(!iot::rtcRepairAckSafe(true,false));
  assert(iot::rtcRepairAckSafe(true,true));
  // A corrupt persisted ACK cursor must never be treated as first boot.
  assert(!iot::cursorHistoryUnverifiable(false,false,false,false));
  assert(iot::cursorHistoryUnverifiable(true,false,false,false));
  assert(iot::cursorHistoryUnverifiable(false,true,false,false));
  assert(iot::cursorHistoryUnverifiable(true,true,false,false));
  assert(!iot::cursorHistoryUnverifiable(true,true,true,false));
  assert(!iot::cursorHistoryUnverifiable(true,true,false,true));
  assert(!iot::cursorHistoryUnverifiable(true,true,true,true));
  assert(!iot::backfillWindowExceeded(20762,0,30));
  assert(!iot::backfillWindowExceeded(20762,20761,30));
  assert(!iot::backfillWindowExceeded(20762,20732,30));
  assert(iot::backfillWindowExceeded(20763,20732,30));
  assert(!iot::backfillWindowExceeded(20732,20763,30)); // clock moved backward: handled elsewhere
  // Day-distance warning is independent of station and HTTPS response state.
  // Missing/future ACKs must never look like a known healthy archive window.
  {
    const auto missing=iot::backfillHealth(20760,0,30);
    assert(!missing.cursorKnown&&!missing.nearLimit&&!missing.windowExceeded);
    const auto reversed=iot::backfillHealth(20730,20760,30);
    assert(!reversed.cursorKnown&&reversed.lagDays==0);
    const auto fresh=iot::backfillHealth(20760,20760,30);
    assert(fresh.cursorKnown&&fresh.lagDays==0&&fresh.remainingDays==30&&!fresh.nearLimit);
    const auto warning=iot::backfillHealth(20760,20735,30);
    assert(warning.cursorKnown&&warning.lagDays==25&&warning.remainingDays==5&&warning.nearLimit&&!warning.windowExceeded);
    const auto boundary=iot::backfillHealth(20760,20730,30);
    assert(boundary.remainingDays==0&&boundary.nearLimit&&!boundary.windowExceeded);
    const auto beyond=iot::backfillHealth(20761,20730,30);
    assert(beyond.lagDays==31&&beyond.windowExceeded&&beyond.nearLimit);
    assert(beyond.windowExceeded==iot::backfillWindowExceeded(20761,20730,30));
    assert(!iot::backfillHealth(20760,20730,0).cursorKnown);
  }
  assert(!iot::yieldBackfill(0,true,true));
  assert(!iot::yieldBackfill(2,true,true));
  assert(!iot::yieldBackfill(3,false,false));
  assert(iot::yieldBackfill(3,true,false));
  assert(iot::yieldBackfill(3,false,true));
  assert(iot::TELEMETRY_PERIOD_MS==600000UL);
  assert(iot::HEARTBEAT_PERIOD_MS==60000UL);
  assert(iot::manualRefreshDue(1793840400UL,0,1793840402UL,1793840403UL));
  assert(!iot::manualRefreshDue(1793840400UL,1793840400UL,1793840402UL,1793840403UL));
  assert(!iot::manualRefreshDue(1793840400UL,0,1793840400UL,1793840403UL));
  assert(!iot::manualRefreshDue(1793840400UL,0,1793840399UL,1793840403UL));
  assert(!iot::manualRefreshDue(1793840400UL,0,1793840521UL,1793840521UL));
  assert(!iot::manualRefreshDue(1793840400UL,0,1793840402UL,1793840399UL));
  {
    // Device clock offsets from the website clock: -30, -2, 0 and +2 seconds.
    // The heartbeat that carried the request measured skew = website - device.
    constexpr uint32_t request=1793840400UL;
    for(int deviceOffset:{-30,-2,0,2}){
      const int32_t skew=-deviceOffset;
      const uint32_t atHeartbeat=uint32_t(int64_t(request)+deviceOffset+1);
      const uint32_t sample=uint32_t(int64_t(request)+deviceOffset+2);
      const uint32_t now=uint32_t(int64_t(request)+deviceOffset+3);
      assert(iot::manualRequestFresh(request,0,atHeartbeat,skew));
      assert(iot::manualRefreshDue(request,0,sample,now,skew));
      // A sample taken before the request on the device clock never serves it.
      assert(!iot::manualRefreshDue(request,0,uint32_t(int64_t(request)+deviceOffset-1),now,skew));
      // Expiry is measured on the website clock: 120 s still due, 121 s not.
      assert(iot::manualRefreshDue(request,0,sample,uint32_t(int64_t(request)+deviceOffset+120),skew));
      assert(!iot::manualRefreshDue(request,0,sample,uint32_t(int64_t(request)+deviceOffset+121),skew));
      assert(!iot::manualRefreshDue(request,request,sample,now,skew)); // already served
      // Without the offset a clock behind the website rejected the request.
      if(deviceOffset<0)assert(!iot::manualRequestFresh(request,0,atHeartbeat,0)||
                              !iot::manualRefreshDue(request,0,sample,now,0));
    }
  }
  // Presence contract v0.11.48: an authenticated contact, NOT a reading.
  iot::Event pulse{};
  assert(iot::heartbeat(b,pulse));
  assert(pulse.id[0]==0&&pulse.size==strlen(pulse.json));
  const std::string heartbeatBody=pulse.json;
  assert(heartbeatBody=="{\"schema_version\":1,\"event_type\":\"heartbeat\",\"device_id\":\"dev_source\",\"meter_id\":\"meter_1\",\"meter_profile\":\"fort\"}");
  for(const char *forbidden:{"event_id","readings","captured_at","started_at","scheduled_at","timestamp","quality","active_energy_kwh"})
    assert(heartbeatBody.find(forbidden)==std::string::npos);
  iot::Binding missingHeartbeatBinding{};
  assert(!iot::heartbeat(missingHeartbeatBinding,pulse));
  assert(iot::heartbeat(b,pulse)); // invalid attempt did not retain a partial payload
  assert(iot::heartbeatAckFields(200,"heartbeat","dev_source",b));
  assert(!iot::heartbeatAckFields(201,"heartbeat","dev_source",b));
  assert(!iot::heartbeatAckFields(200,"telemetry","dev_source",b));
  assert(!iot::heartbeatAckFields(200,"heartbeat","other",b));
  assert(!iot::heartbeatAckFields(200,nullptr,"dev_source",b));
  assert(!iot::heartbeatAckFields(200,"heartbeat",nullptr,b));
  assert(iot::heartbeatDue(12345,0));
  assert(!iot::heartbeatDue(60999,1000));
  assert(iot::heartbeatDue(61000,1000));
  assert(!iot::heartbeatDue(1000,UINT32_MAX-1000)); // wraparound
  assert(iot::heartbeatDue(61000,UINT32_MAX-1000));
  // A transient proxy/captive-portal response is not proof of an invalid
  // device. Only known server/iot.js rejection codes can permanently block.
  assert(iot::confirmedIngestRejection(400,"INVALID_IOT_EVENT"));
  assert(iot::confirmedIngestRejection(400,"INVALID_INPUT"));
  assert(iot::confirmedIngestRejection(401,"DEVICE_UNAUTHORIZED"));
  assert(iot::confirmedIngestRejection(403,"DEVICE_BINDING_MISMATCH"));
  assert(iot::confirmedIngestRejection(409,"EVENT_CONFLICT"));
  assert(iot::confirmedIngestRejection(413,"BODY_TOO_LARGE"));
  assert(iot::confirmedIngestRejection(415,"INVALID_CONTENT_TYPE"));
  assert(!iot::confirmedIngestRejection(200,"heartbeat"));
  assert(!iot::confirmedIngestRejection(201,""));
  assert(!iot::confirmedIngestRejection(302,"REDIRECT"));
  assert(!iot::confirmedIngestRejection(400,"proxy_rejection"));
  assert(!iot::confirmedIngestRejection(401,"LOGIN_REQUIRED"));
  assert(!iot::confirmedIngestRejection(403,"CAPTIVE_PORTAL"));
  assert(!iot::confirmedIngestRejection(404,"NOT_FOUND"));
  assert(!iot::confirmedIngestRejection(409,"ALREADY_EXISTS"));
  assert(!iot::confirmedIngestRejection(503,"IOT_NOT_CONFIGURED"));
  assert(!iot::confirmedIngestRejection(401,nullptr));
  // A heartbeat has no day/slot and cannot affect persisted checkpoint IDs.
  assert(pulse.day==0&&pulse.index==0);
  assert(std::string(repeat.json).find("\"event_type\":\"checkpoint\"")!=std::string::npos);

  // Maximum website identifiers and energy/current decimals still fit in fixed payload.
  iot::Binding maximum{};
  const std::string longest(64,'X');
  strcpy(maximum.device,longest.c_str());strcpy(maximum.meter,longest.c_str());
  strcpy(maximum.profile,longest.c_str());
  assert(iot::valid(maximum));
  char limit[40];assert(iot::primaryText(1000000000000.0,limit));
  assert(!strcmp(limit,"1000000000000.000000"));
  assert(!iot::primaryText(1000000000000.1,limit));
  iot::Event largest{};
  assert(iot::telemetry(scheduled+2,1000000000000.0,maximum,0xffffffff,0xffffffff,
                        largest,true,1000000000000.0));
  assert(largest.size==strlen(largest.json)&&largest.size<sizeof(largest.json));
  assert(strlen(largest.id)<=64);
  iot::Event largestHeartbeat{};
  assert(iot::heartbeat(maximum,largestHeartbeat));
  assert(largestHeartbeat.size==strlen(largestHeartbeat.json)&&
         largestHeartbeat.size<sizeof(largestHeartbeat.json));
  assert(largestHeartbeat.id[0]==0);
  {
    constexpr uint32_t slot=1764565500; // 2025-12-01T05:05:00Z
    iot::Binding gas;
    strcpy(gas.device,"flow-01");
    strcpy(gas.meter,"meterflow-01");
    strcpy(gas.profile,"gas-turbine");
    flow_meter::Sample sample;
    sample.total=1234.567;
    sample.standard=12.345f;
    sample.actual=11.9f;
    sample.pressure=101.3f;
    sample.temperature=-1.25f;
    iot::Event trend;
    const char expected[]=
      "{\"schema_version\":1,\"device_id\":\"flow-01\",\"meter_id\":\"meterflow-01\","
      "\"meter_profile\":\"gas-turbine\",\"event_type\":\"trend\",\"event_id\":\"gast_20251201T0505Z\","
      "\"scheduled_at\":\"2025-12-01T05:05:00Z\",\"captured_at\":\"2025-12-01T05:05:01Z\","
      "\"quality\":\"valid\",\"readings\":{\"standard_volume_nm3\":\"1234.567000\","
      "\"standard_flow_nm3h\":\"12.345000\",\"actual_flow_m3h\":\"11.900000\","
      "\"pressure_kpa\":\"101.300000\",\"temperature_c\":\"-1.250000\"}}";
    assert(iot::gasTrend(slot,slot+1,sample,gas,trend));
    assert(trend.size==sizeof(expected)-1&&!strcmp(trend.json,expected));
    assert(!strcmp(trend.id,"gast_20251201T0505Z"));
    assert(!trend.day&&!trend.index);
    assert(iot::gasTrend(slot,slot,sample,gas,trend));
    assert(iot::gasTrend(slot,slot+120,sample,gas,trend));
    assert(!iot::gasTrend(slot,slot+121,sample,gas,trend));
    assert(!iot::gasTrend(slot,slot-1,sample,gas,trend));
    assert(!iot::gasTrend(slot+1,slot+1,sample,gas,trend));
    sample.actual=NAN;
    sample.pressure=INFINITY;
    sample.temperature=-INFINITY;
    assert(iot::gasTrend(slot,slot,sample,gas,trend));
    for(const char *field:{"actual_flow_m3h","pressure_kpa","temperature_c","alarms","started_at"})
      assert(!strstr(trend.json,field));
    sample.standard=NAN;
    assert(!iot::gasTrend(slot,slot,sample,gas,trend));
    sample.standard=-1;
    assert(!iot::gasTrend(slot,slot,sample,gas,trend));
    sample.standard=FLT_MAX;
    sample.total=INFINITY;
    assert(!iot::gasTrend(slot,slot,sample,gas,trend));
    sample.total=double(flow_meter::TOTAL_HIGH_MAX)*flow_meter::TOTAL_COMPONENT_SCALE+99.999999;
    sample.actual=sample.pressure=FLT_MAX;
    sample.temperature=-FLT_MAX;
    memset(gas.device,'d',64);
    memset(gas.meter,'m',64);
    assert(iot::gasTrend(slot,slot+30,sample,gas,trend));
    assert(trend.size+64<sizeof(trend.json)); // Margin even at maximum ID and metric widths.

    assert(iot::trendSlot(slot+299)==slot&&iot::trendSlot(slot+300)==slot+300);
    assert(iot::trendDue(slot,0,slot,0));
    assert(iot::trendDue(slot+33,slot-300,slot+30,3499));
    assert(!iot::trendDue(slot+33,slot-300,slot+30,3500));
    assert(iot::trendDue(slot+120,0,slot+120,0));
    assert(!iot::trendDue(slot+121,0,slot+121,0));
    assert(!iot::trendDue(slot,0,slot+1,0));
    assert(!iot::trendDue(slot,0,slot-1,0));
    assert(!iot::trendDue(slot,slot,slot,0));
    assert(!iot::trendDue(slot,slot+300,slot,0));
    assert(!iot::trendDue(slot+300,slot,slot+30,0));
  }
  {
    using namespace flow_meter;
    const uint32_t previousHour=scheduled-HOUR_SECONDS;
    assert(retryPendingHourOutsideFlow(scheduled,false,false));
    assert(!retryPendingHourOutsideFlow(scheduled,false,true));
    assert(!retryPendingHourOutsideFlow(scheduled,true,false));
    assert(!retryPendingHourOutsideFlow(0,false,false));
    const uint32_t today=scheduled/86400;
    assert(!iot::gasBackfillWindowExceeded(today,0));
    assert(!iot::gasBackfillWindowExceeded(today,today-RETENTION_DAYS+1));
    assert(iot::gasBackfillWindowExceeded(today,today-RETENTION_DAYS));
    assert(!iot::gasBackfillWindowExceeded(today,today+1));
    HourGate gate;
    assert(!gate.due(scheduled+1)); // Reboot or mode entry in the window.
    assert(!gate.due(scheduled+HOUR_SECONDS-1));
    assert(gate.due(scheduled+HOUR_SECONDS)&&gate.begin(scheduled+HOUR_SECONDS)==scheduled+HOUR_SECONDS);
    assert(!gate.due(scheduled+HOUR_SECONDS+1)); // Immutable one-shot request.
    assert(!gate.due(scheduled+2*HOUR_SECONDS-1));
    gate.interrupt(); // Switching away, then resuming around the boundary.
    assert(!gate.due(scheduled+2*HOUR_SECONDS));
    assert(!gate.due(scheduled+3*HOUR_SECONDS+CAPTURE_WINDOW_SECONDS+1));
    {
      // A failed boundary read reopens only inside the capture window.
      const uint32_t h=scheduled+5*HOUR_SECONDS;
      HourGate retry;
      assert(!retry.due(h-1));
      assert(retry.begin(h)==h&&!retry.due(h+1));
      retry.retry(h);
      assert(retry.due(h+2)&&retry.begin(h+2)==h);
      retry.retry(h);
      assert(!retry.due(h+CAPTURE_WINDOW_SECONDS+1)); // Never a late value.
      retry.retry(h+HOUR_SECONDS); // A different hour is ignored.
      assert(!retry.due(h+CAPTURE_WINDOW_SECONDS+2));
    }
    // Archive uploads keep clear of the boundary read; live posts are not held here.
    assert(!hourWindowProtected(scheduled-UPLOAD_HOLD_MARGIN_SECONDS-1));
    assert(hourWindowProtected(scheduled-UPLOAD_HOLD_MARGIN_SECONDS));
    assert(hourWindowProtected(scheduled));
    assert(hourWindowProtected(scheduled+CAPTURE_WINDOW_SECONDS+UPLOAD_HOLD_MARGIN_SECONDS));
    assert(!hourWindowProtected(scheduled+CAPTURE_WINDOW_SECONDS+UPLOAD_HOLD_MARGIN_SECONDS+1));
    assert(!admitted(scheduled,scheduled-1,scheduled));
    assert(!admitted(scheduled,scheduled+1,scheduled));
    assert(!admitted(scheduled,scheduled,scheduled+REQUEST_WINDOW_SECONDS+1));
    assert(!admitted(scheduled,scheduled+CAPTURE_WINDOW_SECONDS,scheduled+CAPTURE_WINDOW_SECONDS+1));
    assert(admitted(scheduled,scheduled+3,scheduled+5));
    uint8_t optionalReadings[WORD_COUNT*2]={};
    const uint8_t minusOne[]={0,0,0xbf,0x80}; // Float32 CDAB.
    for(unsigned field=0;field<4;++field)
      memcpy(optionalReadings+4*field,minusOne,sizeof(minusOne));
    Sample optional;
    assert(decodeSample(optionalReadings,optional)&&optional.total==0);
    assert(optional.temperature==-1&&isnan(optional.pressure)&&isnan(optional.actual)&&isnan(optional.standard));
    HourlyRecord first,second;
    first.started=previousHour;first.captured=previousHour+1;first.sample.total=99999999;
    second.started=scheduled+1;second.captured=scheduled+2;second.sample.total=4;
    double delta=0;
    assert(consumption(previousHour,first,scheduled,second,DEFAULT_ROLLOVER,delta)&&delta==5);
    first.sample.total=DEFAULT_ROLLOVER;
    assert(consumption(previousHour,first,scheduled,second,DEFAULT_ROLLOVER,delta)&&delta==4);
    assert(!consumption(previousHour-HOUR_SECONDS,first,scheduled,second,DEFAULT_ROLLOVER,delta));
    first.sample.total=300;
    assert(!consumption(previousHour,first,scheduled,second,DEFAULT_ROLLOVER,delta));
    second.sample.total=310;
    assert(consumption(previousHour,first,scheduled,second,DEFAULT_ROLLOVER,delta)&&delta==10);
    HourlyDay day,readback;day.number=scheduled/86400;day.records[1]=second;
    uint8_t bytes[HOURLY_DAY_BYTES];
    encodeHourlyDay(day,bytes);
    assert(decodeHourlyDay(bytes,readback)&&hourlyExtends(day,readback)&&hourlyExtends(readback,day));
    readback.records[1].sample.total+=1;
    assert(!hourlyExtends(readback,day));
    bytes[10]^=1;
    assert(!decodeHourlyDay(bytes,readback));

    iot::Binding gas=b;strcpy(gas.profile,PROFILE_KEY);
    second.sample.pressure=-1;second.sample.actual=-0.1f;second.sample.standard=NAN;
    second.sample.temperature=-11.25f;
    iot::Event hourly,live;
    assert(!iot::gasCheckpoint(scheduled,second,b,hourly));
    assert(!iot::checkpoint(tracker.day,4,gas,hourly));
    assert(iot::gasCheckpoint(scheduled,second,gas,hourly)&&!strcmp(hourly.id,"gas_20261105T01Z"));
    assert(hourly.day==scheduled/86400&&hourly.index==1);
    assert(strstr(hourly.json,R"("scheduled_at":"2026-11-05T01:00:00Z")"));
    assert(strstr(hourly.json,R"("started_at":"2026-11-05T01:00:01Z")"));
    assert(strstr(hourly.json,R"("captured_at":"2026-11-05T01:00:02Z")"));
    assert(iot::gasLive(second.captured,second.sample,1u<<PRESSURE_LOW,gas,live));
    assert(!live.id[0]&&!strstr(live.json,"event_id")&&!strstr(live.json,"scheduled_at")&&!strstr(live.json,"started_at"));
    assert(strstr(live.json,R"("event_type":"live")")&&strstr(live.json,R"("alarms":["pressure_low"])"));
    assert(strstr(live.json,R"("temperature_c":"-11.250000")")&&strstr(live.json,R"("standard_volume_nm3":"310.000000")"));
    char decimalText[50];
    assert(iot::gasFloatDecimal(290.818f,false,decimalText)&&!strcmp(decimalText,"290.818000"));
    assert(iot::gasFloatDecimal(0.000056f,false,decimalText)&&!strcmp(decimalText,"0.000056"));
    for(const char *field:{"pressure_kpa","actual_flow_m3h","standard_flow_nm3h"})
      assert(!strstr(live.json,field)&&!strstr(hourly.json,field));
    for(const char *field:{"active_energy_kwh","current_a","current_l1_a"})
      assert(!strstr(live.json,field)&&!strstr(hourly.json,field));
    for(const char *field:{"standard_volume_nm3","standard_flow_nm3h","actual_flow_m3h","pressure_kpa","temperature_c","alarms"})
      assert(!strstr(powerCheckpointFixture,field)&&!strstr(powerTelemetryFixture,field)&&!strstr(pulse.json,field));
    strcpy(gas.device,longest.c_str());strcpy(gas.meter,longest.c_str());
    second.sample.temperature=-FLT_MAX;second.sample.pressure=FLT_MAX;
    second.sample.actual=FLT_MAX;second.sample.standard=FLT_MAX;
    assert(iot::gasLive(second.captured,second.sample,15,gas,live));
    assert(iot::gasCheckpoint(scheduled,second,gas,hourly));
  }
  {
    using namespace flow_meter;
    Alarms alarms;
    AlarmSettings settings;
    Sample sample;
    settings.enabled=(1u<<PRESSURE_LOW)|(1u<<LINK_LOST);
    settings.thresholds[PRESSURE_LOW]=Threshold{100,5};
    sample.pressure=99;
    alarms.update(1000,settings,&sample,false);
    alarms.update(2000,settings,&sample,false);
    alarms.update(5500,settings,nullptr,true);
    assert(!alarms.active); // A stale or failed sample cannot complete the debounce.
    alarms.update(6000,settings,&sample,false);
    alarms.update(7000,settings,&sample,false);
    alarms.update(8000,settings,&sample,false);
    assert(alarms.active==(1u<<PRESSURE_LOW));
    sample.pressure=104;
    alarms.update(9000,settings,&sample,false);
    alarms.update(10000,settings,&sample,false);
    alarms.update(11000,settings,&sample,false);
    assert(alarms.active==(1u<<PRESSURE_LOW)); // Inside the hysteresis band.
    alarms.update(20999,settings,nullptr,false);
    assert(alarms.active==(1u<<PRESSURE_LOW));
    alarms.update(21000,settings,nullptr,false);
    assert(alarms.active==settings.enabled);
    sample.pressure=105;
    alarms.update(22000,settings,&sample,false);
    alarms.update(23000,settings,&sample,false);
    assert(alarms.active==settings.enabled);
    alarms.update(24000,settings,&sample,false);
    assert(!alarms.active);

    settings.enabled=(1u<<PRESSURE_HIGH)|(1u<<FLOW_HIGH);
    settings.thresholds[PRESSURE_HIGH]=Threshold{110,3};
    settings.thresholds[FLOW_HIGH]=Threshold{50,2};
    sample.pressure=112;sample.standard=52;
    for(uint32_t now=25000;now<=27000;now+=1000)alarms.update(now,settings,&sample,false);
    assert(alarms.active==settings.enabled);
    sample.pressure=109;sample.standard=49;
    for(uint32_t now=28000;now<=30000;now+=1000)alarms.update(now,settings,&sample,false);
    assert(alarms.active==settings.enabled);
    sample.pressure=107;sample.standard=48;
    for(uint32_t now=31000;now<=33000;now+=1000)alarms.update(now,settings,&sample,false);
    assert(!alarms.active);
  }
  {
    assert(!iot::readingClockSafe(false,true,0));
    assert(!iot::readingClockSafe(true,false,0));
    for(int64_t skew:{0,86400,-240})assert(iot::readingClockSafe(true,true,skew));
    for(int64_t skew:{-241,-100000})assert(!iot::readingClockSafe(true,true,skew));

    for(int http:{400,409,413,415})assert(iot::heartbeatSurvivesReadingRejection(http));
    for(int http:{401,403,200,429,500})assert(!iot::heartbeatSurvivesReadingRejection(http));

    const std::string device(64,'a');
    char ack[iot::RESPONSE_BODY_BYTES]={};
    const int size=snprintf(ack,sizeof(ack),
      "{\"event_type\":\"heartbeat\",\"device_id\":\"%s\",\"server_time\":\"2026-12-01T17:15:27.901Z\","
      "\"live_until_utc\":1796145372,\"heartbeat_interval_seconds\":15,\"live_interval_seconds\":2}",
      device.c_str());
    assert(size>0&&size_t(size)==strlen(ack)&&strlen(ack)<iot::RESPONSE_BODY_BYTES-1);
  }
  {
    // Website heartbeat time vs DS3231: parse, sign, bounds and live-window reference.
    uint32_t t=0;
    assert(iot::parseIsoUtc("2026-12-01T17:15:27.901Z",t)&&t==1796145327UL);
    assert(iot::parseIsoUtc("2026-12-01T17:15:27Z",t)&&t==1796145327UL);
    assert(iot::parseIsoUtc("2028-02-29T00:00:00Z",t));
    assert(!iot::parseIsoUtc("2027-02-29T00:00:00Z",t));
    assert(!iot::parseIsoUtc("2026-12-01T17:15:27+07:00",t));
    assert(!iot::parseIsoUtc("2026-12-01T17:15:27.Z",t));
    assert(!iot::parseIsoUtc("2026-12-01 17:15:27Z",t));
    assert(!iot::parseIsoUtc("",t)&&!iot::parseIsoUtc(nullptr,t));
    int32_t skew=0;
    assert(iot::clockSkew(1796145300UL,"2026-12-01T17:15:27.901Z",skew)&&skew==27);
    assert(iot::clockSkew(1796145400UL,"2026-12-01T17:15:27Z",skew)&&skew==-73);
    assert(!iot::clockSkew(0,"2026-12-01T17:15:27Z",skew));
    assert(!iot::clockSkew(1796145327UL-86401,"2026-12-01T17:15:27Z",skew));
    int64_t rawSkew=0;
    assert(iot::rawClockSkew(1796145327UL-172800,"2026-12-01T17:15:27.901Z",rawSkew)&&rawSkew==172800);
    assert(iot::rawClockSkew(1796145327UL+172800,"2026-12-01T17:15:27.901Z",rawSkew)&&rawSkew==-172800);
    assert(!iot::rawClockSkew(1796145327UL,"",rawSkew));
    assert(!iot::rawClockSkew(0,"2026-12-01T17:15:27.901Z",rawSkew));
    assert(!iot::clockSkewWarning(true,10)&&iot::clockSkewWarning(true,11)&&iot::clockSkewWarning(true,-11));
    assert(!iot::clockSkewWarning(false,500));
    // A device 73 s fast still honours a 45 s live window measured on the server clock.
    const uint32_t until=1796145327UL+45;
    assert(1796145400UL>=until);
    assert(iot::serverReferencedUTC(1796145400UL,true,-73)<until);
    assert(iot::serverReferencedUTC(1796145400UL,false,-73)==1796145400UL);
  }
  std::cout<<"PASS: byte-identical power bodies, isolated gas wire format, hourly admission/CRC/rollover/gaps and alarm debounce/hysteresis, website clock skew\n";
  std::cout<<"IoT website v1 wire-contract tests passed\n";
  return 0;
}
