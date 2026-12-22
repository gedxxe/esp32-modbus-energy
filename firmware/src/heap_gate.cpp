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
constexpr uint32_t INTERNAL = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
constexpr uint32_t STEP_MS = 20, TLS_WAIT_MS = 3000, WEB_WAIT_MS = 2500;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
Ledger ledger;       // guarded by mux
Counters totals;     // guarded by mux
Rescue rescue;       // HTTPS worker only
Room tlsBefore{0, 0}; // HTTPS worker only
bool tlsObserved = false; // HTTPS worker only
Room webBefore{0, 0}; // HTTP task only
uint32_t webMinimum = 0; // HTTP task only
constexpr uint32_t LOG_BELOW = 16384; // same threshold as [HeapReq]
std::atomic<bool> observing{false};
std::atomic<uint32_t> earlierMinimum{UINT32_MAX};
std::atomic<bool> scanning{false}, peap{false};
uint64_t nowMs() { return uint64_t(esp_timer_get_time() / 1000); }
Room read(uint32_t caps) {
    return {uint32_t(heap_caps_get_free_size(caps)), uint32_t(heap_caps_get_largest_free_block(caps))};
}
} // namespace

Room room() { return read(INTERNAL); }
Room mainRam() { return read(INTERNAL | MALLOC_CAP_RETENTION); }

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
    const uint32_t lowest = tlsObserved ? endMinimum() : 0;
    const Room now = room();
    portENTER_CRITICAL(&mux);
    ledger.endTls();
    totals.tls.add(tlsBefore, now, lowest);
    portEXIT_CRITICAL(&mux);
    if (lowest && lowest < LOG_BELOW)
        Serial.printf("[HeapTLS] before=%lu min=%lu after=%lu largest=%lu->%lu\n", (unsigned long)tlsBefore.free,
                      (unsigned long)lowest, (unsigned long)now.free, (unsigned long)tlsBefore.largest,
                      (unsigned long)now.largest);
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
    if (!held) { webMinimum = 0; return; }
    const Room now = room(); // after the request and its document were released
    portENTER_CRITICAL(&mux);
    ledger.endWeb();
    totals.web.add(webBefore, now, webMinimum);
    portEXIT_CRITICAL(&mux);
    webMinimum = 0;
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
    if (heap_caps_monitor_local_minimum_free_size_start() == ESP_OK) return true;
    observing.store(false);
    return false;
}
uint32_t endMinimum() {
    const uint32_t lowest = uint32_t(heap_caps_get_minimum_free_size(INTERNAL));
    heap_caps_monitor_local_minimum_free_size_stop();
    observing.store(false);
    return lowest;
}
void noteWebMinimum(uint32_t minimum) { webMinimum = minimum; }
uint32_t lifetimeMinimum() {
    const uint32_t current = uint32_t(heap_caps_get_minimum_free_size(INTERNAL)), earlier = earlierMinimum.load();
    return current < earlier ? current : earlier;
}
Counters counters() {
    portENTER_CRITICAL(&mux);
    const Counters copy = totals;
    portEXIT_CRITICAL(&mux);
    return copy;
}

}} // namespace fort::heap
