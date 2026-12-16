// SPDX-License-Identifier: GPL-3.0-only
#include "lora_app_payload.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <limits>
using namespace fort;
using namespace fort::lora_app;

namespace {
// Copies of the published vectors. This executable does not read fixture files.
const char CHECKPOINT_HEX[]="4d010100041a510102000000000000f03f";
const char CHECKPOINT_JSON[]=R"({"schema_version":1,"event_id":"cp_20762_04","device_id":"dev_station","meter_id":"meter_1","meter_profile":"fort","event_type":"checkpoint","captured_at":"2026-11-05T01:00:02Z","quality":"valid","readings":{"active_energy_kwh":"1.000000"},"scheduled_at":"2026-11-05T01:00:00Z","started_at":"2026-11-05T01:00:01Z"})";
const char TELEMETRY_HEX[]="4d01020001403020108070605012d5eb6a000000002486ea40e0e9f642";
const char TELEMETRY_JSON[]=R"({"schema_version":1,"event_id":"live_10203040_50607080","device_id":"dev_station","meter_id":"meter_1","meter_profile":"fort","event_type":"telemetry","captured_at":"2026-11-05T01:00:02Z","quality":"valid","readings":{"active_energy_kwh":"54321.125000","current_a":"123.456787"}})";
const char GAS_HEX[]="4d0103011a51010200000000d21cf840000090c0b4689143000044410000fb42";
const char GAS_JSON[]=R"({"schema_version":1,"event_id":"gas_20261105T01Z","device_id":"dev_station","meter_id":"meter_1","meter_profile":"gas-turbine","event_type":"checkpoint","scheduled_at":"2026-11-05T01:00:00Z","started_at":"2026-11-05T01:00:01Z","captured_at":"2026-11-05T01:00:02Z","quality":"valid","readings":{"standard_volume_nm3":"98765.125000","standard_flow_nm3h":"125.500000","actual_flow_m3h":"12.250000","pressure_kpa":"290.818000","temperature_c":"-4.500000"}})";
const char TELEMETRY_NO_CURRENT_HEX[]="4d01020000403020108170605012d5eb6a000000002486ea40";
const char TELEMETRY_NO_CURRENT_JSON[]=R"({"schema_version":1,"event_id":"live_10203040_50607081","device_id":"dev_station","meter_id":"meter_1","meter_profile":"fort","event_type":"telemetry","captured_at":"2026-11-05T01:00:02Z","quality":"valid","readings":{"active_energy_kwh":"54321.125000"}})";

void sameEvent(const iot::Event &a,const iot::Event &b){
  assert(a.size==b.size&&a.size==strlen(a.json)&&b.size==strlen(b.json));
  assert(!memcmp(a.json,b.json,a.size));
  assert(!strcmp(a.id,b.id)&&a.day==b.day&&a.index==b.index);
}

void invalidRecord(const Record &r){
  uint8_t bytes[MAX_BYTES],untouched[MAX_BYTES];
  memset(bytes,0xa5,sizeof(bytes));memcpy(untouched,bytes,sizeof(bytes));
  assert(!encode(r,bytes)&&!memcmp(bytes,untouched,sizeof(bytes)));
}

void checkVector(const Record &r,const iot::Binding &binding,const iot::Event &direct,
                 size_t expectedSize,const char *hex,const char *json){
  uint8_t bytes[MAX_BYTES],again[MAX_BYTES],bad[MAX_BYTES+1];
  const size_t size=encode(r,bytes);
  assert(size==expectedSize&&size<=PAYLOAD_CEILING);
  if(hex){
    const char digits[]="0123456789abcdef";
    assert(strlen(hex)==size*2);
    for(size_t i=0;i<size;++i){
      assert(hex[2*i]==digits[bytes[i]>>4]);
      assert(hex[2*i+1]==digits[bytes[i]&15]);
    }
  }
  Record decoded{};
  assert(decode(bytes,size,decoded)&&encode(decoded,again)==size);
  assert(!memcmp(bytes,again,size));
  iot::Event reconstructed{};
  assert(toWebsiteEvent(decoded,binding,reconstructed));
  sameEvent(direct,reconstructed);
  if(json)assert(!strcmp(json,reconstructed.json));

  iot::Binding mismatch=binding;
  strcpy(mismatch.profile,r.kind==GAS_HOURLY?"fort":flow_meter::PROFILE_KEY);
  assert(!toWebsiteEvent(decoded,mismatch,reconstructed));
  assert(!decode(nullptr,size,decoded));
  for(size_t i=0;i<size;++i)assert(!decode(bytes,i,decoded));
  memcpy(bad,bytes,size);bad[size]=0;
  assert(!decode(bad,size+1,decoded));

  const bool isGas=r.kind==GAS_HOURLY,isTelemetry=r.kind==POWER_TELEMETRY;
  const struct { size_t offset; uint8_t value; } corruptions[]={
    {0,0},{1,2},{2,4},{3,uint8_t(isGas?flow_meter::HOURS_PER_DAY:255)}
  };
  for(const auto &c:corruptions){
    memcpy(bad,bytes,size);bad[c.offset]=c.value;
    assert(!decode(bad,size,decoded));
  }
  const size_t keyOffset=isGas?4:5;
  memcpy(bad,bytes,size);memset(bad+keyOffset,0,isTelemetry?4:2);
  assert(!decode(bad,size,decoded));
  Record invalid=r;invalid.key=0;invalidRecord(invalid);
  if(isTelemetry){
    for(unsigned bit=0;bit<8;++bit){
      memcpy(bad,bytes,size);bad[4]^=uint8_t(1u<<bit);
      assert(!decode(bad,size,decoded));
    }
    memcpy(bad,bytes,size);memset(bad+9,0,4);
    assert(!decode(bad,size,decoded));
    invalid=r;invalid.sequence=0;invalidRecord(invalid);
  }else{
    memcpy(bad,bytes,size);
    flow_meter::putNumber<uint16_t>(bad+keyOffset,uint16_t(UINT16_MAX));
    assert(!decode(bad,size,decoded));
    if(!isGas){
      memcpy(bad,bytes,size);bad[4]=CAPTURE_COUNT;
      assert(!decode(bad,size,decoded));
    }
  }

  for(double nonfinite:{std::numeric_limits<double>::quiet_NaN(),
                        std::numeric_limits<double>::infinity()}){
    invalid=r;
    if(isGas)invalid.gas.total=nonfinite;
    else invalid.energy=nonfinite;
    invalidRecord(invalid);
    memcpy(bad,bytes,size);
    flow_meter::putNumber<uint64_t>(bad+(isGas?8:isTelemetry?17:9),nonfinite);
    assert(!decode(bad,size,decoded));
    if(r.currentPresent){
      invalid=r;invalid.currentA=nonfinite;invalidRecord(invalid);
      memcpy(bad,bytes,size);flow_meter::putNumber<uint32_t>(bad+25,float(nonfinite));
      assert(!decode(bad,size,decoded));
    }
  }
  // Every failed decode leaves the last accepted record available.
  assert(encode(decoded,again)==size&&!memcmp(bytes,again,size));
}

void checkWindow(Record r){
  const bool isGas=r.kind==GAS_HOURLY;
  const uint32_t day=CLOCK_MAX_UTC/86400;
  r.key=day;
  const uint32_t target=isGas?flow_meter::hourAt(day,r.index):captureTarget(day,r.index);
  const size_t startOffset=isGas?6:7,endOffset=startOffset+1;
  uint8_t bytes[MAX_BYTES];
  Record decoded{};

  r.started=target;r.captured=target+2;
  size_t size=encode(r,bytes);
  assert(size&&bytes[startOffset]==0&&bytes[endOffset]==2);
  assert(decode(bytes,size,decoded)&&decoded.key==day&&
         decoded.started==r.started&&decoded.captured==r.captured);
  bytes[endOffset]=3;
  assert(!decode(bytes,size,decoded));
  ++r.captured;invalidRecord(r);

  r.started=target+3;r.captured=target+5;
  size=encode(r,bytes);
  assert(size&&bytes[startOffset]==3&&bytes[endOffset]==5&&decode(bytes,size,decoded));
  bytes[endOffset]=6;assert(!decode(bytes,size,decoded));
  bytes[endOffset]=2;assert(!decode(bytes,size,decoded));
  ++r.captured;invalidRecord(r);
  r.captured=target+2;invalidRecord(r);

  r.started=target-1;r.captured=target+1;invalidRecord(r);
  r.started=target+3;r.captured=target+5;
  r.key=UINT16_MAX;invalidRecord(r);
  ++r.key;invalidRecord(r);
}
}

