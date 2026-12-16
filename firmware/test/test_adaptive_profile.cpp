// SPDX-License-Identifier: GPL-3.0-only
// C++17 host integration with pinned upstream codec and Mbed TLS.
#include "adaptive_lora_profile.h"
#include <cassert>
#include <cstring>

void profileGate(){
  using namespace adaptive_lora;
  using namespace fort::adaptive;
  DeviceConfig cfg;
  cfg.role=DeviceRole::CLIENT;
  cfg.workload=Workload::APPLICATION;
  // Synthetic attenuated fixture, matching upstream test/support/rf_test_site.h.
  cfg.site={regulatory::ProfileId::US_FCC_15_249,1,regulatory::kMinAntennaGainDdbi,
            regulatory::kMaxFeederLossDdb,false};
  Credential c;
  c.clients=1;
  auto encode=[&](){
    assert(encodeConfig(cfg,c.device,sizeof(c.device)));
    uint8_t digest[kNetworkProfileDigestBytes];
    assert(networkProfileDigest(cfg,digest));
    memcpy(c.record+CLIENT_RECORD_SIZE,digest,sizeof(digest));
  };
  encode();
  assert(!validateProfile(c));
  c.record[BOUND_SIZE-1]^=1;
  assert(!strcmp(validateProfile(c),"security_profile_mismatch"));
  cfg.payloadCeiling=31;
  encode();
  assert(!strcmp(validateProfile(c),"station_profile_mismatch"));
  cfg.payloadCeiling=32;
  cfg.workload=Workload::SYNTHETIC;
  encode();
  assert(validateProfile(c));
  cfg.workload=Workload::APPLICATION;
  cfg.role=DeviceRole::GATEWAY;
  cfg.nodeId=cfg.gatewayId;
  encode();
  assert(!strcmp(validateProfile(c),"station_profile_mismatch"));
}

#include <Arduino.h>
#include <unity.h>
#include "../support/link_pair.h"

using namespace adaptive_lora;
using namespace adaptive_lora::multiclient;

struct Expected {
  uint8_t bytes[fort::lora_app::MAX_BYTES]{};
  size_t size=0;
  unsigned deliveries=0;
  static SinkResult receive(void *context,const PayloadDelivery &packet){
    auto &expected=*static_cast<Expected *>(context);
    if(packet.size!=expected.size||memcmp(packet.bytes,expected.bytes,expected.size))
      return SinkResult::REFUSED;
    ++expected.deliveries;
    return SinkResult::ACCEPTED;
  }
};

void exchange(SchedulerRule rule){
  Expected expected;
  fort::lora_app::Record reading{};
  reading.kind=fort::lora_app::POWER_TELEMETRY;
  reading.key=123;
  reading.sequence=5;
  reading.captured=1796145327;
  reading.energy=54321.125;
  expected.size=fort::lora_app::encode(reading,expected.bytes);
  TEST_ASSERT_EQUAL_UINT(25,expected.size);
  test::LinkPair network(1,Expected::receive,&expected,1,nullptr,rule);
  auto &port=*network.client().port;
  // Simulate a snapshot waiting for contact, then supersede it before Request.
  const uint8_t old[]={0x4d,1,2};
  TEST_ASSERT_TRUE(port.submit(old,sizeof(old))==SubmitResult::QUEUED);
  TEST_ASSERT_TRUE(port.replace(expected.bytes,expected.size));
  const auto deadline=network.now+5ULL*kAdaptivePeriodUs;
  while(network.now<deadline&&!port.committed())network.tick();
  TEST_ASSERT_TRUE(port.committed());
  TEST_ASSERT_FALSE(port.replace(old,sizeof(old)));
  network.runUntil(deadline);
  TEST_ASSERT_EQUAL_UINT(1,expected.deliveries);
  TEST_ASSERT_TRUE(port.result()==PayloadResult::ACCEPTED);
}
void fresh(){exchange(SchedulerRule::FRESHNESS);}
void rotation(){exchange(SchedulerRule::ROTATION);}
void setUp(){Serial.reset();host_clock::set(0);}
void tearDown(){}
int main(){
  UNITY_BEGIN();
  RUN_TEST(profileGate);
  RUN_TEST(fresh);
  RUN_TEST(rotation);
  return UNITY_END();
}
