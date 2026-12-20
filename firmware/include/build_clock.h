// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>

// PEAP checks the RADIUS certificate dates before the station has a network,
// and SNTP needs that network. Without a readable DS3231 the TLS clock is
// raised to this build-date floor for the supplicant only. The floor never
// feeds records: recording time still comes from the DS3231 or SNTP.
namespace fort {
constexpr int buildMonth(const char *d){
  return d[0]=='J'?(d[1]=='a'?1:d[2]=='n'?6:7):d[0]=='F'?2:d[0]=='M'?(d[2]=='r'?3:5):
         d[0]=='A'?(d[1]=='p'?4:8):d[0]=='S'?9:d[0]=='O'?10:d[0]=='N'?11:12;
}
constexpr int64_t civilDays(int y,int m,int d){ // days since 1970-01-01
  y-=m<=2;
  const int era=(y>=0?y:y-399)/400;
  const int yoe=y-era*400;
  const int doy=(153*(m+(m>2?-3:9))+2)/5+d-1;
  return int64_t(era)*146097+yoe*365+yoe/4-yoe/100+doy-719468;
}
constexpr int buildDigit(char c){return c==' '?0:c-'0';}
// __DATE__ is "Mmm dd yyyy" in build-machine local time. One day of margin
// keeps the floor earlier than the real UTC time.
constexpr uint32_t buildDateFloor(const char *d){
  return uint32_t((civilDays(buildDigit(d[7])*1000+buildDigit(d[8])*100+buildDigit(d[9])*10+buildDigit(d[10]),
                             buildMonth(d),buildDigit(d[4])*10+buildDigit(d[5]))-1)*86400);
}
static_assert(civilDays(1970,1,1)==0&&civilDays(2000,3,1)==11017&&civilDays(2026,12,20)==20807,"civil day count");
static_assert(buildMonth("Jan")==1&&buildMonth("Jun")==6&&buildMonth("Jul")==7&&buildMonth("Mar")==3&&
              buildMonth("May")==5&&buildMonth("Apr")==4&&buildMonth("Aug")==8&&buildMonth("Dec")==12,"build month");
static_assert(buildDateFloor("Dec 20 2026")==20806u*86400u&&buildDateFloor("Mar  1 2000")==11016u*86400u,"build floor");
constexpr uint32_t BUILD_DATE_FLOOR_UTC=buildDateFloor(__DATE__);
} // namespace fort
