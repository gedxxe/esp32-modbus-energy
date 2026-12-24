// SPDX-License-Identifier: GPL-3.0-only
// Shared main-firmware and standalone diagnostics; transport lives in FortTransport.h.
#pragma once
#include <Arduino.h>
#include "FortTransport.h"
#include "HeltecBoardPins.h"
#include "MeterDiscovery.h"
#include "MeterReadings.h"
#include <atomic>
#include <math.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
namespace fort {
class FortDiagnostics {
 public:
  MeterDiscovery discovery;DiscoveryConfig discoveryOptions;
  static uint32_t clockMs(){return millis();}
// Defaults only: all diagnostic parameters below can be changed at runtime.
struct DebugOptions {
  int rx=heltec_board::PIN_RX,tx=heltec_board::PIN_TX,dir=heltec_board::PIN_RS485_DE;
  bool manualDirection=true;uint16_t settleUs=100,gapMs=200;
  uint32_t responseMs=2000,pollMs=2000;
  uint16_t probeAddress=profiles::get(profiles::FORT).probe.address,energyAddress=profiles::get(profiles::FORT).energy.address,ratioAddress=profiles::get(profiles::FORT).ratios;
  uint8_t probeWords=profiles::get(profiles::FORT).probe.words,profile=profiles::FORT;
  double energyScale=profiles::get(profiles::FORT).energy.scale;
  bool swappedWords=false,decodeEnergy=true,scanCurrent=false;
} options;
struct Query { uint16_t address; uint8_t words; };
Query auditPlan[8]={};
uint8_t auditCount=0;
void selectProfile(uint8_t id){
  if(!profiles::valid(id))return;
  const auto &p=profiles::get(id);options.profile=id;options.probeAddress=p.probe.address;options.probeWords=p.probe.words;
  options.energyAddress=p.energy.address;options.energyScale=p.energy.scale;options.ratioAddress=p.ratios;
  options.swappedWords=false;options.decodeEnergy=true;
  auditCount=uint8_t(profiles::auditQueries(p,auditPlan,8));
  discoveryOptions=DiscoveryConfig{};
  if(profiles::profileDiscovery(p)){discoveryOptions.count=uint8_t(profiles::discoveryQueries(p,discoveryOptions.plan,DISCOVERY_PROBES));}
  const uint32_t defaults[]={9600,19200,38400,4800,2400,1200};baudCount=0;
  for(auto b:defaults)if(b<=p.maxBaud)BAUDS[baudCount++]=b;
}

// Automatic transceivers do not use the direction pin.
HardwareSerial &meter;
FortTransport transport;
uint8_t lastStatus=0xE2;
using Link=MeterLink;
Link current;
uint32_t BAUDS[6] = {9600,19200,38400,4800,2400,1200};
char PARITIES[3] = {'N','E','O'};
uint8_t firstID = 1, lastID = 247, baudCount=6, parityCount=3;
uint16_t probe = 0;
bool scanning = false, polling = false, abortRequested = false,resumePending=false;
uint32_t lastPoll = 0, activeBaud = 0;
char activeParity = 0;
int activeRx=-1,activeTx=-1;
enum ReplyKind : uint8_t { REPLY_NONE, REPLY_DATA, REPLY_EXCEPTION };
ReplyKind lastReply=REPLY_NONE;
// Per-run evidence, not a cable-presence sensor. Snapshots are user-labeled.
struct Evidence {
  uint32_t requests=0,rxBytes=0,passiveBytes=0,staleBytes=0,data=0,exceptions=0,echoes=0;
  uint32_t echoPrefixes=0,crcBad=0,shortFrames=0,wrongFrames=0,overflows=0,timeouts=0,txErrors=0;
  uint32_t energyOK=0,energyBad=0,busBusy=0;
  bool aborted=false;
} evidence;
struct Capture {
  bool present=false;
  Link link;
  DebugOptions settings;
  Query plan[8];
  uint8_t count=0;
  Evidence result;
} connectedCapture,isolatedCapture;
std::atomic<uint32_t> parityErrors{0}, frameErrors{0}, fifoErrors{0}, bufferErrors{0}, breakErrors{0};
void uartError(hardwareSerial_error_t error) {
  // Driver task callback: counters only, never Serial output from this context.
  if(error==UART_PARITY_ERROR)parityErrors.fetch_add(1,std::memory_order_relaxed);
  if(error==UART_FRAME_ERROR)frameErrors.fetch_add(1,std::memory_order_relaxed);
  if(error==UART_FIFO_OVF_ERROR)fifoErrors.fetch_add(1,std::memory_order_relaxed);
  if(error==UART_BUFFER_FULL_ERROR)bufferErrors.fetch_add(1,std::memory_order_relaxed);
  if(error==UART_BREAK_ERROR)breakErrors.fetch_add(1,std::memory_order_relaxed);
}
#define LOG(...) logf(__VA_ARGS__)
void uartStatus() {
  LOG("[UART_EVENTS] parity=%lu framing=%lu fifo_overflow=%lu buffer_full=%lu break=%lu RX_GPIO=%d\n",(unsigned long)parityErrors.load(),(unsigned long)frameErrors.load(),(unsigned long)fifoErrors.load(),(unsigned long)bufferErrors.load(),(unsigned long)breakErrors.load(),digitalRead(options.rx));
}

uint16_t modbusCRC(const uint8_t *bytes, size_t size) {
  uint16_t crc = 0xFFFF;
  while (size--) { crc ^= *bytes++; for (uint8_t bit=0; bit<8; ++bit) crc = (crc>>1)^((crc&1)?0xA001:0); }
  return crc;
}
void hexLog(const char *label, const uint8_t *bytes, size_t size) {

  logf("%s [%u]:", label, unsigned(size));
  for (size_t i=0; i<size; ++i) logf(" %02X", bytes[i]);
  logf("\n");
}
bool supportedBaud(uint32_t baud) {
  return baud>=1200 && baud<=1000000;
}
void openLink(const Link &link) {
  transport.options.rx=options.rx;transport.options.tx=options.tx;transport.options.dir=options.dir;
  transport.options.manual=options.manualDirection;transport.options.settleUs=options.settleUs;
  transport.options.responseMs=uint16_t(options.responseMs);transport.options.gapMs=options.gapMs;
  // PM5110 D+R is field-verified with the bounded CRC-checked FC03 RTU path.
  // Reuse that existing parser (also used by ADL400); do not alter the generic
  // ModbusMaster path for Fort/Habuer/ACR/APM or any meter register/scale.
  transport.options.rawFC03=profiles::isAdl400(options.profile)||profiles::isSchneider(options.profile);
  if(!activeBaud)transport.invalidate();
  if(!transport.open(link)){activeBaud=0;return;}
  meter.onReceiveError([this](hardwareSerial_error_t error){uartError(error);});
  activeBaud=link.baud;activeParity=link.parity;activeRx=options.rx;activeTx=options.tx;
}
// Keep commands typed/pasted during UART waits; execute them only in loop().
static constexpr uint8_t CONSOLE_CAPACITY=16, CONSOLE_LINE=96;
char consoleQueue[CONSOLE_CAPACITY][CONSOLE_LINE]={},consoleLine[CONSOLE_LINE]={};
uint8_t consoleHead=0,consoleTail=0,consoleCount=0,consoleUsed=0;
bool consoleDiscard=false;
void emergencyStop() {
  discovery.cancel();
  if(scanning||polling)evidence.aborted=true;
  abortRequested=true;scanning=false;polling=false;resumePending=false;
  consoleHead=consoleTail=consoleCount=consoleUsed=0;consoleDiscard=false;consoleLine[0]=0;
  LOG("Stopped. Queued commands cancelled.\n");
}
void pumpConsole() {
  for(unsigned n=0;n<96&&Serial.available();++n){
    char ch=char(Serial.read());if(ch=='\r')continue;
    // x is an emergency command only at the start of a line, never inside 0xHEX.
    if(!consoleUsed&&!consoleDiscard&&(ch=='x'||ch=='X')){emergencyStop();continue;}
    if(ch=='\n'){
      if(!consoleDiscard&&consoleUsed){
        consoleLine[consoleUsed]=0;
        if(consoleLine[0]!='#'){
          if(!strcmp(consoleLine,"stop"))emergencyStop();
          else if(!strcmp(consoleLine,"resume")){emergencyStop();resumePending=true;}
          else if(consoleCount<CONSOLE_CAPACITY){strcpy(consoleQueue[consoleTail],consoleLine);consoleTail=(consoleTail+1)%CONSOLE_CAPACITY;++consoleCount;}
          else LOG("[CONSOLE_FULL] command discarded explicitly. At most 16 queued lines\n");
        }
      }
      consoleUsed=0;consoleDiscard=false;
    }else if(!consoleDiscard){
      if(consoleUsed<CONSOLE_LINE-1)consoleLine[consoleUsed++]=ch;
      else{consoleDiscard=true;LOG("[CONSOLE_LONG] line discarded. Maximum 95 characters\n");}
    }
  }
}
void checkAbort(){if(service)service();if(serialInputEnabled)pumpConsole();}

static const char *statusName(uint8_t result){
  switch(result){case 0:return "OK";case 1:return "ILLEGAL_FUNCTION";case 2:return "ILLEGAL_ADDRESS";case 3:return "ILLEGAL_VALUE";case 4:return "DEVICE_FAILURE";
    case 0xE0:return "WRONG_SLAVE_ID";case 0xE1:return "WRONG_FUNCTION";case 0xE2:return "RESPONSE_TIMEOUT";case 0xE3:return "CRC_ERROR";
    case 0xE4:return "ABORTED";case 0xE5:return "LOCAL_UART_ERROR";case 0xE6:return "INVALID_FRAME_LENGTH_OR_ECHO";case 0xE7:return "RX_OVERFLOW";default:return "SLAVE_EXCEPTION";}
}
bool readRegisters(const Link &link,uint16_t address,uint8_t words,uint8_t *out,size_t capacity=6){
  lastReply=REPLY_NONE;
  if(words<1||words>MAX_FC03_WORDS||size_t(words)*2>capacity||uint32_t(address)+words>65536UL||abortRequested)return false;
  openLink(link);
  transport.context=this;
  transport.service=[](void *context){auto self=static_cast<FortDiagnostics*>(context);self->checkAbort();return self->abortRequested;};
  transport.event=[](void *context,uint8_t kind,const MeterLink &request,uint16_t reg,uint8_t count,const uint8_t *tx,const uint8_t *rx,size_t size,bool overflow){
    auto self=static_cast<FortDiagnostics*>(context);if(self->event)self->event(kind,request,reg,count,tx,rx,size,overflow);
  };
  uint16_t values[MAX_FC03_WORDS]={};
  LOG("\n[t=%lu ms] MODBUSMASTER ID=%u %lu 8%c%u FC03 0x%04X words=%u direction=%s DIR%d settle=%uus gap=%ums timeout=%lums\n",(unsigned long)millis(),link.id,(unsigned long)link.baud,link.parity,link.stops,address,words,options.manualDirection?"manual":"auto",options.dir,options.settleUs,options.gapMs,(unsigned long)options.responseMs);
  lastStatus=transport.read(link,address,words,values);const Transaction &result=transport.last;
  if(result.txSize)++evidence.requests;
  evidence.staleBytes+=result.staleBytes;evidence.rxBytes+=result.rxSize;
  if(result.staleBytes){hexLog("PRE-TX RX discarded",result.stale,result.staleBytes<16?result.staleBytes:16);LOG("[PRE_TX_RX] count=%u. Not a response to this transaction\n",result.staleBytes);}
  if(result.txSize)hexLog("TX",result.tx,result.txSize);
  if(result.rxSize)hexLog("RX",result.rx,result.rxSize);
  LOG("[MODBUS_RESULT] 0x%02X %s. Library=0x%02X\n",lastStatus,statusName(lastStatus),result.libraryStatus);
  if(result.frameSize){LOG("[VALID_FRAME] offset=%u bytes=%u; ignored RX prefix=%u\n",result.frameOffset,result.frameSize,result.frameOffset);}
  if(result.rxSize>=5){const uint8_t *frame=result.frameSize?result.rx+result.frameOffset:result.rx;size_t length=result.frameSize?result.frameSize:result.rxSize;uint16_t calculated=modbusCRC(frame,length-2),received=uint16_t(frame[length-2])|(uint16_t(frame[length-1])<<8);LOG("CRC calculated=0x%04X received=0x%04X %s\n",calculated,received,calculated==received?"OK":"MISMATCH");}
  if(result.echo){++evidence.echoes;LOG("[EXACT_TX_ECHO] request echo ignored as data; any subsequent CRC-valid reply checked independently\n");}
  if(result.rxSize>8&&!memcmp(result.tx,result.rx,8)){++evidence.echoPrefixes;LOG("[TX_PREFIX_WITH_TRAILING_RX] echo ignored; subsequent CRC-valid response may be accepted\n");}
  if(lastStatus==0){
    ++evidence.data;lastReply=REPLY_DATA;
    for(uint8_t i=0;i<words;++i){out[i*2]=uint8_t(values[i]>>8);out[i*2+1]=uint8_t(values[i]);}
    LOG("[VALID_RESPONSE] FC03 ID/function/count/length/CRC all checked\n");return true;
  }
  if(result.exception){++evidence.exceptions;lastReply=REPLY_EXCEPTION;LOG("[COMM_VALID_EXCEPTION] code=0x%02X. CRC verified, queried register was not read\n",lastStatus);return false;}
  if(lastStatus==0xE2){++evidence.timeouts;LOG("[TIMEOUT] response absent or incomplete. External module state UNKNOWN\n");}
  else if(lastStatus==0xE3)++evidence.crcBad;
  else if(lastStatus==0xE4)evidence.aborted=true;
  else if(lastStatus==0xE5)++evidence.txErrors;
  else if(lastStatus==0xE7)++evidence.overflows;
  else if(!result.echo)++evidence.wrongFrames;
  if(result.rxSize&&result.rxSize<5)++evidence.shortFrames;
  LOG("[NO_VALID_RESPONSE] no accepted meter data. Status is evidence, not a component-health verdict\n");return false;
}
uint32_t bigEndian32(const uint8_t *p) {
  return (uint32_t(p[0])<<24)|(uint32_t(p[1])<<16)|(uint32_t(p[2])<<8)|p[3];
}
bool readEnergy(const Link &link) {
  if(!options.decodeEnergy){LOG("[DECODE_DISABLED] use reg/deeper for raw values. No kWh computed\n");return false;}
  auto profile=profiles::get(options.profile);profile.energy.address=options.energyAddress;profile.energy.scale=options.energyScale;
  if(profile.commissioningRequired)LOG("[TRIAL_PROFILE] Candidate only. Verify address, ABCD word order and kWh/kvarh units against LCD before binding a saved device. No production authorization from this command\n");
  MeterReadings reading;ReadingQuality quality;
  bool valid=readMeterReadings(profile,[&](const profiles::Register &reg,uint8_t *bytes){
    if(!readRegisters(link,reg.address,reg.words,bytes))return false;
    if(&reg==&profile.energy&&options.swappedWords){uint8_t original[4];memcpy(original,bytes,4);memcpy(bytes,original+2,2);memcpy(bytes+2,original,2);}
    return true;
  },reading,&quality);
  if(!valid){++evidence.energyBad;LOG("[SNAPSHOT_REJECTED] transport=0x%02X invalid=0x%02X (PF=1 Hz=2 kWh=4 kvarh=8). No new energy accepted\n",quality.transportFailed,quality.invalid);return false;}
  uint8_t ratioBytes[6]={};uint16_t ptNum=1,ptDen=1,ct=1;
  if(profile.ratioWords&&(!profiles::readRatioData(profile,options.ratioAddress,[&](uint16_t address,uint8_t count,uint8_t *out){return readRegisters(link,address,count,out);},ratioBytes)||!profiles::ratios(profile,ratioBytes,ptNum,ptDen,ct))){++evidence.energyBad;LOG("[RATIO_REJECTED] CT/PT response unavailable or invalid\n");return false;}
  double multiplier=profiles::directEnergy(profile)?1.0:double(ptNum)/ptDen*ct;
  LOG("[DECODE_SETTINGS] energy=0x%04X scale=%.12g order=%s basis=%s. Compare with meter display\n",options.energyAddress,options.energyScale,options.swappedWords?"swap":"normal",profiles::directEnergy(profile)?"meter-total":"secondary-with-ratios");
  LOG("[ENERGY] raw=%lu meter=%.3f kWh PT=%u/%u CT=%u multiplier=%.6f\n",(unsigned long)reading.rawEnergy,reading.meterEnergy,ptNum,ptDen,ct,multiplier);
  if(profiles::coherentSnapshot(profile))LOG("[COHERENT_SNAPSHOT] PF=%.4f frequency=%.3f Hz reactive=%.1f kvarh. Required independent FC03 responses accepted\n",reading.powerFactor,reading.frequency,reading.reactiveEnergy);
  ++evidence.energyOK;LOG("[%s] %.6f kWh\n",profile.commissioningRequired?"TRIAL_TOTAL":profiles::directEnergy(profile)?"METER_TOTAL":"PRIMARY_IMPORT",reading.meterEnergy*multiplier);
  return true;
}
// One operator-triggered comparison. Values are never copied into production state.
void compareAdl400(){
  if(!profiles::isAdl400(options.profile)){LOG("[ADL400_ONLY] Select profile acrel-adl400 first\n");return;}
  polling=false;abortRequested=false;evidence=Evidence{};const uint32_t started=millis();
  LOG("[ADL400_BEGIN] ID=%u baud=%lu parity=%c. Sequential reads, not simultaneous LCD sampling. Energy is UInt32 ABCD, never Float32\n",current.id,(unsigned long)current.baud,current.parity);
  uint8_t bytes[4];uint16_t pt=0,den=0,ct=0,ptAfter=0,denAfter=0,ctAfter=0;
  const auto &p=profiles::get(options.profile);
  bool ratioOK=profiles::readRatioData(p,0x008D,[&](uint16_t address,uint8_t count,uint8_t *out){return readRegisters(current,address,count,out);},bytes)&&profiles::ratios(p,bytes,pt,den,ct);
  const uint16_t addresses[]={0x0000,0x000A,0x0014,0x001E};uint32_t raw[4]={};bool valid[4]={};uint32_t sampled[4]={};
  for(unsigned i=0;i<4&&!abortRequested;++i){valid[i]=readRegisters(current,addresses[i],2,bytes);sampled[i]=millis();if(valid[i])raw[i]=profiles::raw32(bytes);}
  if(!abortRequested)ratioOK=profiles::readRatioData(p,0x008D,[&](uint16_t address,uint8_t count,uint8_t *out){return readRegisters(current,address,count,out);},bytes)&&profiles::ratios(p,bytes,ptAfter,denAfter,ctAfter)&&ratioOK&&pt==ptAfter&&ct==ctAfter;
  if(abortRequested){LOG("[ADL400_INCOMPLETE] Interrupted. Do not compare this run\n");return;}
  LOG("[ADL400_RATIO] valid_stable=%u PT=%u CT=%u. Applied once to energy only\n",ratioOK,pt,ct);
  for(unsigned i=0;i<4;++i){
    if(!valid[i]){LOG("[ADL400_COUNTER] address=0x%04X unavailable, not zero\n",addresses[i]);continue;}
    LOG("[ADL400_COUNTER] address=0x%04X at_ms=%lu raw=%lu base=%.2f %s\n",addresses[i],(unsigned long)sampled[i],(unsigned long)raw[i],double(raw[i])*.01,i==3?"kvarh":"kWh");
    if(ratioOK)LOG("[ADL400_SCALED] address=0x%04X energy=%.6f %s step=%.6f\n",addresses[i],double(raw[i])*.01*pt*ct,i==3?"kvarh":"kWh",.01*pt*ct);
  }
  if(valid[2])LOG("[ADL400_REVERSE] %s. Do not assume total equals forward\n",raw[2]?"nonzero":"zero");
  if(valid[0]&&valid[1]&&ratioOK)LOG("[ADL400_TOTAL_MINUS_FORWARD] %.6f kWh. Compare the matching LCD page and read timestamps\n",(double(raw[0])-double(raw[1]))*.01*pt*ct);
  const uint16_t floats[]={0x5300,0x530C,0x5318,0x5320,0x5328,0x5330,0x5332};
  for(auto address:floats){
    if(abortRequested)break;
    if(!readRegisters(current,address,2,bytes)){LOG("[ADL400_FLOAT] address=0x%04X unavailable\n",address);continue;}
    uint16_t high=profiles::word(bytes),low=profiles::word(bytes+2);
    LOG("[ADL400_FLOAT] address=0x%04X words=%04X/%04X ABCD=%.9g CDAB=%.9g. Power float units require LCD/manual comparison, no CT/PT applied\n",address,high,low,double(meter::float32(high,low)),double(meter::float32(low,high)));
  }
  LOG("[ADL400_END] complete=%u elapsed_ms=%lu. Production uses total 0x0000. Forward/reverse are diagnostic comparisons only. No correction offset\n",!abortRequested,(unsigned long)(millis()-started));
}
// Level 1: UART receive activity only. A slave may be completely silent without requests.
void listenOnly(uint32_t seconds) {
  polling=false; abortRequested=false; openLink(current);
  LOG("[BASIC] passive RX for %lu seconds. NO Modbus request transmitted. Current format only.\n",(unsigned long)seconds);
  uartStatus();
  uint8_t bytes[64]; uint32_t total=0, start=millis(); unsigned chunks=0;
  while(uint32_t(millis()-start)<seconds*1000UL && !abortRequested) {
    checkAbort(); size_t size=0;
    for(unsigned i=0;i<64 && meter.available();++i)bytes[size++]=uint8_t(meter.read());
    total+=size;if(size&&event)event(9,current,0,0,nullptr,bytes,size,false);
    if(size && chunks++<8)hexLog("PASSIVE RX chunk",bytes,size);
    delay(1);
  }
  LOG("[BASIC_END] bytes=%lu. No TX sent. No RX does NOT prove no RS485 connection. Chunks are not validated frames.\n",(unsigned long)total);
  evidence.passiveBytes+=total;if(abortRequested)evidence.aborted=true;
  uartStatus();
}
// Level 2 does not require a compatible energy map or valid CT/PT values.
bool probeLink(const Link &link) {
  uint8_t data[6]; bool dataOK=readRegisters(link,options.probeAddress,options.probeWords,data);
  bool replied=dataOK || lastReply==REPLY_EXCEPTION;
  if(dataOK)LOG("[COMM_FOUND] validated FC03 response. Register 0x%04X first-word=0x%04X\n",options.probeAddress,(uint16_t(data[0])<<8)|data[1]);
  else if(replied)LOG("[COMM_FOUND] valid exception response. Register/profile support still unknown\n");
  else LOG("[COMM_NOT_CONFIRMED] no matching response. Inspect RX/echo/UART errors\n");
  return replied;
}
void dumpRegisters(const Link &link,uint16_t address,uint8_t words){
  uint8_t data[6];if(!readRegisters(link,address,words,data))return;
  uint16_t values[3]={};for(uint8_t i=0;i<words;++i){values[i]=(uint16_t(data[2*i])<<8)|data[2*i+1];LOG("[REGISTER] 0x%04X = %04X (%u)\n",address+i,values[i],values[i]);}
  const auto &p=profiles::get(options.profile);
  for(const auto &r:{p.current,p.voltage,p.power,p.powerFactor,p.frequency,p.energy,p.reactiveEnergy})if(address==r.address&&words==r.words)
    LOG("[PROFILE_VALUE] %s address=0x%04X value=%.6f scale=%.8g. CT/PT not applied\n",p.name,address,profiles::decode(r,data),r.scale);
  if(words==2){uint32_t raw=meter::u32(values[0],values[1]);LOG("[UINT32] %lu [INT32] %.0f\n",(unsigned long)raw,meter::signed32(raw));}
  if(p.primaryFloat&&address==p.primaryFloat&&words==2)LOG("[PRIMARY_FLOAT_CANDIDATES] ABCD=%.6g CDAB=%.6g. Compare with meter LCD, neither selected automatically\n",double(meter::float32(values[0],values[1])),double(meter::float32(values[1],values[0])));
}
// Level 3: documented read-only map, independent reads, then kWh conversion.
void deepCheck(const Link &link) {
  LOG("[DEEPER] %u configured raw queries. Energy decode %s\n",auditCount,options.decodeEnergy?"ON":"OFF");
  for(unsigned i=0;i<auditCount&&!abortRequested;++i)dumpRegisters(link,auditPlan[i].address,auditPlan[i].words);
  if(options.decodeEnergy&&!abortRequested&&!readEnergy(link))LOG("[PROFILE_NOT_CONFIRMED] energy/scaling not accepted. Valid_data=%lu valid_exception=%lu\n",(unsigned long)evidence.data,(unsigned long)evidence.exceptions);
  uartStatus();
}

// Report observations first, then the next bounded experiment. Never equate
// silence with an absent/dead module: the four-pin board has no presence input.
void reportEvidence() {
  LOG("\n[REPORT_BEGIN] counts for last active test/scan/poll (stats clear resets). Not a hardware presence detector\n");
  LOG("[EVIDENCE] requests=%lu rx_bytes=%lu passive_bytes=%lu pre_tx_bytes=%lu valid_data=%lu valid_exception=%lu echo=%lu echo_prefix=%lu crc_bad=%lu short=%lu wrong=%lu overflow=%lu timeout=%lu local_uart_error=%lu energy_ok=%lu energy_failed=%lu pre_tx_busy=%lu aborted=%u\n",
      (unsigned long)evidence.requests,(unsigned long)evidence.rxBytes,(unsigned long)evidence.passiveBytes,(unsigned long)evidence.staleBytes,
      (unsigned long)evidence.data,(unsigned long)evidence.exceptions,(unsigned long)evidence.echoes,(unsigned long)evidence.echoPrefixes,
      (unsigned long)evidence.crcBad,(unsigned long)evidence.shortFrames,(unsigned long)evidence.wrongFrames,
      (unsigned long)evidence.overflows,(unsigned long)evidence.timeouts,(unsigned long)evidence.txErrors,
      (unsigned long)evidence.energyOK,(unsigned long)evidence.energyBad,(unsigned long)evidence.busBusy,evidence.aborted);
  if(evidence.aborted)LOG("[INCOMPLETE_TEST] aborted. Repeat the same test before comparing\n");
  if(evidence.data)LOG("[TRANSPORT_DATA_CONFIRMED] matching FC03/ID/length/CRC data. Meter identity and energy scale still require comparison with its display\n");
  else if(evidence.exceptions)LOG("[TRANSPORT_EXCEPTION_ONLY] matching CRC-valid exception. Communication replied but queried registers were not read\n");
  else if(evidence.txErrors)LOG("[LOCAL_UART_ERROR] fix local UART initialization/write first. Cannot diagnose external module health\n");
  else if(evidence.busBusy)LOG("[BUS_NOT_QUIET] pre-TX RX prevented an observed idle gap. Requests were withheld. Inspect activity/settings without concluding hardware absence or damage\n");
  else if(evidence.echoes)LOG("[ECHO_WITHOUT_REPLY] exact requests returned, no accepted slave reply. Compare connected/isolated captures\n");
  else if(evidence.rxBytes||evidence.passiveBytes||evidence.staleBytes)LOG("[RX_UNVALIDATED] activity exists but no accepted reply. Inspect hex, UART events and serial settings\n");
  else if(evidence.requests)LOG("[NO_RX_UNRESOLVED] no reply. Module absent/unpowered/failed, open RX, silent meter, wrong serial/ID and unsupported silent registers remain indistinguishable\n");
  else LOG("[NO_REQUEST_EVIDENCE] no active request recorded. Passive silence is normal for an unpolled slave\n");
  if(evidence.energyOK)LOG("[PROFILE_DECODED_UNVERIFIED] configured type/scale/conversion decoded. Verify address, word order and units against the meter display before acceptance\n");
  else LOG("[ENERGY_NOT_VERIFIED] do not interpret missing or rejected energy as zero\n");
  if(!evidence.data&&!evidence.exceptions)LOG("[NEXT_INPUT] In web Command input + Run command or Serial Monitor INPUT + Enter: status, then intermediate. Use rxcheck for a TTL observation. Paired captures require a real physical A/B change.\n");
  uartStatus();LOG("[REPORT_END] Copy OUTPUT from REPORT_BEGIN plus preceding TX/RX/settings when requesting support. Do not type log labels as commands.\n");
}
void diagnoseRun() {
  evidence=Evidence{};
  LOG("[DIAGNOSE_BEGIN] current ID/format only, not a full scan. Tests selected probe AND configured plan even if the first address is silent.\n");
  listenOnly(3);
  if(!abortRequested)probeLink(current);
  if(!abortRequested)deepCheck(current);
  if(abortRequested)evidence.aborted=true;
  reportEvidence();
}
// Optional weak-pull test of the TTL RX INPUT only. Does not drive RX HIGH/LOW,
// send bytes, measure module VCC, or measure the differential A/B bus.
void rxCheck() {
  polling=false;abortRequested=false;meter.end();activeBaud=0;
  unsigned highs[2]={};bool cancelled=false;
  for(unsigned phase=0;phase<2&&!cancelled;++phase){
    pinMode(options.rx,phase==0?INPUT_PULLUP:INPUT_PULLDOWN);delay(2);
    for(unsigned i=0;i<32;++i){checkAbort();if(abortRequested){cancelled=true;break;}highs[phase]+=digitalRead(options.rx)?1:0;delay(1);}
  }
  pinMode(options.rx,INPUT);openLink(current);
  if(cancelled){LOG("[RX_CHECK_ABORTED] UART restored\n");return;}
  LOG("[RX_BIAS] GPIO%d pullup_high=%u/32 pulldown_high=%u/32. UART restored. No Modbus TX\n",options.rx,highs[0],highs[1]);
  if(highs[0]==32&&highs[1]==0)LOG("[RX_WEAK_BIAS_FOLLOWING] weak pulls determine logic level: high impedance is possible (open lead, unplugged, unpowered or disabled receiver). NOT proof of which cause\n");
  else if(highs[0]==32&&highs[1]==32)LOG("[RX_HIGH_HELD] HIGH resists weak pulldown: consistent with driven idle or external bias. NOT proof module is healthy/present\n");
  else if(highs[0]==0&&highs[1]==0)LOG("[RX_LOW_HELD] LOW resists weak pullup: investigate held-low/break/short/driver state. NOT proof module is damaged\n");
  else LOG("[RX_VARIABLE] sampled TTL level changes or weak bias competes. Use UART hex/events or an instrument. No automatic fault verdict\n");
}
bool sameCaptureSettings(const Capture &a,const Capture &b){
  const DebugOptions &x=a.settings,&y=b.settings;
  if(a.link.id!=b.link.id||a.link.baud!=b.link.baud||a.link.parity!=b.link.parity||a.link.stops!=b.link.stops||a.count!=b.count)return false;
  if(x.profile!=y.profile||x.rx!=y.rx||x.tx!=y.tx||x.dir!=y.dir||x.manualDirection!=y.manualDirection||x.gapMs!=y.gapMs||x.settleUs!=y.settleUs||x.responseMs!=y.responseMs||x.probeAddress!=y.probeAddress||x.probeWords!=y.probeWords||x.energyAddress!=y.energyAddress||x.ratioAddress!=y.ratioAddress||x.energyScale!=y.energyScale||x.swappedWords!=y.swappedWords||x.decodeEnergy!=y.decodeEnergy)return false;
  for(uint8_t i=0;i<a.count;++i)if(a.plan[i].address!=b.plan[i].address||a.plan[i].words!=b.plan[i].words)return false;
  return true;
}
void compareCaptures(){
  if(!connectedCapture.present||!isolatedCapture.present){LOG("[COMPARE_NEEDS_TWO] run check connected with A/B attached, then check isolated with ONLY A/B detached at module. Labels are user assertions, not detected states.\n");return;}
  if(!sameCaptureSettings(connectedCapture,isolatedCapture)){LOG("[COMPARE_CONFIG_CHANGED] repeat both tests with identical ID/format/pins/probe/plan/profile/timeout\n");return;}
  const Evidence &a=connectedCapture.result,&b=isolatedCapture.result;
  if(a.txErrors||b.txErrors){LOG("[COMPARE_LOCAL_UART_ERROR] local UART failed in a capture. Resolve before assessing the physical path\n");return;}
  if(a.aborted||b.aborted){LOG("[COMPARE_INCOMPLETE] an aborted capture cannot support comparison. Repeat it\n");return;}
  LOG("[COMPARE] user-labeled A/B connected: rx=%lu echo=%lu data=%lu exception=%lu. A/B isolated: rx=%lu echo=%lu data=%lu exception=%lu\n",(unsigned long)a.rxBytes,(unsigned long)a.echoes,(unsigned long)a.data,(unsigned long)a.exceptions,(unsigned long)b.rxBytes,(unsigned long)b.echoes,(unsigned long)b.data,(unsigned long)b.exceptions);
  if(b.data||b.exceptions)LOG("[ISOLATION_CONTRADICTED] matching responses recorded in user-labeled isolated state. Verify test state or other signal path before attributing replies to the meter\n");
  else if(a.data||a.exceptions)LOG("[REPLY_REQUIRES_CONNECTED_PATH] validated reply seen only with A/B connected in these tests. Energy/map acceptance remains separate\n");
  else if(b.rxBytes||b.passiveBytes||b.staleBytes)LOG("[LOCAL_ACTIVITY_REPRODUCED] RX also exists with user-labeled A/B isolation. Those isolated bytes are not evidence of meter replies. Module/TTL/ESP path or local noise still need localization\n");
  else if(a.rxBytes||a.passiveBytes||a.staleBytes)LOG("[CONNECTED_ACTIVITY_ONLY] bytes seen only connected, but none valid. Compare serial settings and waveform. Meter data not established\n");
  else LOG("[BOTH_SILENT_UNRESOLVED] no RX in either test. Cannot distinguish missing/dead module from other silent paths using software alone. Measure module supply/TTL TX/RX or substitute one known-good link\n");
}
void captureCheck(bool connected){
  LOG("[USER_LABELED_TEST] %s. Firmware cannot detect whether you physically performed this connection state\n",connected?"A/B connected":"A/B detached at module. TTL and power retained");
  Capture &capture=connected?connectedCapture:isolatedCapture;
  capture.present=false;capture.link=current;capture.settings=options;capture.count=auditCount;memcpy(capture.plan,auditPlan,sizeof(auditPlan));
  diagnoseRun();capture.result=evidence;capture.present=true;compareCaptures();
}

uint16_t scanTotal(){return uint16_t(lastID-firstID+1)*(options.scanCurrent?1:baudCount*parityCount);}
bool validQuery(unsigned address,unsigned words){return address<=65535&&words>=1&&words<=3&&address+words<=65536UL;}
bool allowedPin(unsigned pin){if(pinReserved&&pinReserved(pin))return false;if(options.manualDirection&&pin==unsigned(options.dir))return false;return pin==heltec_board::PIN_RX||pin==heltec_board::PIN_TX||(pin>=10&&pin<=21)||(pin>=39&&pin<=42);}
void showPlan(){for(uint8_t i=0;i<auditCount;++i)LOG("[PLAN] %u address=0x%04X words=%u\n",i+1,auditPlan[i].address,auditPlan[i].words);}
void showDiscovery(const MeterDiscovery *source=nullptr){
  const auto &survey=source?*source:discovery;
  LOG("[DISCOVERY_REPORT] run=%lu phase=%s tested=%lu/%lu devices=%u requests=%lu timeout=%lu crc=%lu rejected=%lu\n",(unsigned long)survey.run,discoveryName(survey.phase),(unsigned long)survey.tested,(unsigned long)survey.total,survey.count,(unsigned long)survey.requests,(unsigned long)survey.timeouts,(unsigned long)survey.crcErrors,(unsigned long)survey.rejected);
  for(unsigned i=0;i<survey.count;++i){const auto &d=survey.found[i];LOG("[DEVICE %u] ID=%u baud=%lu 8%c%u map-address-evidence=%u (not identity)\n",i,d.link.slave,(unsigned long)d.link.baud,d.link.parity,d.link.stops,d.mapEvidence());
    for(unsigned j=0;j<d.count;++j){const auto &p=d.probes[j];LOG("[PROBE] FC03 0x%04X words=%u status=%02X/%02X confirmed=%u\n",p.address,p.words,p.status[0],p.status[1],p.confirmed());for(unsigned k=0;k<p.attempts;++k){hexLog("TX",p.tx[k],p.txSize[k]);hexLog("RX",p.rx[k],p.rxSize[k]);}}
  }
}
void showStatus(){
  LOG("[METER_PROFILE] %s (%s)\n",profiles::get(options.profile).name,profiles::get(options.profile).key);
  LOG("[SETTINGS] ID=%u baud=%lu 8%c%u RX=%d TX=%d timeout=%lu poll=%lu probe=0x%04X/%u range=%u..%u mode=%s candidates=%u\n",current.id,(unsigned long)current.baud,current.parity,current.stops,options.rx,options.tx,(unsigned long)options.responseMs,(unsigned long)options.pollMs,options.probeAddress,options.probeWords,firstID,lastID,options.scanCurrent?"current":"matrix",scanTotal());
  LOG("[TRANSPORT] direction=%s DIR%d settle=%uus gap=%ums last_status=0x%02X %s\n",options.manualDirection?"manual":"auto",options.dir,options.settleUs,options.gapMs,lastStatus,statusName(lastStatus));
  LOG("[PROFILE] energy=0x%04X ratios=0x%04X scale=%.12g order=%s decode=%s. RAM only\n",options.energyAddress,options.ratioAddress,options.energyScale,options.swappedWords?"swap":"normal",options.decodeEnergy?"on":"off");
  LOG("[SCAN_BAUDS]");for(uint8_t i=0;i<baudCount;++i)LOG(" %lu",(unsigned long)BAUDS[i]);
  LOG("\n[SCAN_PARITIES]");for(uint8_t i=0;i<parityCount;++i)LOG(" %c",PARITIES[i]);LOG("\n");
  showPlan();uartStatus();
}
void help(){
  LOG("DISCOVERY: discover | discoveryreport | stops 1|2. Current/matrix uses scanmode. Results are observations, not meter identity. Use timeout 350 for initial surveys\n");
  LOG("PROFILE: profile <key>. Available keys:\n");
  for(uint8_t id=0;id<profiles::COUNT;++id)if(profiles::selectable(id))LOG("  profile %s\n",profiles::get(id).key);
  LOG("\nMeter diagnostics 4.2.0-rc.16 | ModbusMaster 2.0.1 + fort hooks | FC03 ONLY | no register/NVS/filesystem writes\n");
  LOG("INPUT: web Command input + Run command, or Serial Monitor INPUT at 115200/Newline + Enter. Use one command at a time.\n");
  LOG("START: status, then intermediate for the selected profile probe. Diagnose runs the configured read plan. Copy OUTPUT to support, not to Command input.\n");
  LOG("ADL400: adl400 compares total/forward/reverse/reactive counters, stable PT/CT and ABCD/CDAB float samples in one read-only run\n");
  LOG("EVIDENCE: primary | report | rxcheck | check connected | check isolated | compare (connection labels are user supplied)\n");
  LOG("LAYERS: basic | listen 1..30 | intermediate | deeper | diagnose | read | poll | adl400 | status | help\n");
  LOG("RUNTIME: id 1 | baud 9600 | parity N | pins <RX> <TX> | timeout 2000 | interval 2000\n");
  LOG("PROBES: probe HEX WORDS | reg HEX WORDS. HEX PDU address, 1..3 words, no offset added. Status shows the selected probe\n");
  LOG("SCAN: range 1 16 | scanmode current or matrix | bauds 9600 19200 | parities NEO | scan\n");
  LOG("AUDIT: stats clear | plan clear | plan add 0080 1 | plan show (8-query limit)\n");
  LOG("DECODE: energy 0082 | ratios 002C | scale 0.001 | order normal or swap | decode on or off\n");
  LOG("x aborts and clears queued work, even in a UART wait. The queue holds up to 16 lines, and # starts a comment.\n");
  LOG("Default TX%d->DI, RX%d<-RO, DIR%d->DE+/RE. Manual direction with 100us settling. direction auto is an explicit alternative. Passive silence alone does not identify hardware.\n",
      heltec_board::PIN_TX,heltec_board::PIN_RX,heltec_board::PIN_RS485_DE);
}
void command(const char *line) {
  if(!strcmp(line,"resume")){if(onResume)onResume();return;}
  unsigned a=0,b=0; unsigned long baud=0; char parity=0, extra=0;double scalar=0;char token[32]={};
  if (!strcmp(line,"help") || !strcmp(line,"h")) { help(); return; }
  if (!strcmp(line,"x") || !strcmp(line,"stop")) { emergencyStop(); return; }
  if (!strcmp(line,"status")) { showStatus(); return; }
  if (!strcmp(line,"discoveryreport")){showDiscovery();return;}
  if (!strcmp(line,"report")) { reportEvidence(); return; }
  if(discovery.running()){LOG("Discovery active. Use x or stop to cancel, or discoveryreport to inspect completed evidence\n");return;}
  if (scanning) { LOG("Scan active. Use x to abort.\n"); return; }
  if(!strcmp(line,"direction manual")||!strcmp(line,"direction auto")){
    bool manual=!strcmp(line,"direction manual");if(manual&&(options.rx==options.dir||options.tx==options.dir)){LOG("Direction pin overlaps UART. Restore separate RX/TX pins first\n");return;}
    polling=false;options.manualDirection=manual;activeBaud=0;openLink(current);showStatus();return;
  }
  if(sscanf(line,"settle %u %c",&a,&extra)==1&&a>=20&&a<=1000){options.settleUs=uint16_t(a);showStatus();return;}
  if(sscanf(line,"gap %u %c",&a,&extra)==1&&a>=4&&a<=2000){options.gapMs=uint16_t(a);showStatus();return;}
  if(!strcmp(line,"adl400")){compareAdl400();return;}
  if(!strcmp(line,"primary")){abortRequested=false;polling=false;const auto &p=profiles::get(options.profile);if(p.primaryFloat)dumpRegisters(current,p.primaryFloat,2);else LOG("[UNSUPPORTED] This profile has no documented primary float energy register. Use read for the selected profile energy conversion\n");return;}
  if(sscanf(line,"profile %31s %c",token,&extra)==1){uint8_t id=0;if(profiles::parse(token,id)){polling=false;selectProfile(id);showStatus();return;}}
  if(!strncmp(line,"discoverplan ",13)){if(parseDiscoveryPlan(line+13,discoveryOptions))LOG("Discovery plan updated in RAM\n");else LOG("Invalid discovery plan. Use HEX:WORDS pairs separated by commas, at most eight\n");return;}
  if(!strcmp(line,"discover")){DiscoveryConfig c=discoveryOptions;c.first=firstID;c.last=lastID;c.preferred.baud=current.baud;c.preferred.slave=current.id;c.preferred.parity=current.parity;c.preferred.stops=current.stops;c.direction=options.manualDirection?0:1;c.matrix=!options.scanCurrent;c.responseMs=uint16_t(options.responseMs>3000?3000:options.responseMs<150?150:options.responseMs);abortRequested=false;polling=false;evidence=Evidence{};uint32_t nextRun=discovery.run+1;if(!nextRun)nextRun=1;discovery.begin(c,nextRun,millis(),0);LOG("[DISCOVERY] FC03 multi-address survey, %lu query slots. No manufacturer identification or energy acceptance\n",(unsigned long)discovery.total);return;}
  if(sscanf(line,"stops %u %c",&a,&extra)==1&&(a==1||a==2)){polling=false;current.stops=uint8_t(a);activeBaud=0;openLink(current);showStatus();return;}
  if(!strcmp(line,"rxcheck")){rxCheck();return;}
  if(!strcmp(line,"check connected")){captureCheck(true);return;}
  if(!strcmp(line,"check isolated")){captureCheck(false);return;}
  if(!strcmp(line,"compare")){compareCaptures();return;}
  if(sscanf(line,"pins %u %u %c",&a,&b,&extra)==2){if(a==b||!allowedPin(a)||!allowedPin(b)){LOG("[PIN_REJECTED] UART pins must be distinct, supported and free of other peripheral reservations\n");return;}polling=false;options.rx=a;options.tx=b;openLink(current);showStatus();return;}
  if(sscanf(line,"timeout %lu %c",&baud,&extra)==1&&baud>=50&&baud<=5000){polling=false;options.responseMs=baud;showStatus();return;}
  if(sscanf(line,"interval %lu %c",&baud,&extra)==1&&baud>=100&&baud<=60000){polling=false;options.pollMs=baud;showStatus();return;}
  if(sscanf(line,"probe %x %u %c",&a,&b,&extra)==2&&validQuery(a,b)){polling=false;options.probeAddress=a;options.probeWords=b;showStatus();return;}
  if(sscanf(line,"energy %x %c",&a,&extra)==1&&validQuery(a,2)){polling=false;options.energyAddress=a;showStatus();return;}
  if(sscanf(line,"ratios %x %c",&a,&extra)==1&&validQuery(a,profiles::get(options.profile).ratioWords)){polling=false;options.ratioAddress=a;showStatus();return;}
  if(sscanf(line,"scale %lf %c",&scalar,&extra)==1&&isfinite(scalar)&&scalar>=1e-12&&scalar<=1e6){polling=false;options.energyScale=scalar;showStatus();return;}
  if(sscanf(line,"order %15s %c",token,&extra)==1&&(!strcmp(token,"normal")||!strcmp(token,"swap"))){polling=false;options.swappedWords=!strcmp(token,"swap");showStatus();return;}
  if(sscanf(line,"decode %15s %c",token,&extra)==1&&(!strcmp(token,"on")||!strcmp(token,"off"))){polling=false;options.decodeEnergy=!strcmp(token,"on");showStatus();return;}
  if(sscanf(line,"scanmode %15s %c",token,&extra)==1&&(!strcmp(token,"current")||!strcmp(token,"matrix"))){polling=false;options.scanCurrent=!strcmp(token,"current");showStatus();return;}
  if(!strcmp(line,"plan clear")){polling=false;auditCount=0;LOG("[PLAN] cleared. Add raw queries before deeper\n");return;}
  if(!strcmp(line,"plan show")){showPlan();return;}
  if(sscanf(line,"plan add %x %u %c",&a,&b,&extra)==2&&validQuery(a,b)&&auditCount<8){polling=false;auditPlan[auditCount++]={uint16_t(a),uint8_t(b)};showPlan();return;}
  if(!strncmp(line,"bauds ",6)){
    uint32_t rates[6]={};uint8_t count=0;const char *cursor=line+6;bool ok=true;
    while(*cursor&&ok){while(*cursor==' ')++cursor;if(!*cursor)break;unsigned long value=0;int used=0;
      if(sscanf(cursor,"%lu%n",&value,&used)!=1||!supportedBaud(value)||count==6){ok=false;break;}
      for(uint8_t i=0;i<count;++i)if(rates[i]==value)ok=false;
      if(!ok)break;
      rates[count++]=value;cursor+=used;if(*cursor&&*cursor!=' ')ok=false;
    }
    if(ok&&count){polling=false;memcpy(BAUDS,rates,sizeof(rates));baudCount=count;showStatus();return;}
  }
  if(sscanf(line,"parities %15s %c",token,&extra)==1){
    uint8_t count=strlen(token);bool ok=count>=1&&count<=3;char modes[3]={};
    for(uint8_t i=0;i<count&&ok;++i){modes[i]=char(toupper(uint8_t(token[i])));if(modes[i]!='N'&&modes[i]!='E'&&modes[i]!='O')ok=false;for(uint8_t j=0;j<i;++j)if(modes[j]==modes[i])ok=false;}
    if(ok){polling=false;memcpy(PARITIES,modes,3);parityCount=count;showStatus();return;}
  }
  if(!strcmp(line,"stats clear")){evidence=Evidence{};parityErrors.store(0);frameErrors.store(0);fifoErrors.store(0);bufferErrors.store(0);breakErrors.store(0);uartStatus();return;}
  if (!strcmp(line,"basic")) { evidence=Evidence{};listenOnly(5); return; }
  if (sscanf(line,"listen %u %c",&a,&extra)==1 && a>=1 && a<=30) { evidence=Evidence{};listenOnly(a); return; }
  if (!strcmp(line,"intermediate")) { evidence=Evidence{};abortRequested=false; polling=false; probeLink(current); uartStatus(); return; }
  if (!strcmp(line,"deeper")) { evidence=Evidence{};abortRequested=false; polling=false; deepCheck(current); return; }
  if (!strcmp(line,"diagnose")) { diagnoseRun(); return; }
  if (sscanf(line,"reg %x %u %c",&a,&b,&extra)==2 && validQuery(a,b)) { evidence=Evidence{};abortRequested=false; polling=false; dumpRegisters(current,uint16_t(a),uint8_t(b)); uartStatus(); return; }
  if (!strcmp(line,"scan")) {
    evidence=Evidence{};probe=0; scanning=true; polling=false; abortRequested=false;
    showStatus();LOG("Communication scan starts: %u candidates. Valid exception counts as a reply. Type x to abort.\n",scanTotal()); return;
  }
  if (!strcmp(line,"read")) { evidence=Evidence{};abortRequested=false; polling=false; readEnergy(current); return; }
  if (!strcmp(line,"poll")) { evidence=Evidence{};abortRequested=false; polling=!polling; lastPoll=millis()-options.pollMs; LOG("Polling %s\n",polling?"ON":"OFF"); return; }
  if (sscanf(line,"id %u %c",&a,&extra)==1 && a>=1 && a<=247) { polling=false;current.id=a;showStatus();return; }
  if (sscanf(line,"baud %lu %c",&baud,&extra)==1 && supportedBaud(baud)) { polling=false;current.baud=baud;showStatus();return; }
  if (sscanf(line,"parity %c %c",&parity,&extra)==1) {
    parity=char(toupper(uint8_t(parity))); if (parity=='N'||parity=='E'||parity=='O') { polling=false;current.parity=parity;showStatus();return; }
  }
  if (sscanf(line,"range %u %u %c",&a,&b,&extra)==2 && a>=1 && b<=247 && a<=b) { polling=false;firstID=a;lastID=b;showStatus();return; }
  LOG("Unknown/invalid command. Type help.\n");
}
void serialInput(){
  if(serialInputEnabled)pumpConsole();
  if(scanning||!consoleCount)return;
  char line[CONSOLE_LINE];strcpy(line,consoleQueue[consoleHead]);consoleHead=(consoleHead+1)%CONSOLE_CAPACITY;--consoleCount;
  executing=true;LOG("[COMMAND_INPUT] %s\n",line);command(line);executing=false;
}

