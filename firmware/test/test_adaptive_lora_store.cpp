// SPDX-License-Identifier: GPL-3.0-only
// Native tests for the Adaptive-LoRa station records (C++11).
#include "adaptive_lora_store.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <string>
#include <vector>
#undef assert
#define assert(x) do{if(!(x)){std::cerr<<"FAIL adaptive store line "<<__LINE__<<": "<<#x<<"\n";std::exit(1);}}while(0)
using namespace fort;
using namespace fort::adaptive;

struct Store {
  std::map<std::string,std::vector<uint8_t>> data;bool lie=false;
  bool isKey(const char *key){return data.count(key)!=0;}
  size_t getBytesLength(const char *key){return data[key].size();}
  size_t getBytes(const char *key,void *p,size_t n){size_t count=std::min(n,data[key].size());memcpy(p,data[key].data(),count);return count;}
  size_t putBytes(const char *key,const void *p,size_t n){const uint8_t *b=static_cast<const uint8_t*>(p);data[key]=std::vector<uint8_t>(b,b+n);if(lie&&n)data[key][0]^=1;return n;}
};

// Vectors generated from the upstream functions config_blob() and credential_blob()
// in gedxxe/Adaptive-LoRa e6181be tools/secure_provision.py, extracted with ast and
// executed without the cryptography import:
//   config_blob(2,1,3,1,3000)
//   credential_blob(2,1,3,1,4,bytes([0x11]*16),bytes([4])+bytes([0x22]*64)+bytes([0x33]*16))
//   config_blob(1,1,1,1,3000)   (gateway role)
// Synthetic key bytes only; never real credentials.
const char CLIENT_DEVICE[]="4d464443010002000100030001000000b80b0000fe327f9f";
const char CLIENT_V7[]="414c3037020100010003000411111111111111111111111111111111"
  "0422222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222"
  "33333333333333333333333333333333";
const char GATEWAY_DEVICE[]="4d464443010001000100010001000000b80b00001f39f44b";

std::vector<uint8_t> bytes(const std::string &hex){
  std::vector<uint8_t> out;
  for(size_t i=0;i+1<hex.size();i+=2)out.push_back(uint8_t(std::strtoul(hex.substr(i,2).c_str(),nullptr,16)));
  return out;
}
std::string hex(const std::vector<uint8_t> &b){
  static const char d[]="0123456789abcdef";std::string s;
  for(uint8_t v:b){s+=d[v>>4];s+=d[v&15];}
  return s;
}
std::string csv(const std::string &device,const std::string &record,const char *eol="\n",bool trailing=true){
  std::string s=std::string("key,type,encoding,value")+eol+"alora_v7cfg,namespace,,"+eol+
    "device,data,hex2bin,"+device+eol+"alora_sec,namespace,,"+eol+"v7,data,hex2bin,"+record;
  if(trailing)s+=eol;
  return s;
}
const char *parse(const std::string &text,Credential &c){return parseCredentialCsv(text.data(),text.size(),c);}
// Rebuild a device blob with a fresh upstream FNV checksum after editing a field.
std::string resealDevice(std::vector<uint8_t> d){lora::put32(d.data()+20,fnv1a(d.data(),20));return hex(d);}

