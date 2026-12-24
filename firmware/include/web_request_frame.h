// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
#include <cstring>

namespace fort {
struct WebRequestFrame {
  static constexpr size_t HEADER_LIMIT=2048;
  // Dashboard forms can percent-encode each byte of up to 6144 decoded bytes.
  static constexpr size_t BODY_LIMIT=3*6144+256;
  // Each argument costs WebServer an entry from operator new, which aborts without memory.
  // The largest form has 20 fields (authorizePost); entries here stay below 1.2 KB.
  static constexpr size_t ARGUMENT_LIMIT=32;
  size_t length=0;
  size_t scanned=0;
  size_t lineStart=0;
  size_t bodyLength=0;
  bool hasContentLength=false;

  static bool matches(const char *value,size_t size,const char *lower,bool prefix=false){
    const size_t n=std::strlen(lower);
    if(size<n||(!prefix&&size!=n))return false;
    for(size_t i=0;i<n;++i){
      const char c=value[i];
      if((c>='A'&&c<='Z'?c-'A'+'a':c)!=lower[i])return false;
    }
    return true;
  }

  // Counts '&' in the request line and in the body, as WebServer does.
  bool argumentsFit(const char *bytes) const {
    size_t count=1;
    for(const char *p=bytes;*p!='\r';++p)if(*p=='&')++count;
    for(size_t i=length-bodyLength;i<length;++i)if(bytes[i]=='&')++count;
    return count<=ARGUMENT_LIMIT;
  }

  // Inspect each complete CRLF line once. The SDK still parses methods, paths,
  // headers and arguments after the whole request is available.
  bool inspect(const char *bytes,size_t received){
    if(length)return received<length||argumentsFit(bytes);
    for(;scanned<received;++scanned){
      const char c=bytes[scanned];
      if(c=='\0'||(scanned&&bytes[scanned-1]=='\r'&&c!='\n'))return false;
      if(c!='\n')continue;
      if(scanned==lineStart||bytes[scanned-1]!='\r')return false;
      const char *line=bytes+lineStart;
      const size_t size=scanned-lineStart-1;
      if(lineStart&&size==0){
        length=scanned+1+bodyLength;
        return received<length||argumentsFit(bytes);
      }
      if(lineStart){
        const char *colon=static_cast<const char *>(std::memchr(line,':',size));
        if(!colon||colon==line)return false;
        size_t nameSize=size_t(colon-line);
        if(line[nameSize-1]==' '||line[nameSize-1]=='\t')return false;
        const char *value=colon+1;
        const char *end=line+size;
        while(value<end&&(*value==' '||*value=='\t'))++value;
        while(end>value&&(end[-1]==' '||end[-1]=='\t'))--end;
        if(matches(line,nameSize,"content-length")){
          if(hasContentLength||value==end)return false;
          hasContentLength=true;
          for(;value<end;++value){
            if(*value<'0'||*value>'9')return false;
            bodyLength=bodyLength*10+size_t(*value-'0');
            if(bodyLength>BODY_LIMIT)return false;
          }
        }else if(matches(line,nameSize,"transfer-encoding")||
                 (matches(line,nameSize,"content-type")&&
                  matches(value,size_t(end-value),"multipart/",true)))return false;
      }else if(!size)return false;
      lineStart=scanned+1;
    }
    return received<HEADER_LIMIT;
  }

  bool complete(size_t received) const {return length&&received>=length;}
};
}
