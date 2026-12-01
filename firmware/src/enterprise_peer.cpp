// SPDX-License-Identifier: GPL-3.0-only
#include <Arduino.h>
#include <esp_crt_bundle.h>
#include <esp_idf_version.h>
#include <mbedtls/oid.h>
#include <mbedtls/sha256.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <algorithm>
#include "enterprise_peer.h"

// This is the ESP-IDF 5.5.5 EAP-only bundle attachment slot from eap.c.
// The public EAP API enables the slot, but only accepts the SDK bundle.
// Keep the adapter pinned to the implementation that calls the slot with
// VERIFY_REQUIRED before the TLS handshake. HTTPS uses a separate API.
#if ESP_IDF_VERSION != ESP_IDF_VERSION_VAL(5,5,5)
#error "Re-audit the supplicant PEAP leaf-verifier hook for this ESP-IDF version"
#endif
extern "C" int (*esp_crt_bundle_attach_fn)(void *);

namespace fort {
namespace {
portMUX_TYPE peerMux=portMUX_INITIALIZER_UNLOCKED;
uint32_t peerAttempt=0;
PeerCertificate expectedPeer;
PeerObservation peerObserved;
mbedtls_x509_crt emptyTrustAnchor{};

void printSafe(char *text){
  for(;*text;++text){
    const unsigned char byte=*text;
    if(byte<32||byte>126)*text='?';
  }
}
bool describePeer(const mbedtls_x509_crt &crt,PeerCertificate &peer){
  if(!crt.raw.p||!crt.raw.len||mbedtls_sha256(crt.raw.p,crt.raw.len,peer.hash,0)!=0)return false;
  for(const mbedtls_x509_name *name=&crt.subject;name;name=name->next){
    if(MBEDTLS_OID_CMP(MBEDTLS_OID_AT_CN,&name->oid)!=0||!name->val.p)continue;
    const size_t count=std::min(name->val.len,sizeof(peer.commonName)-1);
    memcpy(peer.commonName,name->val.p,count);
    break;
  }
  mbedtls_x509_dn_gets(peer.issuer,sizeof(peer.issuer),&crt.issuer);
  peer.issuer[sizeof(peer.issuer)-1]=0;
  printSafe(peer.commonName);printSafe(peer.issuer);
  return peer.present();
}
int verifyLeaf(void *context,mbedtls_x509_crt *crt,int depth,uint32_t *flags){
  if(depth!=0){
    // Individually configured CAs are not trust anchors in leaf-pin mode.
    *flags=0;return 0;
  }
  PeerCertificate leaf;
  if(!describePeer(*crt,leaf))return MBEDTLS_ERR_X509_FATAL_ERROR;
  *flags&=~uint32_t(MBEDTLS_X509_BADCERT_NOT_TRUSTED);
  const uint32_t attempt=uint32_t(reinterpret_cast<uintptr_t>(context));
  portENTER_CRITICAL(&peerMux);
  const bool differentPin=expectedPeer.present()&&!samePeer(expectedPeer,leaf);
  // Preserve mismatch evidence even if the new leaf also has a date/name
  // error. An invalid leaf can never become the accepted first observation.
  const bool accepted=attempt&&peerAttempt==attempt&&
                      (differentPin||!*flags)&&verifyPeerPin(expectedPeer,leaf,peerObserved);
  portEXIT_CRITICAL(&peerMux);
  return accepted?0:MBEDTLS_ERR_X509_FATAL_ERROR;
}
int attachPeerVerifier(void *config){
  portENTER_CRITICAL(&peerMux);
  const uint32_t attempt=peerAttempt;
  portEXIT_CRITICAL(&peerMux);
  if(!config||!attempt)return ESP_ERR_INVALID_STATE;
  auto *conf=static_cast<mbedtls_ssl_config *>(config);
  // VERIFY_REQUIRED needs a non-null CA pointer. The empty anchor trusts no
  // certificate. Only the verifier below can accept the leaf's trust flag.
  mbedtls_ssl_conf_ca_chain(conf,&emptyTrustAnchor,nullptr);
  mbedtls_ssl_conf_verify(conf,verifyLeaf,reinterpret_cast<void *>(uintptr_t(attempt)));
#ifdef MBEDTLS_SSL_SESSION_TICKETS
  mbedtls_ssl_conf_session_tickets(conf,MBEDTLS_SSL_SESSION_TICKETS_DISABLED);
#endif
  return ESP_OK;
}
}
bool installEnterprisePeerVerifier(uint32_t attempt,const PeerCertificate &expected){
  if(!attempt||esp_crt_bundle_attach_fn!=esp_crt_bundle_attach)return false;
  portENTER_CRITICAL(&peerMux);
  peerAttempt=attempt;expectedPeer=expected;peerObserved={};
  portEXIT_CRITICAL(&peerMux);
  esp_crt_bundle_attach_fn=attachPeerVerifier;
  return true;
}
void resetEnterprisePeerVerifier(){
  if(esp_crt_bundle_attach_fn==attachPeerVerifier)esp_crt_bundle_attach_fn=nullptr;
  portENTER_CRITICAL(&peerMux);
  peerAttempt=0;expectedPeer={};peerObserved={};
  portEXIT_CRITICAL(&peerMux);
}
PeerObservation enterprisePeerObservation(uint32_t attempt){
  portENTER_CRITICAL(&peerMux);
  const PeerObservation result=attempt&&peerAttempt==attempt?peerObserved:PeerObservation{};
  portEXIT_CRITICAL(&peerMux);
  return result;
}
bool enterprisePeerStorageKey(const char *ssid,char (&key)[16]){
  uint8_t hash[32];
  const size_t size=networkLength(ssid,33);
  if(!size||size>32||mbedtls_sha256(reinterpret_cast<const uint8_t *>(ssid),size,hash,0)!=0)return false;
  constexpr char hex[]="0123456789abcdef";
  key[0]='w';key[1]='p';
  for(unsigned i=0;i<13;++i)key[2+i]=hex[(hash[i/2]>>(i%2?0:4))&15];
  key[15]=0;
  return true;
}
} // namespace fort
