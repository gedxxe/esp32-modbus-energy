// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <Arduino.h>
#include "HeltecBoardPins.h"
#include "ModbusMaster.h"
#include "MeterProfiles.h"
#include <string.h>
#include <math.h>

namespace fort {
namespace meter {
constexpr uint16_t CURRENT_A=0x0058,VOLTAGE_A=0x0042,POWER_TOTAL=0x006A;
constexpr uint16_t FREQUENCY=0x0080,SECONDARY_ENERGY=0x0082,PRIMARY_ENERGY=0x008A,RATIOS=0x002C;
constexpr uint8_t HANDSHAKE_WORDS=2;
inline uint32_t u32(uint16_t hi,uint16_t lo){return (uint32_t(hi)<<16)|lo;}
inline double signed32(uint32_t raw){return (raw&0x80000000UL)?double(int64_t(raw)-4294967296LL):double(raw);}
inline float float32(uint16_t hi,uint16_t lo){uint32_t raw=u32(hi,lo);float value;static_assert(sizeof(value)==4,"IEEE754 float32 required");memcpy(&value,&raw,4);return value;}
}
inline uint16_t meterCRC(const uint8_t *data,size_t size){uint16_t crc=0xFFFF;while(size--)crc=crc16_update(crc,*data++);return crc;}
constexpr uint8_t MAX_FC03_WORDS = 12;
struct MeterLink {uint32_t baud=9600;uint8_t id=1;char parity='N';uint8_t stops=1;};
struct TransportOptions {
  int rx=heltec_board::PIN_RX,tx=heltec_board::PIN_TX,dir=heltec_board::PIN_RS485_DE;
  bool manual=true,rawFC03=false;
  uint16_t responseMs=2000,settleUs=100,gapMs=200;
};
struct Transaction {
  uint8_t tx[8]={},rx[64]={};
  uint8_t txSize=0,rxSize=0,status=0xE2,libraryStatus=0xE2;
  uint16_t staleBytes=0;uint8_t stale[16]={};
  bool overflow=false,writeError=false,aborted=false,exception=false,echo=false;
  uint8_t frameOffset=0,frameSize=0; // CRC-validated span in captured RX, including any preceding noise
};
// ModbusMaster owns request construction and response-length parsing. The stream
// adapter records actual I/O, bounds pathological input, and adds strict FC03
// post-validation. It never strips an echo or searches for a plausible subframe.
class FortTransport {
 public:
  using Event=void(*)(void*,uint8_t,const MeterLink&,uint16_t,uint8_t,const uint8_t*,const uint8_t*,size_t,bool);
  using Service=bool(*)(void*);
  explicit FortTransport(HardwareSerial &uart):uart(uart),observed(*this){}
  TransportOptions options{};Transaction last{};
  Event event=nullptr;Service service=nullptr;void *context=nullptr;
  uint32_t activeBaud=0;char activeParity=0;uint8_t activeStops=0;int activeRx=-1,activeTx=-1;
  int configuredDir=-1;bool configuredManual=false;
  void invalidate(){activeBaud=0;}
  bool open(const MeterLink &link){
    if((link.stops!=1&&link.stops!=2)||(link.parity!='N'&&link.parity!='E'&&link.parity!='O'))return false;
    if(options.manual&&(options.dir==options.rx||options.dir==options.tx))return false;
    if(configuredManual&&(!options.manual||configuredDir!=options.dir)){digitalWrite(configuredDir,LOW);}
    if(options.manual){pinMode(options.dir,OUTPUT);digitalWrite(options.dir,LOW);}
    configuredManual=options.manual;configuredDir=options.dir;
    if(activeBaud==link.baud&&activeParity==link.parity&&activeStops==link.stops&&activeRx==options.rx&&activeTx==options.tx&&uart)return true;
    uart.end();uart.setRxBufferSize(256);
    uint32_t format=link.stops==2?(link.parity=='E'?SERIAL_8E2:link.parity=='O'?SERIAL_8O2:SERIAL_8N2):(link.parity=='E'?SERIAL_8E1:link.parity=='O'?SERIAL_8O1:SERIAL_8N1);
    uart.begin(link.baud,format,options.rx,options.tx);
    if(!uart){activeBaud=0;return false;}
    activeBaud=link.baud;activeParity=link.parity;activeStops=link.stops;activeRx=options.rx;activeTx=options.tx;return true;
  }
  uint8_t read(const MeterLink &link,uint16_t address,uint8_t words,uint16_t *out){
    last=Transaction{};current=link;currentAddress=address;currentWords=words;
    if(link.id<1||link.id>247||words<1||words>MAX_FC03_WORDS||uint32_t(address)+words>65536UL){last.status=0xE6;return last.status;}
    // Preserve the 200 ms spacing used by the field-proven reference. Buffered
    // RX is drained before TX, and noise cannot prevent a bounded probe.
    while(haveFinish&&uint32_t(millis()-lastFinish)<options.gapMs){
      if(cooperate()){last.aborted=true;last.status=0xE4;return last.status;}delay(1);
    }
    if(cooperate()){last.aborted=true;last.status=0xE4;return last.status;}
    if(!open(link)){last.status=0xE5;emit(8);return last.status;}
    planned[0]=link.id;planned[1]=3;planned[2]=uint8_t(address>>8);planned[3]=uint8_t(address);planned[4]=0;planned[5]=words;
    uint16_t crc=meterCRC(planned,6);planned[6]=uint8_t(crc);planned[7]=uint8_t(crc>>8);
    // The ADL400 field-proven sketch uses a bounded CRC-based raw RTU parser.
    // Keep this mode in the shared transport, not in a separate diagnostic parser.
    if(options.rawFC03){
      last.status=readRawFC03(link,words,out);
      haveFinish=true;lastFinish=millis();
      return last.status;
    }
    FortTransport *previous=active();active()=this;receiving=false;preReads=0;firstRX=true;
    master.begin(link.id,observed);master.clearResponseBuffer();master.setResponseTimeout(options.responseMs);
    master.preTransmission(beforeThunk);master.postTransmission(afterThunk);master.idle(idleThunk);master.abortCheck(abortThunk);
    last.libraryStatus=master.readHoldingRegisters(address,words);
    // Capture only bytes already buffered after the library finishes. No gap is
    // required to accept a complete response, and no trailing prefix is removed.
    for(unsigned n=0;last.txSize&&n<64&&uart.available();++n)capture(uint8_t(uart.read()));
    active()=previous;if(options.manual)digitalWrite(options.dir,LOW);
    haveFinish=true;lastFinish=millis();last.status=last.libraryStatus;
    if(last.writeError)last.status=0xE5;
    else if(last.overflow)last.status=0xE7;
    else if(last.aborted)last.status=0xE4;
    else if(last.rxSize==8&&!memcmp(last.tx,last.rx,8)){last.echo=true;last.status=0xE6;}
    else if(last.status==0||(last.status>=1&&last.status<=0x7F)){
      // Upstream 2.0.1 returns exceptions before checking their CRC. Check the
      // captured exception exactly as rigorously as a successful data response.
      if(last.rxSize<5)last.status=0xE6;
      else if(meterCRC(last.rx,last.rxSize-2)!=(uint16_t(last.rx[last.rxSize-2])|(uint16_t(last.rx[last.rxSize-1])<<8)))last.status=0xE3;
      else if(last.rx[0]!=link.id)last.status=0xE0;
      else if(last.rx[1]==0x83&&last.rxSize==5&&last.rx[2]>=1&&last.rx[2]<=0x7F){last.status=last.rx[2];last.exception=true;}
      else if(last.rx[1]!=3)last.status=0xE1;
      else if(last.libraryStatus!=0||last.rxSize!=5+2*words||last.rx[2]!=2*words)last.status=0xE6;
      else{for(uint8_t i=0;i<words;++i)out[i]=master.getResponseBuffer(i);last.status=0;}
    }
    if(last.txSize||last.writeError){
      uint8_t kind=last.writeError?8:(last.aborted||(last.status==0xE2&&last.rxSize))?5:last.rxSize?4:6;
      emit(kind,last.rx,last.rxSize,last.overflow);
    }
    return last.status;
  }
 private:
  HardwareSerial &uart;ModbusMaster master;
  MeterLink current{};uint16_t currentAddress=0;uint8_t currentWords=0,planned[8]={};
  bool receiving=false,firstRX=true,haveFinish=false;uint16_t preReads=0;uint32_t lastFinish=0;
  static FortTransport *&active(){static FortTransport *owner=nullptr;return owner;}
  bool cooperate(){bool stop=service&&service(context);if(stop)last.aborted=true;return stop;}
  void emit(uint8_t kind,const uint8_t *bytes=nullptr,size_t size=0,bool overflow=false){if(event)event(context,kind,current,currentAddress,currentWords,planned,bytes,size,overflow);}
  uint8_t readRawFC03(const MeterLink &link,uint8_t words,uint16_t *out){
    bool badCRC=false;
    receiving=false;firstRX=true;
    // Drain previous bytes before TX. This never treats stale input as a reply.
    for(unsigned n=0;n<256&&uart.available();++n){
      int byte=uart.read();if(byte<0)break;
      if(last.staleBytes<sizeof(last.stale))last.stale[last.staleBytes]=uint8_t(byte);
      ++last.staleBytes;
    }
    if(uart.available())last.overflow=true;
    if(last.staleBytes)emit(7,last.stale,last.staleBytes<sizeof(last.stale)?last.staleBytes:sizeof(last.stale),last.staleBytes>sizeof(last.stale));
    if(last.overflow){last.status=last.libraryStatus=0xE7;return last.status;}
    if(cooperate()){last.aborted=true;last.status=last.libraryStatus=0xE4;return last.status;}
    if(options.manual){digitalWrite(options.dir,HIGH);delayMicroseconds(options.settleUs);}
    emit(1);
    size_t written=uart.write(planned,sizeof(planned));
    last.txSize=uint8_t(written>sizeof(planned)?sizeof(planned):written);
    memcpy(last.tx,planned,last.txSize);
    if(written!=sizeof(planned))last.writeError=true;
    uart.flush();
    delayMicroseconds(150); // Field-tested guard after TX completes, before RX.
    if(options.manual)digitalWrite(options.dir,LOW);
    receiving=true;emit(2,last.tx,last.txSize);
    if(last.writeError){last.status=last.libraryStatus=0xE5;emit(8,last.rx,last.rxSize);return last.status;}
    uint32_t began=millis();
    last.status=0xE2;
    while(uint32_t(millis()-began)<options.responseMs){
      if(cooperate()){last.aborted=true;last.status=0xE4;break;}
      while(uart.available()){
        int byte=uart.read();if(byte<0)break;
        capture(uint8_t(byte));
        if(last.overflow){last.status=0xE7;break;}
      }
      if(last.overflow)break;
      // A full TX echo is not a response. Continue searching for a separate,
      // CRC-valid FC03 reply: a transceiver may deliver echo *and* meter data.
      // The known-good standalone scanner likewise searches within RX bytes.
      if(last.rxSize>=8&&!memcmp(last.rx,planned,8))last.echo=true;
      for(size_t pos=0;pos+5<=last.rxSize;++pos){
        // Never interpret any part of a captured eight-byte request echo as
        // response data; an actual reply must start after that prefix.
        if(last.echo&&pos<8)continue;
        if(last.rx[pos]!=link.id)continue;
        bool exception=last.rx[pos+1]==0x83;
        if(!exception&&last.rx[pos+1]!=0x03)continue;
        if(!exception&&last.rx[pos+2]!=2*words)continue;
        size_t length=exception?5:size_t(last.rx[pos+2])+5;
        if(pos+length>last.rxSize)continue;
        uint16_t crc=meterCRC(last.rx+pos,length-2);
        uint16_t received=uint16_t(last.rx[pos+length-2])|(uint16_t(last.rx[pos+length-1])<<8);
        if(crc!=received){badCRC=true;continue;}
        // Reject malformed exception codes before committing a frame. Keep
        // searching: a later CRC-valid data response may still be present.
        if(exception&&(!last.rx[pos+2]||last.rx[pos+2]>0x7F))continue;
        last.frameOffset=uint8_t(pos);last.frameSize=uint8_t(length);
        if(exception){
          last.exception=true;last.status=last.rx[pos+2];
        }else{
          for(uint8_t i=0;i<words;++i)out[i]=uint16_t(last.rx[pos+3+2*i])<<8|last.rx[pos+4+2*i];
          last.status=0;
        }
        break;
      }
      if(last.frameSize)break;
      delay(1);
    }
    if(!last.frameSize&&!last.aborted&&!last.overflow){
      last.status=badCRC?0xE3:last.echo?0xE6:last.rxSize?0xE6:0xE2;
    }
    last.libraryStatus=last.status;
    if(last.txSize){
      uint8_t kind=last.aborted?5:last.rxSize?4:6;
      emit(kind,last.rx,last.rxSize,last.overflow);
    }
    return last.status;
  }
  void capture(uint8_t byte){
    if(last.rxSize<sizeof(last.rx))last.rx[last.rxSize++]=byte;else last.overflow=true;
    if(firstRX){firstRX=false;emit(3,last.rx,last.rxSize,false);}
  }
  static void beforeThunk(){auto p=active();if(!p)return;
    if(p->last.staleBytes)p->emit(7,p->last.stale,p->last.staleBytes<16?p->last.staleBytes:16,p->last.staleBytes>16);
    if(p->options.manual){digitalWrite(p->options.dir,HIGH);delayMicroseconds(p->options.settleUs);}
    p->emit(1);}
  static void afterThunk(){auto p=active();if(!p)return;
    if(p->options.manual){digitalWrite(p->options.dir,LOW);delayMicroseconds(p->options.settleUs);}
    p->receiving=true;p->emit(2,p->last.tx,p->last.txSize);}
  static void idleThunk(){auto p=active();if(p)p->cooperate();delay(1);}
  static bool abortThunk(){auto p=active();return p&&(p->cooperate()||p->last.overflow||p->last.writeError);}
  class ObservedStream:public Stream {
   public:
    explicit ObservedStream(FortTransport &owner):owner(owner){}
    int available()override{
      if(owner.receiving&&owner.last.rxSize>=sizeof(owner.last.rx)){if(owner.uart.available())owner.last.overflow=true;return 0;}
      return owner.uart.available();
    }
    int read()override{
      owner.cooperate();
      if(!owner.receiving&&owner.preReads++>=256)return -1;
      if(owner.receiving&&owner.last.rxSize>=sizeof(owner.last.rx)){owner.last.overflow=true;return -1;}
      int byte=owner.uart.read();if(byte<0)return -1;
      if(owner.receiving)owner.capture(uint8_t(byte));
      else{if(owner.last.staleBytes<16)owner.last.stale[owner.last.staleBytes]=uint8_t(byte);++owner.last.staleBytes;}
      return byte;
    }
    int peek()override{return owner.uart.peek();}
    void flush()override{owner.uart.flush();}
    size_t write(uint8_t byte)override{
      size_t count=owner.uart.write(byte);
      if(count==1&&owner.last.txSize<8)owner.last.tx[owner.last.txSize++]=byte;
      if(count!=1)owner.last.writeError=true;
      return count;
    }
   private:FortTransport &owner;
  } observed;
};
} // namespace fort
