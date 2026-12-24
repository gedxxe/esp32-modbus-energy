// Compile and execute the actual standalone INO with the real ModbusMaster source.
#include <assert.h>
#include "../include/version.h"
#include <iostream>
#include <cstdlib>
#undef assert
#define assert(x) do { if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<"\n";std::exit(1);} } while(0)
#include <fstream>
#include <iterator>
#include "../../examples/FortSerialDebug/FortSerialDebug.ino"
std::vector<uint8_t> response(std::initializer_list<uint8_t> bytes){std::vector<uint8_t> out(bytes);uint16_t crc=fort::meterCRC(out.data(),out.size());out.push_back(uint8_t(crc));out.push_back(uint8_t(crc>>8));return out;}
void submit(const std::string &line){for(char c:line)Serial.input.push_back(c);Serial.input.push_back('\n');for(unsigned i=0;i<10000&&(Serial.available()||debug.busy());++i)loop();assert(!Serial.available()&&!debug.busy());for(unsigned i=0;i<80;++i)debug.drainSerial();}
int main(){
 setup();assert(debug.options.manualDirection&&debug.options.probeAddress==0x58&&debug.options.probeWords==2);
 Serial.output.clear();submit("help");
 assert(Serial.output.find("TX42->DI, RX40<-RO, DIR41->DE+/RE")!=std::string::npos);
 assert(!strcmp(fort::profiles::get(fort::profiles::ACREL_APM).terminals,"21 / A1 \u00B7 22 / B1"));
 submit("profile acrel-acr");assert(debug.options.profile==fort::profiles::ACREL_ACR&&debug.options.probeAddress==0x64&&debug.auditCount==7);
 assert(fort::profiles::get(fort::profiles::SCHNEIDER_PM5100).energy.address==2699);
 submit("profile schneider-pm5100");assert(debug.options.profile==fort::profiles::ACREL_ACR); // Archived D-only key is hidden.
 submit("profile schneider-pm5100-dr");assert(debug.options.profile==fort::profiles::SCHNEIDER_PM5100_DR&&debug.options.energyAddress==2703&&debug.options.probeAddress==2703&&debug.auditCount==7);
 submit("profile acrel-apm");assert(debug.options.profile==fort::profiles::ACREL_APM&&debug.options.energyAddress==3000&&debug.options.probeAddress==252&&debug.auditCount==7);
 submit("profile habuer");assert(debug.options.probeAddress==0x30&&debug.auditCount==4);
 submit("profile acrel-adl400");assert(debug.options.probeAddress==0&&debug.options.probeWords==2&&debug.options.energyAddress==0&&debug.options.profile==fort::profiles::ACREL_ADL400_VERIFIED);submit("profile fort");
 fortUART.replies.push_back(response({1,3,4,0,0,0xC3,0x17}));submit("intermediate");assert(debug.evidence.data==1&&fortUART.transmitted.back()[3]==0x58);
 assert(Serial.output.find("VALID_RESPONSE")!=std::string::npos);
 submit("timeout 150");submit("range 1 1");submit("scanmode current");submit("discoverplan 0000:1,0064:1");submit("discover");assert(debug.discovery.phase==fort::DISCOVERY_COMPLETE&&debug.discovery.tested==2);
 submit("timeout 60");submit("direction auto");assert(!debug.options.manualDirection);submit("direction manual");assert(debug.options.manualDirection);
 assert(debug.options.rx==40&&debug.options.tx==42&&debug.options.dir==41);
 for(const char *command:{"pins 10 11","pins 4 47","pins 48 40","pins 41 42","pins 40 5","pins 6 7"}){
   submit(command);assert(debug.options.rx==40&&debug.options.tx==42);
 }
 submit("pins 42 40");assert(debug.options.rx==42&&debug.options.tx==40);
 submit("pins 19 20");assert(debug.options.rx==19&&debug.options.tx==20);
 submit("reg FFFF 3");assert(debug.options.rx==19);
 submit("resume");assert(debug.options.rx==40&&debug.options.tx==42&&debug.options.dir==41);
 submit("probe 0080 1");submit("gap 20");submit("settle 120");assert(debug.options.probeAddress==0x80&&debug.options.gapMs==20&&debug.options.settleUs==120);
 submit("probe 0058 2");submit("stats clear");fortUART.replies.push_back(response({1,0x83,2}));submit("intermediate");assert(debug.evidence.exceptions==1&&debug.evidence.data==0);
 submit("decode off");submit("plan clear");submit("plan add 0080 1");fortUART.replies.push_back({});fortUART.replies.push_back(response({1,3,2,0x13,0x88}));submit("diagnose");assert(debug.evidence.data==1);
 submit("rxcheck");assert(debug.activeBaud==debug.current.baud);
 debug.submit("poll");loop();Serial.input={'x','\n'};loop();assert(!debug.polling&&!debug.consoleCount);
 const char *recipes[]={"01-passive-rx.txt","02-echo-or-no-reply.txt","03-serial-matrix.txt","04-register-exception.txt","05-raw-map-audit.txt","06-configured-kwh.txt","07-timeout-comparison.txt","08-word-order-comparison.txt"};
 std::string root=__FILE__;std::replace(root.begin(),root.end(),char(92),'/');root=root.substr(0,root.rfind("firmware/test/"));
 for(const char *name:recipes){std::ifstream file(root+"examples/FortSerialDebug/cases/"+name);assert(file);std::string line;while(std::getline(file,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();if(line.empty()||line[0]=='#')continue;submit(line);}}
 for(const auto &tx:fortUART.transmitted){assert(tx.size()==8&&tx[1]==3&&tx[0]>0&&tx[0]<=247);assert(fort::meterCRC(tx.data(),6)==(uint16_t(tx[6])|(uint16_t(tx[7])<<8)));}
 assert(Serial.output.find(std::string("Meter diagnostics ")+FIRMWARE_VERSION)!=std::string::npos);
 std::cout<<"PASS: actual standalone INO + real ModbusMaster; manual direction, runtime controls, exception safety, fallback plan, all eight recipes and FC03-only requests\n";
}
