// SPDX-License-Identifier: GPL-3.0-only
#pragma once

namespace fort {
// True for an IPv4 address with an optional port, the only way the dashboard is
// opened. A website can let its own name point to the station (DNS rebinding);
// the browser then sends that name, so a name must not reach the token or a command.
inline bool hostIsAddress(const char *host){
  if(!host)return false;
  const auto number=[&host](unsigned digits,unsigned long limit,unsigned long &value){
    const char *start=host;
    for(value=0;*host>='0'&&*host<='9';++host)
      if(unsigned(host-start)>=digits||(value=value*10+unsigned(*host-'0'))>limit)return false;
    return host!=start&&(*start!='0'||host-start==1);
  };
  unsigned long value=0;
  for(unsigned part=0;part<4;++part){
    if(part&&*host++!='.')return false;
    if(!number(3,255,value))return false;
  }
  if(!*host)return true;
  return *host++==':'&&number(5,65535,value)&&value&&!*host;
}
} // namespace fort