int main(){
  iot::Binding power;strcpy(power.device,"dev_station");strcpy(power.meter,"meter_1");
  strcpy(power.profile,"fort");
  iot::Binding gas=power;strcpy(gas.profile,flow_meter::PROFILE_KEY);
  const uint32_t day=20762;
  const uint32_t scheduled=captureTarget(day,4);
  CaptureSource source;source.meterId=1;source.baud=9600;source.slave=1;source.parity='N';
  source.ptNum=source.ptDen=source.ct=1;
  CaptureTracker tracker;tracker.newDay(day);
  assert(tracker.sample(scheduled+1,scheduled+2,1000,source));
  const MeterCapture &point=tracker.day.points[4];

  Record checkpoint{};
  checkpoint.kind=POWER_CHECKPOINT;checkpoint.profile=point.source.profile;
  checkpoint.index=4;checkpoint.key=tracker.day.number;
  checkpoint.started=point.startedUTC;checkpoint.captured=point.capturedUTC;checkpoint.energy=point.energy;
  iot::Event direct{};
  assert(iot::checkpoint(tracker.day,4,power,direct));
  checkVector(checkpoint,power,direct,17,CHECKPOINT_HEX,CHECKPOINT_JSON);

  Record telemetry{};
  telemetry.kind=POWER_TELEMETRY;telemetry.profile=profiles::FORT;
  telemetry.key=0x10203040;telemetry.sequence=0x50607080;telemetry.captured=scheduled+2;
  telemetry.energy=54321.125;telemetry.currentA=123.456789;telemetry.currentPresent=true;
  assert(iot::telemetry(telemetry.captured,telemetry.energy,power,telemetry.key,telemetry.sequence,
                        direct,true,double(float(telemetry.currentA))));
  checkVector(telemetry,power,direct,29,TELEMETRY_HEX,TELEMETRY_JSON);
  assert(toWebsiteEvent(telemetry,power,direct)&&!strcmp(direct.json,TELEMETRY_JSON));
  Record overflow=telemetry;overflow.currentA=std::numeric_limits<double>::max();
  invalidRecord(overflow);
  telemetry.currentPresent=false;
  ++telemetry.sequence;
  assert(iot::telemetry(telemetry.captured,telemetry.energy,power,telemetry.key,telemetry.sequence,direct));
  checkVector(telemetry,power,direct,25,TELEMETRY_NO_CURRENT_HEX,TELEMETRY_NO_CURRENT_JSON);
  assert(!strstr(direct.json,"current_a"));

  flow_meter::HourlyRecord hourly{};
  hourly.started=scheduled+1;hourly.captured=scheduled+2;
  hourly.sample.total=98765.125;hourly.sample.standard=125.5f;hourly.sample.actual=12.25f;
  hourly.sample.pressure=290.818f;hourly.sample.temperature=-4.5f;
  Record gasRecord{};
  gasRecord.kind=GAS_HOURLY;gasRecord.profile=GAS_PROFILE;gasRecord.index=1;gasRecord.key=day;
  gasRecord.started=hourly.started;gasRecord.captured=hourly.captured;gasRecord.gas=hourly.sample;
  assert(iot::gasCheckpoint(scheduled,hourly,gas,direct));
  checkVector(gasRecord,gas,direct,PAYLOAD_CEILING,GAS_HEX,GAS_JSON);
  hourly.sample.pressure=std::numeric_limits<float>::quiet_NaN();
  hourly.sample.standard=std::numeric_limits<float>::infinity();
  gasRecord.gas=hourly.sample;
  assert(iot::gasCheckpoint(scheduled,hourly,gas,direct));
  checkVector(gasRecord,gas,direct,PAYLOAD_CEILING,nullptr,nullptr);
  assert(!strstr(direct.json,"pressure_kpa")&&!strstr(direct.json,"standard_flow_nm3h"));

  // Link heartbeat: current and legacy layouts, with no website event.
  Record status{};
  status.kind=STATION_STATUS;status.profile=0;status.index=STATUS_CLOCK_VALID|STATUS_HTTPS_ONLINE;
  status.key=0x80000001;status.sequence=7;
  assert(deviceFingerprint("")==0&&deviceFingerprint("dev_source")==0x7c98d70e);
  status.deviceFingerprint=deviceFingerprint("dev_source");
  uint8_t statusBytes[MAX_BYTES];
  assert(encode(status,statusBytes)==17);
  const uint8_t statusVector[17]={0x4D,1,4,0,0x0C,0x01,0,0,0x80,7,0,0,0,0x0e,0xd7,0x98,0x7c};
  assert(!memcmp(statusBytes,statusVector,sizeof(statusVector)));
  Record statusBack{};
  assert(decode(statusBytes,17,statusBack)&&statusBack.deviceFingerprint==0x7c98d70e);
  assert(decode(statusBytes,13,statusBack)&&statusBack.kind==STATION_STATUS&&statusBack.index==0x0C&&
         statusBack.key==0x80000001&&statusBack.sequence==7&&statusBack.profile==0&&
         statusBack.deviceFingerprint==0);
  for(size_t n : {12,14,15,16,18})assert(!decode(statusBytes,n,statusBack));
  assert(!toWebsiteEvent(status,power,direct));
  status.profile=GAS_PROFILE;assert(encode(status,statusBytes)==17);
  status.profile=profiles::FORT;assert(encode(status,statusBytes)==17);
  status.deviceFingerprint=0;
  assert(encode(status,statusBytes)==17&&decode(statusBytes,17,statusBack)&&!statusBack.deviceFingerprint);
  Record badStatus=status;badStatus.index=0x10;assert(!encode(badStatus,statusBytes));
  badStatus=status;badStatus.sequence=0;assert(!encode(badStatus,statusBytes));
  badStatus=status;badStatus.key=0;assert(!encode(badStatus,statusBytes));
  statusBytes[4]=0x10;assert(!decode(statusBytes,13,statusBack));

  checkWindow(checkpoint);
  checkWindow(gasRecord);
  std::cout<<"PASS: LoRa application payload v1 exact vectors, strict codec and byte-identical website bodies\n";
}