  explicit FortDiagnostics(HardwareSerial &port,char *storage=nullptr,size_t capacity=0):meter(port),transport(port),logStorage(storage),logCapacity(capacity){selectProfile(profiles::FORT);}
  void (*service)()=nullptr;
  void (*event)(uint8_t,const Link &,uint16_t,uint8_t,const uint8_t *,const uint8_t *,size_t,bool)=nullptr;
  void (*onResume)()=nullptr;
  bool (*pinReserved)(unsigned)=nullptr;
  bool serialInputEnabled=false,serialOutput=false,executing=false,directionPinReserved=false;
  char *logStorage=nullptr;size_t logCapacity=0,logStart=0,logUsed=0;
  uint32_t logDiscarded=0,serialOffset=0;
  void logf(const char *format,...) {
    if(!logStorage&&!serialOutput)return;
    char text[512];va_list args;va_start(args,format);int wanted=vsnprintf(text,sizeof(text),format,args);va_end(args);
    size_t size=wanted<0?0:size_t(wanted)<sizeof(text)?size_t(wanted):sizeof(text)-1;
    for(size_t i=0;logStorage&&i<size;++i){
      if(logUsed<logCapacity)logStorage[(logStart+logUsed++)%logCapacity]=text[i];
      else{logStorage[logStart]=text[i];logStart=(logStart+1)%logCapacity;++logDiscarded;}
    }

  }
  void copyLog(char *out,size_t capacity)const{
    if(!capacity)return;
    size_t count=logUsed<capacity-1?logUsed:capacity-1;
    for(size_t i=0;i<count;++i)out[i]=logStorage[(logStart+i)%logCapacity];
    out[count]=0;
  }
  void clearLog(){logStart=logUsed=0;logDiscarded=serialOffset=0;}
  // Give an engine constructed without storage its log. The owner of the
  // engine calls this from the task that runs it; the storage must outlive it.
  void attachLog(char *storage,size_t capacity){clearLog();logStorage=storage;logCapacity=storage?capacity:0;}
  void drainSerial(){
    if(!serialOutput||!Serial||!logStorage)return;
    if(serialOffset<logDiscarded)serialOffset=logDiscarded;
    size_t available=Serial.availableForWrite(),pending=logDiscarded+logUsed-serialOffset;
    size_t amount=available<pending?available:pending;if(amount>128)amount=128;
    uint8_t text[128];for(size_t i=0;i<amount;++i)text[i]=logStorage[(logStart+serialOffset-logDiscarded+i)%logCapacity];
    if(amount)serialOffset+=Serial.write(text,amount);
  }
  bool submit(const char *line){
    size_t size=strlen(line);if(!size||size>=CONSOLE_LINE)return false;
    if(!strcmp(line,"x")||!strcmp(line,"stop")){emergencyStop();return true;}
    if(consoleCount>=CONSOLE_CAPACITY)return false;
    strcpy(consoleQueue[consoleTail],line);consoleTail=(consoleTail+1)%CONSOLE_CAPACITY;++consoleCount;return true;
  }
  bool busy()const{return executing||discovery.running()||scanning||polling||consoleCount||resumePending;}
  void tick(){
  if(resumePending){resumePending=false;if(onResume)onResume();return;}
  serialInput();
  if(discovery.running()){discovery.step(*this,millis(),0);if(!discovery.running())showDiscovery();return;}
  if (scanning) {
    checkAbort();
    if (abortRequested) { scanning=false; LOG("Scan aborted. Previous reader settings retained.\n"); }
    else {
      uint16_t count=lastID-firstID+1, mode=probe/count;
      Link candidate; candidate.id=firstID+probe%count; candidate.baud=options.scanCurrent?current.baud:BAUDS[mode/parityCount]; candidate.parity=options.scanCurrent?current.parity:PARITIES[mode%parityCount];
      LOG("\nSCAN %u/%u\n",probe+1,scanTotal());
      bool found=probeLink(candidate); ++probe;
      if (abortRequested) { scanning=false; LOG("Scan aborted. Previous reader settings retained.\n"); }
      else if (found) { current=candidate; scanning=false; LOG("[COMM_FOUND] ID=%u %lu 8%c%u. Reader settings selected in RAM. Use deeper to check the selected profile registers before poll.\n",current.id,(unsigned long)current.baud,current.parity,current.stops); }
      else if (probe>=scanTotal()) { scanning=false; LOG("[SCAN_FINISHED] no matching Modbus reply found. Settings retained. UART RX/errors/echo and register support are separate observations.\n"); }
    }
  } else if (polling && uint32_t(millis()-lastPoll)>=options.pollMs) {
    lastPoll=millis(); readEnergy(current); if (abortRequested) polling=false;
  }

  }
};
#undef LOG
using DiagnosticEngine=FortDiagnostics;
} // namespace fort
