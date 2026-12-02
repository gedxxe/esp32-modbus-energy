// SPDX-License-Identifier: GPL-3.0-only
#include <assert.h>
#include <stdio.h>
#include "clock_source.h"
#include "rtc_bus_policy.h"

using namespace fort;

int main() {
  RtcBusPolicy bus;
  uint32_t now = 1000;
  const uint32_t delays[] = {5000, 10000, 20000, 40000, 80000, 160000, 300000, 300000};
  assert(bus.probeDue(now) && bus.probes == 0);
  for (uint8_t i = 0; i < sizeof(delays) / sizeof(delays[0]); ++i) {
    assert(bus.record(now, RtcBusOutcome::Nack) == (i == 0));
    assert(bus.lastOutcome == RtcBusOutcome::Nack);
    assert(bus.consecutiveFailures == i + 1U && bus.probes == i + 1U);
    assert(bus.nextProbeInMs(now) == delays[i]);
    assert(!bus.probeDue(now + delays[i] - 1));
    now += delays[i];
    assert(bus.probeDue(now) && bus.probeDue(now + 1));
  }
  assert(bus.record(now, RtcBusOutcome::ReadFailed));
  assert(bus.nextProbeInMs(now) == 300000);
  now = bus.nextProbeMs;
  assert(!bus.record(now, RtcBusOutcome::ReadFailed));
  now = bus.nextProbeMs;
  assert(bus.record(now, RtcBusOutcome::Ok));
  assert(bus.consecutiveFailures == 0 && bus.probeDue(now));
  assert(!bus.record(now + 1, RtcBusOutcome::Ok));
  assert(bus.probes == 12);

  RtcBusPolicy afterBoot;
  now = 0xfffff000;
  assert(afterBoot.record(now, RtcBusOutcome::BusUnavailable));
  assert(afterBoot.nextProbeMs == 904);
  assert(afterBoot.nextProbeInMs(now) == 5000);
  assert(afterBoot.nextProbeInMs(0) == 904);
  assert(!afterBoot.probeDue(903) && afterBoot.probeDue(904));
  assert(!afterBoot.record(904, RtcBusOutcome::BusUnavailable));
  assert(afterBoot.nextProbeMs == 10904 && afterBoot.nextProbeInMs(904) == 10000);
  assert(afterBoot.record(10904, RtcBusOutcome::Ok));
  assert(afterBoot.record(10905, RtcBusOutcome::Nack));
  assert(afterBoot.nextProbeInMs(10905) == 5000);
  for (unsigned i = 0; i < 300; ++i) {
    now = afterBoot.nextProbeMs;
    assert(!afterBoot.record(now, RtcBusOutcome::Nack));
  }
  assert(afterBoot.consecutiveFailures == 301 && afterBoot.nextProbeInMs(now) == 300000);

  NtpSync sync;
  uint32_t utc = 0;
  const uint32_t offset = 7 * 3600;
  assert(selectClock(false, sync.read(1000, offset, 0, utc)) == ClockSource::NONE);
  sync.receivedMs = 1000;
  sync.utc = 1764648000;
  assert(selectClock(false, sync.read(2000, offset, 0, utc)) == ClockSource::NTP);
  assert(utc == sync.utc + 1);
  assert(!canRepairRtc(false, false, false, utc, offset, 0));
  assert(selectClock(false, sync.read(1000 + NTP_MAX_AGE_MS, offset, 0, utc)) == ClockSource::NONE);
  puts("PASS: RTC probe backoff, transitions, millis wrap, unavailable bus and NTP fallback");
}
