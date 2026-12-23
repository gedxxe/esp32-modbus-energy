// SPDX-License-Identifier: GPL-3.0-only
#include "heap_gate.h"
#include <Arduino.h>
#include <atomic>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace fort { namespace heap {
namespace {
constexpr uint32_t INTERNAL = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT, MAIN = INTERNAL | MALLOC_CAP_RETENTION;
constexpr uint32_t STEP_MS = 20, TLS_WAIT_MS = 3000, WEB_WAIT_MS = 2500;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
Ledger ledger;       // guarded by mux
Counters totals;     // guarded by mux
Rescue rescue;       // HTTPS worker only
Room tlsBefore{0, 0}; // HTTPS worker only
bool tlsObserved = false; // HTTPS worker only
Room webBefore{0, 0}; // HTTP task only
Minimum webMinimum{0, 0}; // HTTP task only
constexpr uint32_t LOG_BELOW = 16384; // same threshold as [HeapReq]
std::atomic<bool> observing{false};
std::atomic<uint32_t> earlierMinimum{UINT32_MAX}, earlierMain{UINT32_MAX};
std::atomic<bool> scanning{false}, peap{false};
uint32_t minimumOf(uint32_t caps, const std::atomic<uint32_t> &saved) {
    const uint32_t current = uint32_t(heap_caps_get_minimum_free_size(caps)), earlier = saved.load();
    return current < earlier ? current : earlier;
}
uint64_t nowMs() { return uint64_t(esp_timer_get_time() / 1000); }
Room read(uint32_t caps) {
    return {uint32_t(heap_caps_get_free_size(caps)), uint32_t(heap_caps_get_largest_free_block(caps))};
}
} // namespace

Room room() { return read(INTERNAL); }
Room mainRam() { return read(MAIN); }

bool enterTls(bool privateCa) {
    const bool rescuing = privateCa && rescue.due(nowMs());
    for (uint32_t waited = 0;; waited += STEP_MS) {
        const Room now = room();
        const bool scan = scanning.load(std::memory_order_relaxed);
        const bool expired = waited >= TLS_WAIT_MS;
        const bool smallReserve = rescuing && !tlsFits(now, privateCa);
        portENTER_CRITICAL(&mux);
        const Admission result = ledger.beginTls(now, privateCa, scan, smallReserve, peap.load(std::memory_order_relaxed));
        if (result == Admission::LowHeap) ++totals.tlsLowHeap;
        else if (result == Admission::Go && smallReserve) ++totals.tlsRescue;
        else if (result == Admission::Wait && expired) { ++totals.tlsBusy; ledger.cancelTls(); }
        portEXIT_CRITICAL(&mux);
        if (result == Admission::Go) {
            if (smallReserve) rescue.attempted(nowMs());
            else rescue.normal();
            tlsBefore = now;
            tlsObserved = beginMinimum();
            return true;
        }
        if (result == Admission::LowHeap) { rescue.refused(nowMs()); return false; }
        if (expired) return false;
        vTaskDelay(pdMS_TO_TICKS(STEP_MS));
    }
}
bool rescueMode(bool privateCa) {
    return privateCa && rescue.active(nowMs()) && !tlsFits(room(), privateCa);
}
void leaveTls() {
    const Minimum lowest = tlsObserved ? endMinimum() : Minimum{0, 0};
    const Room now = room();
    portENTER_CRITICAL(&mux);
    ledger.endTls();
    totals.tls.add(tlsBefore, now, lowest.all, lowest.main);
    portEXIT_CRITICAL(&mux);
    if (lowest.all && lowest.all < LOG_BELOW)
        Serial.printf("[HeapTLS] before=%lu min=%lu main_min=%lu after=%lu largest=%lu->%lu\n",
                      (unsigned long)tlsBefore.free, (unsigned long)lowest.all, (unsigned long)lowest.main,
                      (unsigned long)now.free, (unsigned long)tlsBefore.largest,
                      (unsigned long)now.largest);
    static bool first = true;
    if (first) { first = false; bootStage("first HTTPS session"); }
}
bool enterWeb(void (*pump)()) {
    for (uint32_t waited = 0;; waited += STEP_MS) {
        const Room now = room();
        const bool expired = waited >= WEB_WAIT_MS;
        portENTER_CRITICAL(&mux);
        const bool held = ledger.webActive();
        const Admission result = ledger.beginWeb(now);
        if (result == Admission::LowHeap) ++totals.webLowHeap;
        else if (result == Admission::Wait && expired) { ++totals.webBusy; ledger.cancelWeb(); }
        portEXIT_CRITICAL(&mux);
        if (result == Admission::Go) {
            if (!held) webBefore = now;
            return true;
        }
        if (result == Admission::LowHeap || expired) return false;
        if (pump) pump();
        vTaskDelay(pdMS_TO_TICKS(STEP_MS));
    }
}
void leaveWeb() {
    portENTER_CRITICAL(&mux);
    const bool held = ledger.webActive();
    portEXIT_CRITICAL(&mux);
    if (!held) { webMinimum = Minimum{0, 0}; return; }
    const Room now = room(); // after the request and its document were released
    portENTER_CRITICAL(&mux);
    ledger.endWeb();
    totals.web.add(webBefore, now, webMinimum.all, webMinimum.main);
    portEXIT_CRITICAL(&mux);
    webMinimum = Minimum{0, 0};
}
void setScanning(bool running) { scanning.store(running, std::memory_order_relaxed); }
void setPeap(bool active) { peap.store(active, std::memory_order_relaxed); }
bool tlsActive() {
    portENTER_CRITICAL(&mux);
    const bool active = ledger.tlsActive();
    portEXIT_CRITICAL(&mux);
    return active;
}
bool beginMinimum() {
    if (observing.exchange(true)) return false;
    earlierMinimum.store(lifetimeMinimum());
    earlierMain.store(lifetimeMainMinimum());
    if (heap_caps_monitor_local_minimum_free_size_start() == ESP_OK) return true;
    observing.store(false);
    return false;
}
Minimum endMinimum() {
    const Minimum lowest{uint32_t(heap_caps_get_minimum_free_size(INTERNAL)),
                         uint32_t(heap_caps_get_minimum_free_size(MAIN))};
    heap_caps_monitor_local_minimum_free_size_stop();
    observing.store(false);
    return lowest;
}
void noteWebMinimum(Minimum minimum) { webMinimum = minimum; }
uint32_t lifetimeMinimum() { return minimumOf(INTERNAL, earlierMinimum); }
uint32_t lifetimeMainMinimum() { return minimumOf(MAIN, earlierMain); }
void bootStage(const char *stage) {
    static std::atomic<uint32_t> previous{0};
    const uint32_t now = room().free, before = previous.exchange(now);
    Serial.printf("[HeapBoot] %s free=%lu used=%ld\n", stage, (unsigned long)now, before ? long(before) - long(now) : 0L);
}
Counters counters() {
    portENTER_CRITICAL(&mux);
    const Counters copy = totals;
    portEXIT_CRITICAL(&mux);
    return copy;
}

}} // namespace fort::heap
