#include <assert.h>
#include <iostream>
#include <cstdlib>
#undef assert
#define assert(x) do { if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<"\n";std::exit(1);} } while(0)
#include "FortDiagnostics.h"
#include "../include/meter_registry_store.h"
#include "flow_meter.h"
#include "gas_field_frames.h"
#include "settings_bank.h"
#include <map>
using namespace fort;
static FortDiagnostics *stopTarget=nullptr;static int cooperateCount=0,lastObservedKind=0;static bool resumed=false;
std::vector<uint8_t> response(std::initializer_list<uint8_t> bytes){std::vector<uint8_t> out(bytes);uint16_t crc=meterCRC(out.data(),out.size());out.push_back(uint8_t(crc));out.push_back(uint8_t(crc>>8));return out;}
struct RegistryBackend {
 std::map<std::string,std::vector<uint8_t>> values;bool failWrite=false,failRead=false;
 bool isKey(const char *key){return values.count(key);}
 size_t getBytesLength(const char *key){return values[key].size();}
 size_t getBytes(const char *key,void *out,size_t n){if(failRead)return 0;auto &v=values[key];if(v.size()<n)return 0;memcpy(out,v.data(),n);return n;}
 size_t putBytes(const char *key,const void *bytes,size_t n){if(failWrite)return 0;auto p=static_cast<const uint8_t*>(bytes);values[key]=std::vector<uint8_t>(p,p+n);return n;}
};
int main(){
 uint8_t out[6]={};
 {HardwareSerial port(1);FortDiagnostics engine(port);FortDiagnostics::Capture a,b;
  assert(engine.sameCaptureSettings(a,b));b.settings.manualDirection=false;assert(!engine.sameCaptureSettings(a,b));b=a;
  b.settings.settleUs=200;assert(!engine.sameCaptureSettings(a,b));b=a;
  b.settings.gapMs=300;assert(!engine.sameCaptureSettings(a,b));b=a;
  b.settings.dir=15;assert(!engine.sameCaptureSettings(a,b));
  engine.options.dir=15;assert(!engine.allowedPin(15)&&engine.allowedPin(16));
 }

 {HardwareSerial port(1);char log[8192];FortDiagnostics engine(port,log,sizeof(log));
  port.replies.push_back(response({1,3,4,0,0,0xC3,0x17}));assert(engine.readRegisters(engine.current,0x58,2,out));
  assert(meter::u32((out[0]<<8)|out[1],(out[2]<<8)|out[3])==49943);
  const uint8_t tx[]={1,3,0,0x58,0,2,0x45,0xD8};assert(port.transmitted[0]==std::vector<uint8_t>(tx,tx+8));
  assert(pinEvents.size()>=4);bool high=false,lowAfter=false;for(const auto &e:pinEvents){if(e.pin==heltec_board::PIN_RS485_DE&&e.value==HIGH)high=true;if(high&&e.pin==heltec_board::PIN_RS485_DE&&e.value==LOW)lowAfter=true;}assert(high&&lowAfter);
 }
 // Field fixture 57 exercises transport and decoder rejection paths.
 {HardwareSerial port(1);FortDiagnostics engine(port);uint8_t bytes[flow_meter::WORD_COUNT*2]={};
  const uint8_t frame[]={1,3,24,0x4D,0xF0,0x42,0x09,0x69,0x1D,0x43,0x91,0xFA,0x75,0x40,0xD4,
    0xB3,0x88,0x41,0x91,0,0,0x43,0x20,0x93,0xAB,0x42,0xBC,0x56,0x01};
  const uint8_t request[]={1,3,0,0,0,12,0x45,0xCF};
  assert(!engine.readRegisters(engine.current,0,12,out)&&port.transmitted.empty());
  port.replies.emplace_back(frame,frame+sizeof(frame));
  assert(engine.readRegisters(engine.current,0,12,bytes,sizeof(bytes)));
  assert(port.transmitted.back()==std::vector<uint8_t>(request,request+sizeof(request)));
  flow_meter::Sample sample;assert(flow_meter::decodeSample(bytes,sample));
  assert(fabs(sample.standard-18.212661743164)<1e-6&&fabs(sample.total-16094.288414001465)<1e-8);
  auto corrupt=std::vector<uint8_t>(frame,frame+sizeof(frame));corrupt.back()^=1;port.replies.push_back(corrupt);
  assert(!engine.readRegisters(engine.current,0,12,bytes,sizeof(bytes))&&engine.lastStatus==0xE3);
  assert(sample.standard>18); // A rejected block cannot mutate the accepted sample.
  port.replies.push_back(response({1,3,4,0,0,0,0}));
  assert(!engine.readRegisters(engine.current,0,12,bytes,sizeof(bytes))&&engine.lastStatus==0xE6);
  bytes[18]=0x7f;bytes[19]=0x80;assert(!flow_meter::decodeSample(bytes,sample)&&sample.standard>18);
  memcpy(bytes,frame+3,sizeof(bytes));bytes[16]=0x80;
  assert(!flow_meter::decodeSample(bytes,sample)); // Cumulative high must be an integer.
  memcpy(bytes,frame+3,sizeof(bytes));bytes[22]=0x42;bytes[23]=0xC8;
  assert(!flow_meter::decodeSample(bytes,sample)); // Low component has reached 100.
  memset(bytes,0,sizeof(bytes));bytes[18]=0x3F;bytes[19]=0x80;
  assert(flow_meter::decodeSample(bytes,sample)&&sample.total==100);
  memset(bytes,0,sizeof(bytes));assert(flow_meter::decodeSample(bytes,sample)&&sample.standard==0&&sample.total==0);
  flow_meter::Live live;assert(live.due(0)&&!live.fresh(0));
  live.accept(sample,UINT32_MAX-400,UINT32_MAX-400);assert(!live.due(400)&&live.due(600)&&live.fresh(600));
  assert(!live.fresh(4000));
  for(uint32_t t=600;t<=2600;t+=1000){live.reject(t);assert(!live.fresh(t));}
  assert(!live.due(7599)&&live.due(7600));live.accept(sample,7600,7600);assert(live.fresh(7600)&&live.due(8600));
  assert(!live.fresh(11100)&&!live.due(8600,60000));
 }
 {HardwareSerial port(1);FortDiagnostics engine(port);
  for(const auto &fixture:fixtures){
   assert(strlen(fixture.hex)==58);
   std::vector<uint8_t> frame;
   for(size_t i=0;i<strlen(fixture.hex);i+=2){
    const char hex[]={fixture.hex[i],fixture.hex[i+1],0};
    frame.push_back(uint8_t(strtoul(hex,nullptr,16)));
   }
   uint8_t bytes[flow_meter::WORD_COUNT*2]={};
   port.replies.push_back(frame);
   assert(engine.readRegisters(engine.current,flow_meter::ADDRESS,flow_meter::WORD_COUNT,bytes,sizeof(bytes)));
   flow_meter::Sample sample;assert(flow_meter::decodeSample(bytes,sample));
   assert(fabs(sample.standard-fixture.flow)<1e-6&&fabs(sample.total-fixture.total)<1e-8);
  }
  uint8_t optionalMissing[flow_meter::WORD_COUNT*2]={};
  optionalMissing[14]=0x7f;optionalMissing[15]=0xc0; // Non-finite standard flow, valid zero total.
  flow_meter::Sample sample;
  assert(flow_meter::decodeSample(optionalMissing,sample)&&!isfinite(sample.standard)&&sample.total==0);
 }
 {RegistryBackend disk;using Bank=SettingsBank<flow_meter::SETTINGS_BYTES>;Bank active;
  auto validator=[](const uint8_t *bytes,size_t size){flow_meter::Settings decoded;return flow_meter::decodeSettings(bytes,size,decoded);};
  flow_meter::Settings source;assert(active.load(disk,"a","b",validator)&&!active.present&&source.source==flow_meter::POWER);
  source.source=flow_meter::FLOW;source.gaugeMax=100;uint8_t bytes[flow_meter::SETTINGS_BYTES];flow_meter::encode(source,bytes);
  assert(active.save(disk,"a","b",bytes));assert(active.load(disk,"a","b",validator)&&active.present);
  flow_meter::Settings decoded;assert(flow_meter::decodeSettings(active.payload(),sizeof(bytes),decoded)&&decoded.source==flow_meter::FLOW&&decoded.gaugeMax==100);
  source.source=flow_meter::POWER;flow_meter::encode(source,bytes);disk.failWrite=true;assert(!active.save(disk,"a","b",bytes));disk.failWrite=false;
  Bank reboot;assert(reboot.load(disk,"a","b",validator)&&flow_meter::decodeSettings(reboot.payload(),sizeof(bytes),decoded)&&decoded.source==flow_meter::FLOW);
  disk.values["a"][0]^=1;assert(!reboot.load(disk,"a","b",validator)&&reboot.present);
 }
 {using namespace flow_meter;
  RegistryBackend disk;SettingsBank<SETTINGS_V1_BYTES> legacy;
  const uint8_t old[]={1,FLOW,125,0,0,0};
  assert(legacy.save(disk,LEGACY_SETTINGS_A,LEGACY_SETTINGS_B,old));
  SettingsBank<SETTINGS_BYTES> bank;
  flow_meter::Settings value;
  bool degraded=false;
  assert(loadSettings(disk,bank,value,degraded)&&!bank.present&&!degraded);
  assert(value.source==FLOW&&value.gaugeMax==125&&value.slave==DEFAULT_SLAVE&&value.baud==DEFAULT_BAUD);
  assert(value.pollMs==DEFAULT_POLL_MS&&value.rollover==DEFAULT_ROLLOVER&&!value.alarms.enabled);
  assert(value.alarms.debounce==DEFAULT_DEBOUNCE&&value.alarms.linkLostMs==DEFAULT_LINK_LOST_MS);
  value.slave=247;value.baud=1200;value.pollMs=60000;value.alarms.enabled=1;
  value.alarms.thresholds[PRESSURE_LOW].value=75.5f;
  value.alarms.thresholds[PRESSURE_LOW].hysteresis=2.25f;
  uint8_t bytes[SETTINGS_BYTES];encode(value,bytes);
  assert(bytes[0]==2&&bank.save(disk,SETTINGS_A,SETTINGS_B,bytes));
  flow_meter::Settings reread;
  assert(loadSettings(disk,bank,reread,degraded)&&equal(value,reread));
  disk.values[SETTINGS_A][0]^=1;
  assert(!loadSettings(disk,bank,reread,degraded)); // A corrupt v2 bank cannot revive older settings.
  value.pollMs=999;assert(!valid(value));
 }
 std::cout<<"PASS: gas settings v1 migration to v2 defaults, verified v2 round trip and no corrupt-bank fallback\n";
 std::cout<<"PASS: all 14 captured gas turbine FC03 frames, CDAB flow and volume, length/CRC/value rejection, freshness/backoff and persisted mode recovery\n";
 // A complete length-delimited response must not wait for a t3.5 software gap.
 {HardwareSerial port(1);FortDiagnostics engine(port);engine.options.responseMs=50;
  port.onWrite=[&](){auto bytes=response({1,3,4,0,0,0xC3,0x17});for(size_t i=0;i<bytes.size();++i)port.scheduled.push_back({testMicros+200+uint64_t(i)*1100,{bytes[i]}});};
  assert(engine.readRegisters(engine.current,0x58,2,out));assert(engine.evidence.data==1);}
 for(unsigned kind=0;kind<7;++kind){HardwareSerial port(1);FortDiagnostics engine(port);engine.options.responseMs=50;auto bytes=response({1,3,4,0,0,0xC3,0x17});
  if(kind==0)bytes[4]^=1;
  if(kind==1)bytes=response({2,3,4,0,0,0xC3,0x17});
  if(kind==2)bytes=response({1,4,4,0,0,0xC3,0x17});
  if(kind==3)bytes=response({1,3,2,0,1});
  if(kind==4)bytes={1,3};
  if(kind==5)bytes=response({1,3,0,0x58,0,2});
  if(kind==6){bytes=response({1,3,255,0,0});bytes.resize(100,0x55);}
  port.replies.push_back(bytes);assert(!engine.readRegisters(engine.current,0x58,2,out));assert(engine.evidence.data==0&&engine.lastReply==FortDiagnostics::REPLY_NONE);
 }
 {HardwareSerial port(1);FortDiagnostics engine(port);port.replies.push_back(response({1,0x83,2}));assert(!engine.readRegisters(engine.current,0x58,2,out));assert(engine.lastReply==FortDiagnostics::REPLY_EXCEPTION&&engine.lastStatus==2);}
 {HardwareSerial port(1);FortDiagnostics engine(port);auto bad=response({1,0x83,2});bad[4]^=1;port.replies.push_back(bad);assert(!engine.readRegisters(engine.current,0x58,2,out));assert(engine.lastStatus==0xE3&&engine.evidence.exceptions==0);}
 {HardwareSerial port(1);FortDiagnostics engine(port);engine.options.responseMs=50;assert(!engine.readRegisters(engine.current,0x58,2,out));assert(engine.lastStatus==0xE2&&engine.evidence.timeouts==1);}
 {HardwareSerial port(1);FortDiagnostics engine(port);port.writeLimit=2;assert(!engine.readRegisters(engine.current,0x58,2,out));assert(engine.lastStatus==0xE5);}
 {HardwareSerial port(1);FortDiagnostics engine(port);port.ready=false;assert(!engine.readRegisters(engine.current,0x58,2,out));port.ready=true;port.replies.push_back(response({1,3,4,0,0,0,7}));assert(engine.readRegisters(engine.current,0x58,2,out));}
 {HardwareSerial port(1);char log[128];FortDiagnostics engine(port,log,sizeof(log));engine.command("timeout 50");engine.command("deeper");char copy[129];engine.copyLog(copy,sizeof(copy));assert(engine.logDiscarded&&strlen(copy)<=128);}
 {HardwareSerial port(1);FortDiagnostics engine(port);port.onWrite=[](){Serial.input={'x','\n'};};engine.serialInputEnabled=true;uint32_t start=millis();assert(!engine.readRegisters(engine.current,0x58,2,out));assert(engine.lastStatus==0xE4&&uint32_t(millis()-start)<10);}
 {HardwareSerial port(1);FortDiagnostics engine(port);engine.options.manualDirection=false;pinEvents.clear();port.replies.push_back(response({1,3,4,0,0,0,7}));assert(engine.readRegisters(engine.current,0x58,2,out));assert(pinEvents.empty());}
 {HardwareSerial port(1);char log[2048];FortDiagnostics engine(port,log,sizeof(log));
  port.replies.push_back(response({1,3,4,0,0,3,0xE8}));port.replies.push_back(response({1,3,6,0,1,0,1,0,80}));
  assert(engine.readEnergy(engine.current));char outLog[2049];engine.copyLog(outLog,sizeof(outLog));assert(std::string(outLog).find("80.000000 kWh")!=std::string::npos);}
 {HardwareSerial port(1);FortDiagnostics engine(port);engine.openLink(engine.current);port.incoming=std::deque<uint8_t>(20,0x55);
  stopTarget=&engine;cooperateCount=0;engine.service=[](){if(++cooperateCount==5)stopTarget->abortRequested=true;};
  assert(!engine.readRegisters(engine.current,0x58,2,out));assert(engine.lastStatus==0xE4&&port.transmitted.empty());}
 {HardwareSerial port(1);FortDiagnostics engine(port);engine.options.responseMs=50;lastObservedKind=0;
  engine.event=[](uint8_t kind,const FortDiagnostics::Link &,uint16_t,uint8_t,const uint8_t*,const uint8_t*,size_t,bool){lastObservedKind=kind;};
  port.onWrite=[&](){port.scheduled.push_back({testMicros+51100,response({1,3,4,0,0,0,7})});};
  assert(!engine.readRegisters(engine.current,0x58,2,out));assert(engine.evidence.data==0&&engine.lastStatus==0xE2);assert(lastObservedKind==5);}
 {HardwareSerial port(1);FortDiagnostics engine(port);engine.serialInputEnabled=true;resumed=false;engine.onResume=[](){resumed=true;};
  port.onWrite=[](){for(char byte:std::string("resume\n"))Serial.input.push_back(byte);};
  assert(!engine.readRegisters(engine.current,0x58,2,out));assert(engine.lastStatus==0xE4&&!resumed&&engine.resumePending);
  engine.tick();assert(resumed&&!engine.resumePending);}
 {HardwareSerial port(1);FortDiagnostics engine(port);engine.serialInputEnabled=true;engine.options.responseMs=50;
  port.onWrite=[](){for(char byte:std::string("status\nreport\n"))Serial.input.push_back(byte);};
  port.replies.push_back(response({1,3,4,0,0,0,7}));assert(engine.readRegisters(engine.current,0x58,2,out));assert(engine.consoleCount==2);
  engine.tick();engine.tick();assert(!engine.consoleCount);}
 // Acrel profile must use its own query width, ratio layout and kWh resolution.
 {HardwareSerial port(1);char log[4096];FortDiagnostics engine(port,log,sizeof(log));
  engine.command("profile acrel-adl400");assert(engine.options.profile==profiles::ACREL_ADL400_VERIFIED);
  assert(engine.options.probeAddress==0&&engine.options.probeWords==2&&engine.baudCount==5);engine.command("ratios FFFE");assert(engine.options.ratioAddress==0xFFFE);engine.command("ratios 008D");
  assert(engine.auditPlan[2].address==0x5300&&engine.auditPlan[3].address==0x006A&&engine.auditPlan[5].address==0x5332);
  assert(engine.auditCount==8&&engine.auditPlan[6].address==0x008D&&engine.auditPlan[6].words==1
         &&engine.auditPlan[7].address==0x008E&&engine.auditPlan[7].words==1);
  port.replies.push_back(response({1,3,4,0,0,0,123}));assert(engine.probeLink(engine.current));
  assert(port.transmitted.back()[3]==0x00&&port.transmitted.back()[5]==2);
  port.replies.push_back(response({1,3,4,0,1,0xE2,0x40})); // 123456 -> 1234.56 secondary kWh
  port.replies.push_back(response({1,3,2,0,2})); // independent PT=2
  port.replies.push_back(response({1,3,2,0,40})); // independent CT=40
  assert(engine.readEnergy(engine.current));char copy[4097];engine.copyLog(copy,sizeof(copy));
  assert(std::string(copy).find("98764.800000 kWh")!=std::string::npos);
  assert(port.transmitted.back()[3]==0x8E&&port.transmitted.back()[5]==1);
  const size_t before=port.transmitted.size();engine.command("primary");assert(port.transmitted.size()==before);
  engine.command("profile fort");assert(engine.options.probeAddress==0x58&&engine.options.probeWords==2&&engine.baudCount==6);
  engine.command("profile unknown");assert(engine.options.profile==profiles::FORT);
 }
 const uint8_t signedPower[]={0xFF,0xFF,0xD8,0xF0},voltage[]={0x08,0xFC};
 assert(fabs(profiles::decode(profiles::get(1).power,signedPower)+1.0)<1e-10);
 assert(fabs(profiles::decode(profiles::get(1).voltage,voltage)-230.0)<1e-10);
 // Raw ADL400 FC03 compatibility: accept a CRC-valid response preceded by noise,
 // but never accept wrong CRC, a loopback echo, or the wrong slave ID.
 {HardwareSerial port(1);FortDiagnostics engine(port);engine.command("profile acrel-adl400");engine.command("id 220");engine.options.responseMs=100;
  uint8_t values[4]={};
  port.onWrite=[&](){port.incoming.push_back(0x55);port.incoming.push_back(0xAA);
    for(auto b:response({220,3,4,0,0,0x26,0x46}))port.incoming.push_back(b);};
  assert(engine.readRegisters(engine.current,0,2,values));
  assert(profiles::raw32(values)==9798);
  assert(engine.transport.last.frameOffset==2&&engine.transport.last.frameSize==9);
  assert(engine.transport.last.status==0);
  // Real transceivers can return local TX echo followed by the valid meter
  // response. Echo alone must still fail, but the later reply must be read.
  port.onWrite=[&](){
    for(auto b:port.transmitted.back())port.incoming.push_back(b);
    for(auto b:response({220,3,4,0,0,0x26,0x46}))port.incoming.push_back(b);
  };
  assert(engine.readRegisters(engine.current,0,2,values));
  assert(profiles::raw32(values)==9798&&engine.transport.last.echo
         &&engine.transport.last.frameOffset==8&&engine.transport.last.frameSize==9);
  // A malformed exception frame must not suppress a later valid FC03 frame.
  port.onWrite=[&](){
    for(auto b:response({220,0x83,0}))port.incoming.push_back(b);
    for(auto b:response({220,3,4,0,0,0x26,0x46}))port.incoming.push_back(b);
  };
  assert(engine.readRegisters(engine.current,0,2,values));
  assert(profiles::raw32(values)==9798&&engine.transport.last.frameOffset==5);
  // A corrupt candidate must not mask a later valid response.
  port.onWrite=[&](){
    auto corrupt=response({220,3,4,0,0,0x26,0x46});corrupt.back()^=0x01;
    for(auto b:corrupt)port.incoming.push_back(b);
    for(auto b:response({220,3,4,0,0,0x26,0x46}))port.incoming.push_back(b);
  };
  assert(engine.readRegisters(engine.current,0,2,values));
  assert(profiles::raw32(values)==9798&&engine.transport.last.frameOffset==9);
  port.onWrite=[&](){auto reply=response({220,3,4,0,0,0x26,0x46});reply.back()^=0x01;
    for(auto b:reply)port.incoming.push_back(b);};
  assert(!engine.readRegisters(engine.current,0,2,values));
  assert(engine.lastStatus==0xE3);
  port.onWrite=[&](){for(auto b:port.transmitted.back())port.incoming.push_back(b);};
  assert(!engine.readRegisters(engine.current,0,2,values));
  assert(engine.lastStatus==0xE6&&engine.transport.last.echo);
  port.onWrite=[&](){for(auto b:response({219,3,4,0,0,0x26,0x46}))port.incoming.push_back(b);};
  assert(!engine.readRegisters(engine.current,0,2,values));
  assert(engine.lastStatus==0xE6);
 }
 // Reproduce the user's ADL400 scan through the actual shared ModbusMaster transport.
 {HardwareSerial port(1);char log[8192];FortDiagnostics engine(port,log,sizeof(log));engine.command("profile acrel-adl400");engine.command("id 220");
  const auto &p=profiles::get(engine.options.profile);assert(p.energy.address==0&&p.energy.words==2&&p.energy.encoding==profiles::U32);
  bool reverse=false,changeRatio=false,failEnergy=false;unsigned ratios=0;
  port.onWrite=[&](){const auto &tx=port.transmitted.back();assert(tx[0]==220&&tx[1]==3);uint16_t a=uint16_t(tx[2])<<8|tx[3];
   if(failEnergy&&a==0){for(auto b:response({220,0x83,2}))port.incoming.push_back(b);return;}
   uint32_t raw=a==0x64?10000:a==0?9798:a==0xA?9790:a==0x14?(reverse?1:0):a==0x1E?100:a==0x8D?1:a==0x8E?(changeRatio&&++ratios>1?81:80):a==0x5300?0x436B8CB0UL:a==0x5332?0x4247D70AUL:a==0x5330?0x3F733333UL:0x42C80000UL;
   if(tx[5]==1){for(auto b:response({220,3,2,uint8_t(raw>>8),uint8_t(raw)}))port.incoming.push_back(b);}
   else for(auto b:response({220,3,4,uint8_t(raw>>24),uint8_t(raw>>16),uint8_t(raw>>8),uint8_t(raw)}))port.incoming.push_back(b);
  };
  assert(engine.readEnergy(engine.current));assert(port.transmitted.size()==3&&port.transmitted[0][2]==0&&port.transmitted[0][3]==0&&port.transmitted[0][5]==2&&port.transmitted[1][3]==0x8D);
  char copy[8193];engine.copyLog(copy,sizeof(copy));assert(std::string(copy).find("7838.400000 kWh")!=std::string::npos);
  uint8_t voltage[]={0x43,0x6B,0x8C,0xB0},hz[]={0x42,0x47,0xD7,0x0A};assert(fabs(profiles::decode(p.voltage,voltage)-235.54956)<.0001&&fabs(profiles::decode(p.frequency,hz)-49.96)<.0001);
  assert(fabs(profiles::primaryEnergy(p.id,9798,1,1,80)-7838.4)<1e-8);assert(fabs(7838.9-7838.4)<.01*80);
  engine.clearLog();engine.command("adl400");engine.copyLog(copy,sizeof(copy));assert(engine.evidence.requests==15);
  std::string report(copy);assert(report.find("[ADL400_BEGIN] ID=220")!=std::string::npos&&report.find("address=0x0000 energy=7838.400000")!=std::string::npos&&report.find("[ADL400_REVERSE] zero")!=std::string::npos&&report.find("complete=1")!=std::string::npos);
  engine.clearLog();reverse=true;engine.command("adl400");engine.copyLog(copy,sizeof(copy));assert(std::string(copy).find("[ADL400_REVERSE] nonzero")!=std::string::npos);
  engine.clearLog();changeRatio=true;ratios=0;engine.command("adl400");engine.copyLog(copy,sizeof(copy));assert(std::string(copy).find("valid_stable=0")!=std::string::npos&&std::string(copy).find("[ADL400_SCALED]")==std::string::npos);
  changeRatio=false;assert(engine.discoveryOptions.count==3);auto cfg=engine.discoveryOptions;cfg.preferred.slave=220;cfg.first=cfg.last=220;cfg.responseMs=150;
  assert(engine.discovery.begin(cfg,333,millis(),1));while(engine.discovery.running())engine.discovery.step(engine,millis(),1793185200);
  assert(engine.discovery.found[0].mapEvidence()&(1<<profiles::ACREL_ADL400_VERIFIED));SavedMeter savedMeter;savedMeter.id=8;savedMeter.profile=profiles::ACREL_ADL400_VERIFIED;savedMeter.verified=true;savedMeter.evidence=engine.discovery.found[0];strcpy(savedMeter.name,"ADL panel");strcpy(savedMeter.model,"ADL400");Settings bound;assert(canActivateSaved(savedMeter,bound)&&bound.slave==220);
  failEnergy=true;const size_t before=port.transmitted.size();assert(!engine.readEnergy(engine.current));assert(port.transmitted.size()==before+1); // Never fall back to forward energy.
  // Reproduce the normal acquisition path without invoking the console's
  // readEnergy command: the same shared transport, snapshot and ratio helpers
  // used by firmware/src/main.cpp must emit the field-verified request order.
  failEnergy=false;
  MeterReadings productionReading;ReadingQuality productionQuality;
  const size_t productionBefore=port.transmitted.size();
  assert(readMeterReadings(p,[&](const profiles::Register &reg,uint8_t *bytes) {
    return engine.readRegisters(engine.current,reg.address,reg.words,bytes);
  },productionReading,&productionQuality));
  assert(productionQuality.complete&&productionReading.rawEnergy==9798);
  uint8_t productionRatios[6]={};uint16_t productionPT=0,productionDen=0,productionCT=0;
  assert(profiles::readRatioData(p,p.ratios,[&](uint16_t address,uint8_t count,uint8_t *bytes) {
    return engine.readRegisters(engine.current,address,count,bytes);
  },productionRatios));
  assert(profiles::ratios(p,productionRatios,productionPT,productionDen,productionCT));
  assert(productionPT==1&&productionDen==1&&productionCT==80);
  assert(fabs(profiles::primaryEnergy(p.id,productionReading.rawEnergy,productionPT,productionDen,productionCT)-7838.4)<1e-8);
  assert(port.transmitted.size()==productionBefore+3);
  assert(port.transmitted[productionBefore][3]==0x00&&port.transmitted[productionBefore][5]==2);
  assert(port.transmitted[productionBefore+1][3]==0x8D&&port.transmitted[productionBefore+1][5]==1);
  assert(port.transmitted[productionBefore+2][3]==0x8E&&port.transmitted[productionBefore+2][5]==1);
  uint8_t oldBytes[METER_CONFIG_BYTES];Settings old;old.profile=profiles::ACREL_ADL400;old.slave=220;encodeMeterConfig(old,37,oldBytes);Settings upgraded;uint16_t saved=37;
  assert(decodeMeterConfig(oldBytes,sizeof(oldBytes),upgraded,saved)&&upgraded.profile==profiles::ACREL_ADL400_VERIFIED&&upgraded.slave==220&&saved==0);
  assert(!profiles::selectable(profiles::ACREL_ADL400));uint8_t id=0;assert(!profiles::parse("adl400-legacy",id)&&profiles::parse("acrel-adl400",id)&&id==profiles::ACREL_ADL400_VERIFIED);
  // Discovery must persist only CRC-valid response spans when each reply
  // follows a local TX echo; captured raw UART bytes remain in diagnostics.
  port.onWrite=[&](){
    const auto &tx=port.transmitted.back();uint16_t address=uint16_t(tx[2])<<8|tx[3];
    for(auto byte:tx)port.incoming.push_back(byte);
    uint32_t raw=address==0?9798:address==0x008D?1:80;
    if(tx[5]==1){for(auto byte:response({220,3,2,uint8_t(raw>>8),uint8_t(raw)}))port.incoming.push_back(byte);}
    else{for(auto byte:response({220,3,4,uint8_t(raw>>24),uint8_t(raw>>16),uint8_t(raw>>8),uint8_t(raw)}))port.incoming.push_back(byte);}
  };
  assert(engine.discovery.begin(cfg,334,millis(),2));
  while(engine.discovery.running())engine.discovery.step(engine,millis(),1793185201);
  assert(engine.discovery.count==1&&engine.discovery.found[0].mapEvidence()&(1<<profiles::ACREL_ADL400_VERIFIED));
  SavedMeter fromEcho;strcpy(fromEcho.name,"ADL echo");strcpy(fromEcho.model,"ADL400");fromEcho.id=10;
  fromEcho.profile=profiles::ACREL_ADL400_VERIFIED;fromEcho.verified=true;fromEcho.evidence=engine.discovery.found[0];
  assert(validSavedMeter(fromEcho)&&canActivateSaved(fromEcho,bound));
  for(unsigned i=0;i<fromEcho.evidence.count;++i){
    const auto &probe=fromEcho.evidence.probes[i];
    assert(probe.rxSize[0]<=9&&probe.rxSize[1]<=9&&probe.flags==0);
  }
 }
 // The universal survey continues after a silent first probe and records exceptions separately.
 {HardwareSerial port(1);FortDiagnostics engine(port);DiscoveryConfig config;config.first=1;config.last=1;config.responseMs=150;
  assert(engine.discovery.begin(config,17,millis(),99));
  port.onWrite=[&](){const auto &tx=port.transmitted.back();if(tx[3]==0x64)for(auto byte:response({1,0x83,2}))port.incoming.push_back(byte);};
  while(engine.discovery.running())engine.discovery.step(engine,millis(),1793185200);
  assert(engine.discovery.phase==DISCOVERY_COMPLETE&&engine.discovery.count==1&&engine.discovery.tested==config.count);
  const auto &device=engine.discovery.found[0];assert(device.confirmed()&&device.mapEvidence()==0&&device.dataAt(0x64,1)==false&&device.probes[3].confirmed());assert(device.probes[0].status[0]==0xE2);
  RegistryBackend backend;MeterRegistryStore storage;assert(storage.load(backend,true));MeterRegistry next=storage.registry;
  next.count=1;next.nextId=2;next.entries[0].id=1;strcpy(next.entries[0].name,"Panel 4");strcpy(next.entries[0].model,"Unknown meter");next.entries[0].evidence=device;
  assert(storage.commit(backend,next));MeterRegistryStore reboot;assert(reboot.load(backend,true)&&reboot.registry.entries[0].id==1);
  Settings chosen;assert(!canActivateSaved(reboot.registry.entries[0],chosen));
  auto saved=storage.registry;backend.failWrite=true;strcpy(next.entries[0].name,"Changed");assert(!storage.commit(backend,next));assert(!strcmp(storage.registry.entries[0].name,"Panel 4"));
  backend.failWrite=false;assert(storage.commit(backend,next));assert(backend.values.size()==3);
  backend.values["meters_b"][30]^=1;MeterRegistryStore recover;assert(recover.load(backend,true));assert(!strcmp(recover.registry.entries[0].name,"Panel 4"));
  // A newer bank may be lost after its ID was reserved. Recovery must skip that ID.
  auto third=recover.registry;third.entries[1]=third.entries[0];third.entries[1].id=third.nextId++;strcpy(third.entries[1].name,"Second");third.count=2;assert(recover.commit(backend,third));
  backend.values["meters_b"][30]^=1;MeterRegistryStore older;assert(older.load(backend,true));assert(older.registry.nextId==3&&older.registry.count==1);
  uint8_t bytes[METER_REGISTRY_BYTES];encodeMeterRegistry(saved,bytes);MeterRegistry decoded;assert(decodeMeterRegistry(bytes,sizeof(bytes),decoded));bytes[40]^=1;assert(!decodeMeterRegistry(bytes,sizeof(bytes),decoded));
  Settings old;old.magic=0x46525433;old.profile=profiles::ACREL_ADL400;uint8_t legacy[16]={};memcpy(legacy,&old,12);meterPut16(legacy+12,crc16(legacy,12));uint16_t id=99;assert(decodeMeterConfig(legacy,16,chosen,id)&&chosen.profile==profiles::ACREL_ADL400_VERIFIED&&id==0);
  encodeMeterConfig(chosen,123,legacy);assert(decodeMeterConfig(legacy,16,chosen,id)&&id==123);legacy[12]^=1;assert(!decodeMeterConfig(legacy,16,chosen,id));
 }
 {HardwareSerial port(1);FortDiagnostics engine(port);engine.command("timeout 150");engine.command("range 1 1");engine.command("scanmode current");engine.command("discover");assert(engine.discovery.running());engine.command("stop");assert(!engine.discovery.running()&&engine.discovery.phase==DISCOVERY_CANCELLED);}
 {HardwareSerial port(1);FortDiagnostics engine(port);auto link=engine.current;link.stops=2;engine.openLink(link);unsigned before=port.beginCalls;engine.openLink(link);assert(port.beginCalls==before);link.stops=1;engine.openLink(link);assert(port.beginCalls==before+1);}
 {HardwareSerial port(1);FortDiagnostics engine(port);DiscoveryConfig config;config.first=1;config.last=5;config.responseMs=150;
  port.onWrite=[&](){const auto &tx=port.transmitted.back();std::vector<uint8_t> bytes={tx[0],3,uint8_t(tx[5]*2)};bytes.resize(3+tx[5]*2,0);uint16_t crc=meterCRC(bytes.data(),bytes.size());bytes.push_back(uint8_t(crc));bytes.push_back(uint8_t(crc>>8));for(auto byte:bytes)port.incoming.push_back(byte);};
  assert(engine.discovery.begin(config,2,millis(),50));while(engine.discovery.running())engine.discovery.step(engine,millis(),0);
  assert(engine.discovery.phase==DISCOVERY_CAPACITY&&engine.discovery.count==4&&engine.discovery.tested==4*config.count);
  auto &found=engine.discovery.found[0];assert(found.mapEvidence()==uint8_t(7));SavedMeter saved;saved.id=9;saved.profile=profiles::ACREL_ADL400;saved.verified=true;strcpy(saved.name,"Panel");strcpy(saved.model,"ADL400");saved.evidence=found;Settings settings;assert(validSavedMeter(saved)&&!canActivateSaved(saved,settings));
  saved.profile=profiles::HABUER;strcpy(saved.model,"Habuer reference");assert(canActivateSaved(saved,settings)&&settings.profile==profiles::HABUER);
  MeterRegistry registry;registry.generation=1;registry.nextId=10;registry.count=1;registry.entries[0]=saved;uint8_t encodedRegistry[METER_REGISTRY_BYTES];encodeMeterRegistry(registry,encodedRegistry);MeterRegistry restoredRegistry;assert(decodeMeterRegistry(encodedRegistry,sizeof(encodedRegistry),restoredRegistry)&&restoredRegistry.entries[0].profile==profiles::HABUER);
  saved.evidence.link.stops=2;assert(!canActivateSaved(saved,settings));
  DiscoveryConfig plan;assert(parseDiscoveryPlan("FFFE:2,0000:1",plan)&&plan.count==2);auto previous=plan;assert(!parseDiscoveryPlan("FFFF:2",plan)&&plan.count==previous.count);assert(!parseDiscoveryPlan("0000:1,0000:1",plan));assert(!parseDiscoveryPlan("0000:1,",plan));
 }

 // The user's Habuer map is parameter-addressed. Every request stays independent.
 {HardwareSerial port(1);char storage[8192];FortDiagnostics engine(port,storage,sizeof(storage));engine.command("profile habuer");
  assert(engine.options.profile==profiles::HABUER&&engine.options.probeAddress==0x30&&engine.options.probeWords==2&&engine.auditCount==4);
  int failure=0;bool invalidPF=false,invalidHz=false;
  port.onWrite=[&](){const auto &tx=port.transmitted.back();uint16_t address=uint16_t(tx[2])<<8|tx[3];
   if(failure==address)return;
   uint32_t raw=address==0x30?(invalidPF?0x3FC00000UL:0x3F600000UL):address==0x32?(invalidHz?0x7FC00000UL:0x42480000UL):address==0x34?123456UL:654321UL;
   assert(address==0x30||address==0x32||address==0x34||address==0x35);assert(tx[5]==2);
   for(auto byte:response({tx[0],3,4,uint8_t(raw>>24),uint8_t(raw>>16),uint8_t(raw>>8),uint8_t(raw)}))port.incoming.push_back(byte);
  };
  size_t before=port.transmitted.size();assert(engine.readEnergy(engine.current));
  const uint16_t addresses[]={0x30,0x32,0x34,0x35};for(unsigned i=0;i<4;++i)assert(port.transmitted[before+i][3]==addresses[i]);
  char text[4097];engine.copyLog(text,sizeof(text));assert(std::string(text).find("12345.600000 kWh")!=std::string::npos);assert(std::string(text).find("[COHERENT_SNAPSHOT]")!=std::string::npos);
  const auto &profile=profiles::get(profiles::HABUER);assert(fabs(profiles::primaryEnergy(profile.id,123456,20,2,400)-12345.6)<1e-8);
  MeterReadings last;last.meterEnergy=42;ReadingQuality quality;
  auto read=[&](const profiles::Register &reg,uint8_t *bytes){return engine.readRegisters(engine.current,reg.address,reg.words,bytes);};
  invalidPF=true;before=port.transmitted.size();assert(!readMeterReadings(profile,read,last,&quality)&&last.meterEnergy==42&&quality.invalid==FIELD_PF&&port.transmitted.size()==before+4);
  invalidPF=false;invalidHz=true;assert(!readMeterReadings(profile,read,last,&quality)&&quality.invalid==FIELD_FREQUENCY&&last.meterEnergy==42);
  invalidHz=false;failure=0x30;engine.options.responseMs=150;assert(!readMeterReadings(profile,read,last,&quality)&&quality.transportFailed==FIELD_PF&&last.meterEnergy==42);
  failure=0;assert(readMeterReadings(profile,read,last,&quality)&&quality.complete);assert(fabs(last.powerFactor-.875)<1e-8&&last.frequency==50&&fabs(last.reactiveEnergy-65432.1)<1e-8);
  assert(!profiles::available(profile.current)&&!profiles::available(profile.voltage)&&!profiles::available(profile.power)&&profile.ratioWords==0);
  assert(!profiles::valid(255)&&!profiles::available(profiles::get(255).probe)&&std::isnan(profiles::primaryEnergy(255,123,1,1,1)));
  DiscoveryConfig defaults;assert(defaults.count==8&&validDiscoveryConfig(defaults));
  for(uint8_t id=0;id<3;++id){DiscoveryQuery probes[3];size_t count=profiles::discoveryQueries(profiles::get(id),probes,3);for(size_t i=0;i<count;++i){bool included=false;for(unsigned j=0;j<defaults.count;++j)included=included||(probes[i].address==defaults.plan[j].address&&probes[i].words==defaults.plan[j].words);assert(included);}}
 }
 // Real transport tests for additive ACR/APM profiles and persisted commissioning.
 for(uint8_t id: {uint8_t(profiles::ACREL_ACR),uint8_t(profiles::ACREL_APM)}){
  HardwareSerial port(1);FortDiagnostics engine(port);engine.selectProfile(id);const auto &p=profiles::get(id);
  bool invalid=false;auto bits=[](float f){uint32_t raw;memcpy(&raw,&f,4);return raw;};
  port.onWrite=[&](){const auto &tx=port.transmitted.back();uint16_t address=uint16_t(tx[2])<<8|tx[3];uint8_t n=tx[5];
   uint32_t raw=address==p.powerFactor.address?(id==profiles::ACREL_ACR?95:950):address==p.frequency.address?5000:address==p.energy.address?(invalid?0x7FC00000UL:bits(id==profiles::ACREL_ACR?1234.5f:589000.f)):address==p.reactiveEnergy.address?bits(id==profiles::ACREL_ACR?22.5f:22500.f):123;
   std::vector<uint8_t> reply={tx[0],3,uint8_t(n*2)};if(n==2){reply.push_back(raw>>24);reply.push_back(raw>>16);}reply.push_back(raw>>8);reply.push_back(raw);uint16_t checksum=crc16(reply.data(),reply.size());reply.push_back(checksum);reply.push_back(checksum>>8);for(auto b:reply)port.incoming.push_back(b);
  };
  assert(p.primaryFloat==p.energy.address);assert(engine.readEnergy(engine.current));assert(port.transmitted.size()==4);
  const uint16_t order[]={p.powerFactor.address,p.frequency.address,p.energy.address,p.reactiveEnergy.address};
  for(unsigned i=0;i<4;++i){const auto &tx=port.transmitted[i];assert(tx[1]==3&&(uint16_t(tx[2])<<8|tx[3])==order[i]);}
  MeterReadings accepted;ReadingQuality q;auto read=[&](const profiles::Register &r,uint8_t *out){return engine.readRegisters(engine.current,r.address,r.words,out);};
  assert(readMeterReadings(p,read,accepted,&q));assert(fabs(accepted.meterEnergy-(id==profiles::ACREL_ACR?1234.5:589))<1e-8);
  invalid=true;assert(!readMeterReadings(p,read,accepted,&q)&&q.invalid==FIELD_ENERGY);invalid=false;
  assert(engine.discoveryOptions.count==2);DiscoveryConfig cfg=engine.discoveryOptions;cfg.first=cfg.last=1;cfg.responseMs=150;
  assert(engine.discovery.begin(cfg,88,millis(),9));while(engine.discovery.running())engine.discovery.step(engine,millis(),1793185200);
  MeterRegistry registry;registry.count=1;registry.entries[0].id=1;registry.entries[0].profile=id;registry.entries[0].evidence=engine.discovery.found[0];strcpy(registry.entries[0].name,"Panel");strcpy(registry.entries[0].model,p.key);
  Settings settings;settings.profile=id;assert(!productionProfileReady(settings,1,registry));registry.entries[0].verified=true;
  assert(productionProfileReady(settings,1,registry));assert(!productionProfileReady(settings,0,registry));settings.slave=2;assert(!productionProfileReady(settings,1,registry));
  engine.selectProfile(profiles::FORT);assert(engine.discoveryOptions.count==8);
 }
 {uint8_t negative[]={0xFF,0x9C};assert(fabs(profiles::decode(profiles::get(profiles::ACREL_ACR).power,negative)+.1)<1e-12);
  assert(std::isnan(profiles::primaryEnergy(profiles::ACREL_APM,0x7F800000,1,1,1)));
  assert(profiles::get(profiles::ACREL_APM).energy.address==3000&&profiles::get(profiles::ACREL_APM).current.address==1100);
 }
 assert(meter::signed32(0xFFFFFF9CUL)==-100);assert(meter::float32(0x3F80,0)==1.0f);assert(meter::float32(0,0x3F80)!=1.0f);
 // Schneider PM5100: real FC03 transport, one-based conversion, PF quadrants and invalid counter isolation.
 {
  const auto &p=profiles::get(profiles::SCHNEIDER_PM5100);
  assert(p.id==6&&profiles::FORT==0&&profiles::ACREL_ADL400_VERIFIED==5);
  assert(p.energy.address==2699&&p.current.address==2999&&p.voltage.address==3027&&p.power.address==3059);
  assert(p.frequency.address==3109&&p.powerFactor.address==3083&&p.reactiveEnergy.address==2707);
  assert(profiles::directEnergy(p)&&p.ratioWords==0&&p.energy.encoding==profiles::F32);
  uint8_t id=255;assert(!profiles::selectable(profiles::SCHNEIDER_PM5100)&&!profiles::parse("schneider-pm5100",id));
  auto bits=[](float f){uint32_t raw;memcpy(&raw,&f,4);return raw;};
  auto decode=[&](const profiles::Register &r,float f){uint32_t v=bits(f);uint8_t b[]={uint8_t(v>>24),uint8_t(v>>16),uint8_t(v>>8),uint8_t(v)};return profiles::decode(r,b);};
  assert(fabs(decode(p.powerFactor,1.2f)-.8)<1e-6&&fabs(decode(p.powerFactor,-1.2f)+.8)<1e-6);
  assert(decode(p.powerFactor,1)==1&&decode(p.powerFactor,-1)==-1&&decode(p.powerFactor,2)==0&&decode(p.powerFactor,-2)==0);
  assert(std::isnan(decode(p.powerFactor,2.1f))&&std::isnan(decode(p.powerFactor,NAN)));
  assert(decode(p.current,12.5f)==12.5&&decode(p.voltage,230)==230&&decode(p.frequency,50)==50&&decode(p.power,-2.5f)==-2.5);
  assert(profiles::primaryEnergy(p.id,bits(7838.5f),20,2,80)==7838.5);
  HardwareSerial port(1);FortDiagnostics engine(port);engine.selectProfile(p.id);
  assert(engine.options.probeAddress==2699&&engine.discoveryOptions.count==1);
  bool bad=false;
  port.onWrite=[&](){const auto &tx=port.transmitted.back();assert(tx[1]==3&&tx[2]==0x0A&&tx[3]==0x8B&&tx[4]==0&&tx[5]==2);
   uint32_t v=bad?0xFFC00000UL:bits(7838.5f);
   for(auto b:response({tx[0],3,4,uint8_t(v>>24),uint8_t(v>>16),uint8_t(v>>8),uint8_t(v)}))port.incoming.push_back(b);
  };
  assert(engine.readEnergy(engine.current));MeterReadings reading;ReadingQuality quality;
  auto read=[&](const profiles::Register &r,uint8_t *out){return engine.readRegisters(engine.current,r.address,r.words,out);};
  assert(readMeterReadings(p,read,reading,&quality)&&reading.meterEnergy==7838.5&&quality.complete);
  bad=true;assert(!readMeterReadings(p,read,reading,&quality)&&reading.meterEnergy==7838.5&&quality.invalid==FIELD_ENERGY);
  assert(std::isnan(profiles::primaryEnergy(p.id,0xFFC00000UL,1,1,1)));
 }
 // PM5110 field evidence, 2026-11-06: D (0x0A8B) = 411196.75 kWh;
 // D+R (0x0A8F) = 412691.00 kWh from CRC-valid FC03 at ID 1, 19200 8E1.
 // These are DIFFERENT accounting bases. Old profile 6 must keep D semantics.
 {
   const auto &legacy=profiles::get(profiles::SCHNEIDER_PM5100);
   const auto &p=profiles::get(profiles::SCHNEIDER_PM5100_DR);
   assert(legacy.id==6&&legacy.energy.address==2699&&p.id==7&&p.energy.address==2703);
   assert(p.probe.address==2703&&p.probe.words==2&&p.energy.words==2);
   // Old validated settings auto-migrate, but historical 6 snapshots do not.
   Settings original;original.profile=profiles::SCHNEIDER_PM5100;
   original.slave=1;original.baud=19200;original.parity='E';
   uint8_t savedBytes[METER_CONFIG_BYTES];encodeMeterConfig(original,17,savedBytes);
   Settings upgraded;uint16_t savedId=999;
   assert(decodeMeterConfig(savedBytes,sizeof(savedBytes),upgraded,savedId));
   assert(upgraded.profile==profiles::SCHNEIDER_PM5100_DR&&upgraded.slave==1&&upgraded.baud==19200&&upgraded.parity=='E'&&savedId==0);
   assert(productionProfileReady(upgraded,0,MeterRegistry{}));
   assert(!productionProfileReady(original,0,MeterRegistry{}));

   assert(p.powerFactor.address==3083&&p.reactiveEnergy.address==2707);
   assert(profiles::directEnergy(p)&&profiles::isSchneider(p.id)&&p.requiredReadings==FIELD_ENERGY);
   uint8_t id=255;assert(profiles::parse("schneider-pm5100-dr",id)&&id==7);
   uint8_t bytes[]={0x48,0xC9,0x82,0x60};
   assert(profiles::raw32(bytes)==0x48C98260UL);
   assert(profiles::decode(p.energy,bytes)==412691.0);
   assert(profiles::primaryEnergy(p.id,0x48C98260UL,1,1,1)==412691.0);
   assert(profiles::primaryEnergy(legacy.id,0x48C8C798UL,1,1,1)==411196.75);
   HardwareSerial port(1);FortDiagnostics engine(port);engine.selectProfile(p.id);
   assert(engine.options.energyAddress==2703&&engine.options.probeAddress==2703);
   bool invalid=false;
   port.onWrite=[&](){
     const auto &tx=port.transmitted.back();
     assert(tx.size()==8&&tx[0]==1&&tx[1]==3&&tx[2]==0x0A&&tx[3]==0x8F&&tx[4]==0&&tx[5]==2);
     uint32_t raw=invalid?0x7FC00000UL:0x48C98260UL;
     for(auto b:response({1,3,4,uint8_t(raw>>24),uint8_t(raw>>16),uint8_t(raw>>8),uint8_t(raw)}))port.incoming.push_back(b);
   };
   assert(engine.readEnergy(engine.current));
   MeterReadings reading;ReadingQuality quality;
   auto read=[&](const profiles::Register &r,uint8_t *out){return engine.readRegisters(engine.current,r.address,r.words,out);};
   assert(readMeterReadings(p,read,reading,&quality)&&reading.rawEnergy==0x48C98260UL&&reading.meterEnergy==412691.0);
   invalid=true;assert(!readMeterReadings(p,read,reading,&quality)&&quality.invalid==FIELD_ENERGY&&reading.meterEnergy==412691.0);
   assert(std::isnan(profiles::primaryEnergy(p.id,0x7FC00000UL,1,1,1)));
 }
 // Operator's 2026-11-09 PM5110 capture through the actual production reader.
 // ID=1, 19200 8E1, FC03 0x0A8F x2, Float32 ABCD, D+R active kWh.
 {
   HardwareSerial port(1);
   char log[4096];
   FortDiagnostics engine(port,log,sizeof(log));
   engine.selectProfile(profiles::SCHNEIDER_PM5100_DR);
   engine.current.id=1;engine.current.baud=19200;engine.current.parity='E';
   engine.options.responseMs=50;
   const auto &p=profiles::get(profiles::SCHNEIDER_PM5100_DR);
   const std::vector<uint8_t> request={0x01,0x03,0x0A,0x8F,0x00,0x02,0xF6,0x38};
   auto reply=response({1,3,4,0x48,0xC9,0xEE,0x18}); // 413552.75000 kWh
   assert(reply.size()==9&&reply[7]==0x70&&reply[8]==0x07);
   port.onWrite=[&](){for(auto byte:reply)port.incoming.push_back(byte);};
   assert(engine.readEnergy(engine.current));
   assert(engine.transport.options.rawFC03&&port.transmitted.back()==request);
   assert(engine.transport.last.frameSize==9&&engine.transport.last.frameOffset==0);
   char output[4097];engine.copyLog(output,sizeof(output));
   assert(std::string(output).find("413552.750000 kWh")!=std::string::npos);
   MeterReadings accepted;ReadingQuality quality;
   assert(readMeterReadings(p,[&](const profiles::Register &reg,uint8_t *bytes){
     return engine.readRegisters(engine.current,reg.address,reg.words,bytes);
   },accepted,&quality));
   assert(quality.complete&&accepted.rawEnergy==0x48C9EE18UL&&accepted.meterEnergy==413552.75);
   assert(profiles::primaryEnergy(p.id,accepted.rawEnergy,1,1,1)==413552.75);
   // Reject corrupt CRC, wrong slave ID and echoed TX, retaining prior good data.
   port.onWrite=[&](){auto corrupt=reply;corrupt.back()^=1;
     for(auto byte:corrupt)port.incoming.push_back(byte);};
   uint8_t raw[4]={};
   assert(!engine.readRegisters(engine.current,p.energy.address,2,raw)&&engine.lastStatus==0xE3);
   port.onWrite=[&](){for(auto byte:response({2,3,4,0x48,0xC9,0xEE,0x18}))port.incoming.push_back(byte);};
   assert(!engine.readRegisters(engine.current,p.energy.address,2,raw)&&engine.lastStatus==0xE6);
   port.onWrite=[&](){for(auto byte:request)port.incoming.push_back(byte);};
   assert(!engine.readRegisters(engine.current,p.energy.address,2,raw)&&engine.lastStatus==0xE6);
   assert(accepted.meterEnergy==413552.75);
   engine.selectProfile(profiles::FORT);engine.openLink(engine.current);
   assert(!engine.transport.options.rawFC03); // No Fort/Habuer/ACR/APM regression.
 }
 {// An engine without storage stays usable, then logs after attachment.
   HardwareSerial port(1);FortDiagnostics engine(port);engine.logf("lost");char copy[33];engine.copyLog(copy,sizeof(copy));assert(!copy[0]&&!engine.logUsed);
   char log[32];engine.attachLog(log,sizeof(log));engine.logf("kept");engine.copyLog(copy,sizeof(copy));assert(!strcmp(copy,"kept"));
   engine.attachLog(nullptr,32);engine.logf("lost");engine.copyLog(copy,sizeof(copy));assert(!copy[0]&&!engine.logCapacity);
 }
 std::cout<<"PASS: real ModbusMaster FC03 reference bytes, manual callback order, immediate length completion, CRC/ID/function/count/echo/overflow/exception rejection, timeout/cancel, UART recovery and decoding\n";
}
