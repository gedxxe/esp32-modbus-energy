// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "network_settings.h"

namespace fort {
struct PeerCertificate {
  uint8_t hash[32]={};
  char commonName[64]={},issuer[128]={};

  bool present()const{
    for(uint8_t byte:hash)if(byte)return true;
    return false;
  }
};
inline bool samePeer(const PeerCertificate &a,const PeerCertificate &b){
  return memcmp(a.hash,b.hash,sizeof(a.hash))==0;
}
struct PeerObservation {
  PeerCertificate accepted{},changed{};
};
// Only the stored fingerprint reaches inner authentication. The first other leaf of an
// attempt, also when nothing is stored yet, is kept for the approval by an operator.
inline bool verifyPeerPin(const PeerCertificate &saved,const PeerCertificate &candidate,
                          PeerObservation &observed){
  if(!candidate.present()||observed.changed.present())return false;
  if(!samePeer(saved,candidate)){
    observed.changed=candidate;
    return false;
  }
  observed.accepted=candidate;
  return true;
}

// A false access point or a second server can answer once. Its refused certificate never got the
// login, so another attempt cannot lock the account. An attempt in which the stored certificate
// was accepted may have cost a login: it stays paused. An open question is not interrupted.
constexpr uint32_t PEER_RETRY_MS=300000;
inline bool peerRetryDue(const PeerObservation &observed,bool questionOpen,uint32_t now,uint32_t failedAt){
  return observed.changed.present()&&!observed.accepted.present()&&!questionOpen&&
         uint32_t(now-failedAt)>=PEER_RETRY_MS;
}

struct PeerStorage {
  PeerCertificate certificate{};
  bool healthy=true;
};
inline bool peerSaveAllowed(const PeerStorage &saved,const PeerCertificate &previous,
                            const PeerCertificate &candidate){
  return saved.healthy&&candidate.present()&&samePeer(saved.certificate,previous)&&
         !samePeer(previous,candidate);
}
constexpr size_t PEER_RECORD_SIZE=4+33+32+64+128+2;
inline void encodePeer(const char *ssid,const PeerCertificate &peer,uint8_t *bytes){
  memset(bytes,0,PEER_RECORD_SIZE);
  bytes[0]='F';bytes[1]='P';bytes[2]=1;
  memcpy(bytes+4,ssid,networkLength(ssid,33));memcpy(bytes+37,peer.hash,sizeof(peer.hash));
  memcpy(bytes+69,peer.commonName,networkLength(peer.commonName,sizeof(peer.commonName)));
  memcpy(bytes+133,peer.issuer,networkLength(peer.issuer,sizeof(peer.issuer)));
  const uint16_t crc=networkCRC(bytes,PEER_RECORD_SIZE-2);
  bytes[PEER_RECORD_SIZE-2]=uint8_t(crc);bytes[PEER_RECORD_SIZE-1]=uint8_t(crc>>8);
}
inline bool decodePeer(const uint8_t *bytes,size_t size,const char *ssid,PeerCertificate &out){
  if(size!=PEER_RECORD_SIZE||memcmp(bytes,"FP\1\0",4)||
     networkCRC(bytes,size-2)!=(uint16_t(bytes[size-2])|(uint16_t(bytes[size-1])<<8)))return false;
  const char *recordSSID=reinterpret_cast<const char *>(bytes+4);
  if(!networkText(recordSSID,33)||strcmp(recordSSID,ssid))return false;
  PeerCertificate peer;
  memcpy(peer.hash,bytes+37,sizeof(peer.hash));memcpy(peer.commonName,bytes+69,sizeof(peer.commonName));
  memcpy(peer.issuer,bytes+133,sizeof(peer.issuer));
  if(!peer.present()||!networkText(peer.commonName,sizeof(peer.commonName),false)||
     !networkText(peer.issuer,sizeof(peer.issuer),false))return false;
  out=peer;
  return true;
}

// ESP-IDF adapter. The supplicant invokes the verifier before the PEAP
// tunnel exposes any inner credentials.
bool installEnterprisePeerVerifier(uint32_t attempt,const PeerCertificate &expected);
void resetEnterprisePeerVerifier();
PeerObservation enterprisePeerObservation(uint32_t attempt);
bool enterprisePeerStorageKey(const char *ssid,char (&key)[16]);
} // namespace fort