int main(){
  // ---- stack record ------------------------------------------------------
  {
    StackSettings s;assert(validStack(s)&&s.stack==STACK_V1&&s.policy==TELEMETRY_WHEN_HTTPS_OFFLINE&&s.minutes==10);
    uint8_t p[STACK_RECORD_SIZE];StackSettings out;uint32_t gen=0;
    s.stack=STACK_ADAPTIVE;s.policy=TELEMETRY_ALWAYS;s.minutes=1440;
    encodeStack(s,7,p);
    assert(decodeStack(p,sizeof(p),out,gen)&&sameStack(out,s)&&gen==7);
    assert(!decodeStack(p,sizeof(p)-1,out,gen));
    for(size_t i=0;i<sizeof(p);++i){uint8_t q[STACK_RECORD_SIZE];memcpy(q,p,sizeof(q));q[i]^=1;assert(!decodeStack(q,sizeof(q),out,gen));}
    StackSettings bad=s;bad.minutes=9;assert(!validStack(bad));bad.minutes=1441;assert(!validStack(bad));
    bad=s;bad.stack=2;assert(!validStack(bad));bad=s;bad.policy=3;assert(!validStack(bad));
    encodeStack(s,0,p);assert(!decodeStack(p,sizeof(p),out,gen)); // zero generation
  }
  {
    Store b;StackStore st;
    assert(st.load(b)&&!st.corrupt&&st.bank<0&&st.settings.stack==STACK_V1); // absent: defaults
    StackSettings s;s.stack=STACK_ADAPTIVE;
    assert(st.save(b,s)&&st.bank==0&&st.generation==1&&b.isKey("lstk_a"));
    s.minutes=30;assert(st.save(b,s)&&st.bank==1&&st.generation==2&&b.isKey("lstk_b"));
    StackStore again;assert(again.load(b)&&again.bank==1&&again.settings.minutes==30&&again.settings.stack==STACK_ADAPTIVE);
    b.data["lstk_b"][3]^=1; // newest bank damaged: older valid bank wins
    StackStore older;assert(older.load(b)&&older.bank==0&&older.settings.minutes==10);
    b.data["lstk_a"][3]^=1; // both damaged: wire v1 and visible corruption
    StackStore broken;assert(!broken.load(b)&&broken.corrupt&&broken.settings.stack==STACK_V1);
    Store w;StackStore liar;w.lie=true;assert(!liar.save(w,s)&&liar.generation==0); // failed readback
    StackStore wrap;Store x;wrap.generation=0xffffffffu;assert(wrap.save(x,s)&&wrap.generation==1);
    StackSettings invalid;invalid.minutes=5;assert(!st.save(b,invalid));
  }
  // ---- credential ----------------------------------------------------------
  {
    Credential c;
    assert(parse(csv(CLIENT_DEVICE,CLIENT_V7),c)==nullptr);
    assert(c.network==1&&c.gateway==1&&c.node==3&&c.clients==4);
    assert(!memcmp(c.device,bytes(CLIENT_DEVICE).data(),CONFIG_BLOB_SIZE));
    assert(!memcmp(c.record,bytes(CLIENT_V7).data(),CLIENT_RECORD_SIZE));
    const uint32_t tag=c.tag,identity=c.identity;assert(tag&&identity&&tag!=identity);
    Credential crlf;assert(parse(csv(CLIENT_DEVICE,CLIENT_V7,"\r\n"),crlf)==nullptr&&crlf.identity==identity);
    assert(parse(csv(CLIENT_DEVICE,CLIENT_V7,"\n",false),crlf)==nullptr);
    std::string upper=CLIENT_V7;std::transform(upper.begin(),upper.end(),upper.begin(),::toupper);
    assert(parse(csv(CLIENT_DEVICE,upper),crlf)==nullptr);
    // Only the framing layer is tested here. The upstream validator checks
    // the site and AL08 digest before a save and again at startup.
    {
      auto profile=bytes(CLIENT_DEVICE),bound=bytes(CLIENT_V7);
      profile.resize(PROFILE_SIZE);profile[4]=3;profile[14]=32;
      lora::put32(profile.data()+32,fnv1a(profile.data(),32));
      bound.resize(BOUND_SIZE);bound[3]='8';
      Credential next;
      assert(!parse(csv(hex(profile),hex(bound)),next)&&next.identity==identity);
      assert(!memcmp(next.record,bound.data(),BOUND_SIZE));
      assert(parse(csv(hex(profile),CLIENT_V7),next));
      assert(parse(csv(CLIENT_DEVICE,hex(bound)),next));
      bound.pop_back();
      assert(parse(csv(hex(profile),hex(bound)),next));
      profile[6]=1;
      assert(std::string(parse(csv(hex(profile),hex(bound)),next))=="gateway_credential_refused");
    }
    // Gateway files are refused by role, even when larger than the CSV limit.
    std::string big=csv(GATEWAY_DEVICE,std::string(4216,'4'));
    assert(big.size()>MAX_CREDENTIAL_CSV&&std::string(parse(big,c))=="gateway_credential_refused");
    std::vector<uint8_t> gwRecord=bytes(CLIENT_V7);gwRecord[4]=1;
    assert(std::string(parse(csv(CLIENT_DEVICE,hex(gwRecord)),c))=="gateway_credential_refused");
    // Format errors.
    assert(std::string(parse("",c))=="credential_empty");
    assert(std::string(parse(csv(CLIENT_DEVICE,CLIENT_V7)+"\n",c))=="credential_format");
    assert(std::string(parse(csv(CLIENT_DEVICE,CLIENT_V7)+"x\n",c))=="credential_format");
    assert(std::string(parse(" "+csv(CLIENT_DEVICE,CLIENT_V7),c))=="credential_format");
    assert(std::string(parse(csv(CLIENT_DEVICE,std::string(CLIENT_V7)+"0"),c))=="credential_format");
    assert(std::string(parse(csv(CLIENT_DEVICE,std::string(CLIENT_V7)+"00"),c))=="credential_format");
    assert(std::string(parse(csv(std::string(CLIENT_DEVICE).substr(2),CLIENT_V7),c))=="credential_format");
    std::string badHex=CLIENT_V7;badHex[40]='g';assert(std::string(parse(csv(CLIENT_DEVICE,badHex),c))=="credential_format");
    std::string quoted=csv(CLIENT_DEVICE,CLIENT_V7);quoted.replace(quoted.find("alora_sec"),9,"\"alora_sec\"");
    assert(std::string(parse(quoted,c))=="credential_format");
    std::string oversized=csv(CLIENT_DEVICE,CLIENT_V7);oversized+=std::string(MAX_CREDENTIAL_CSV,'\n');
    assert(std::string(parse(oversized,c))=="credential_too_large");
    // Field-level validation against the upstream rules.
    const std::vector<uint8_t> dev=bytes(CLIENT_DEVICE),rec=bytes(CLIENT_V7);
    {std::vector<uint8_t> d=dev;d[20]^=1;assert(std::string(parse(csv(hex(d),CLIENT_V7),c))=="credential_device_corrupt");}
    {std::vector<uint8_t> d=dev;d[6]=3;assert(std::string(parse(csv(resealDevice(d),CLIENT_V7),c))=="invalid_role");}
    {std::vector<uint8_t> d=dev;d[4]=2;assert(std::string(parse(csv(resealDevice(d),CLIENT_V7),c))=="unsupported_schema");}
    {std::vector<uint8_t> d=dev;lora::put16(d.data()+8,0);assert(std::string(parse(csv(resealDevice(d),CLIENT_V7),c))=="invalid_network_id");}
    {std::vector<uint8_t> d=dev;lora::put16(d.data()+10,1);assert(std::string(parse(csv(resealDevice(d),CLIENT_V7),c))=="client_id_conflict");}
    {std::vector<uint8_t> d=dev;lora::put32(d.data()+16,999);assert(std::string(parse(csv(resealDevice(d),CLIENT_V7),c))=="invalid_hello_interval");}
    {std::vector<uint8_t> r=rec;r[0]='X';assert(std::string(parse(csv(CLIENT_DEVICE,hex(r)),c))=="security_invalid_record");}
    {std::vector<uint8_t> r=rec;lora::put16(r.data()+9,4);assert(std::string(parse(csv(CLIENT_DEVICE,hex(r)),c))=="security_invalid_record");}
    {std::vector<uint8_t> r=rec;lora::put16(r.data()+5,2);assert(std::string(parse(csv(CLIENT_DEVICE,hex(r)),c))=="security_invalid_record");}
    {std::vector<uint8_t> r=rec;r[11]=1;assert(std::string(parse(csv(CLIENT_DEVICE,hex(r)),c))=="security_invalid_registry");} // node 3 is position 1
    {std::vector<uint8_t> r=rec;r[11]=0;assert(std::string(parse(csv(CLIENT_DEVICE,hex(r)),c))=="security_invalid_registry");}
    {std::vector<uint8_t> r=rec;r[11]=129;assert(std::string(parse(csv(CLIENT_DEVICE,hex(r)),c))=="security_invalid_registry");}
    {std::vector<uint8_t> r=rec;std::fill(r.begin()+12,r.begin()+28,0);assert(std::string(parse(csv(CLIENT_DEVICE,hex(r)),c))=="security_invalid_record");}
    {std::vector<uint8_t> r=rec;r[RECORD_PREFIX]=0x02;assert(std::string(parse(csv(CLIENT_DEVICE,hex(r)),c))=="security_invalid_public_key");}
    {std::vector<uint8_t> r=rec;std::fill(r.end()-16,r.end(),0);assert(std::string(parse(csv(CLIENT_DEVICE,hex(r)),c))=="security_missing_key");}
    {std::vector<uint8_t> r=rec;r.pop_back();assert(std::string(parse(csv(CLIENT_DEVICE,hex(r)),c))=="security_invalid_length");}
    // A failed parse never overwrites the caller's credential.
    Credential keep;assert(parse(csv(CLIENT_DEVICE,CLIENT_V7),keep)==nullptr);
    std::vector<uint8_t> r=rec;r[11]=0;assert(parse(csv(CLIENT_DEVICE,hex(r)),keep)!=nullptr&&keep.identity==identity);
    // Registry arithmetic, upstream multiclient_protocol.h:156-164 (gateway 1 -> clients 2..129).
    assert(registeredClient(2,1,1)&&!registeredClient(3,1,1)&&registeredClient(129,1,128)&&!registeredClient(130,1,128));
    assert(!registeredClient(1,1,128)&&!registeredClient(0,1,128));
    assert(registeredClient(1,5,128)&&registeredClient(6,5,128)&&registryPosition(6,5)==4);
    // Identity binds network, gateway, node and generation.
    std::vector<uint8_t> g=rec;g[12]^=1;Credential other;assert(parse(csv(CLIENT_DEVICE,hex(g)),other)==nullptr&&other.identity!=identity&&other.tag!=tag);
  }
  {
    const auto record=bytes(CLIENT_V7);
    auto other=record;
    uint8_t floor[FLOOR_SIZE]={};
    bindSessionFloor(floor,record.data());
    lora::put32(floor+GENERATION_BYTES,47);
    assert(readSessionFloor(floor,LEGACY_FLOOR_SIZE,record.data())==47);
    assert(readSessionFloor(floor,sizeof(floor),record.data())==47);
    other[12]^=1; // fresh gateway provisioning
    assert(!readSessionFloor(floor,sizeof(floor),other.data()));
    assert(!readSessionFloor(floor,LEGACY_FLOOR_SIZE,other.data()));
    for(size_t offset:{5u,7u,9u}){ // same generation, different network, gateway or node
      other=record;
      other[offset]^=1;
      assert(!readSessionFloor(floor,sizeof(floor),other.data()));
    }
    assert(!readSessionFloor(floor,sizeof(floor)-1,record.data()));
  }
  // ---- cursor ---------------------------------------------------------------
  {
    const uint32_t day=uint32_t((1796145327UL+7*3600)/86400);
    Cursor c;c.stream=STREAM_POWER;c.index=9;c.day=day;c.sequence=5;c.identity=0x1234abcd;
    uint8_t p[CURSOR_SIZE];assert(encodeCursor(c,p));
    Cursor out;assert(decodeCursor(p,sizeof(p),STREAM_POWER,0x1234abcd,out)&&out.day==day&&out.index==9&&out.sequence==5);
    assert(!decodeCursor(p,sizeof(p),STREAM_GAS,0x1234abcd,out));     // other stream
    assert(!decodeCursor(p,sizeof(p),STREAM_POWER,0x1234abce,out));   // other credential
    assert(!decodeCursor(p,sizeof(p)-1,STREAM_POWER,0x1234abcd,out));
    for(size_t i=0;i<sizeof(p);++i){uint8_t q[CURSOR_SIZE];memcpy(q,p,sizeof(q));q[i]^=1;assert(!decodeCursor(q,sizeof(q),STREAM_POWER,0x1234abcd,out));}
    Cursor bad=c;bad.index=CAPTURE_COUNT;assert(!encodeCursor(bad,p));
    bad=c;bad.sequence=0;assert(!encodeCursor(bad,p));
    bad=c;bad.stream=2;assert(!encodeCursor(bad,p));
    Cursor gas;gas.stream=STREAM_GAS;gas.index=23;gas.day=CLOCK_MAX_UTC/86400;gas.sequence=1;
    assert(encodeCursor(gas,p)&&decodeCursor(p,sizeof(p),STREAM_GAS,0,out)&&out.index==23);
    gas.index=24;assert(!encodeCursor(gas,p));
    gas.index=0;gas.day=CLOCK_MIN_UTC/86400-1;assert(!encodeCursor(gas,p));
  }
  std::cout<<"PASS: Adaptive-LoRa stack banks, credential gate, session floor binding and LoRa cursor\n";
  return 0;
}
