// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "heap_admission.h"

// The firmware's single Ledger behind a critical section, with bounded waits.
namespace fort { namespace heap {

struct Counters {
    uint32_t tlsLowHeap = 0, tlsBusy = 0, tlsRescue = 0; // attempts not started, and rescue sessions
    uint32_t webLowHeap = 0, webBusy = 0;
    Footprint tls, web;
};

Room room();    // all internal RAM that malloc can return
Room mainRam(); // without the separate DRAM and RTC areas

// HTTPS worker. False: nothing was started and nothing must be ended.
bool enterTls(bool privateCa);
bool rescueMode(bool privateCa); // HTTPS worker: only rare sessions with the smaller reserve start
void leaveTls();
// HTTP task. Each wait step feeds the caller through `pump`.
bool enterWeb(void (*pump)());
void leaveWeb(); // harmless when no page was admitted
void setScanning(bool running);
void setPeap(bool active); // no page during a session
bool tlsActive();
// Least free heap during one operation. The SDK has a single monitor, so only
// one operation is observed at a time; begin returns false for a second one.
// The SDK adds the lowest value of each heap area, and the areas reach theirs at
// different times. `all` is therefore a lower bound; `main` is one area group.
struct Minimum { uint32_t all, main; };
bool beginMinimum();
Minimum endMinimum();
void noteWebMinimum(Minimum minimum); // HTTP task, before leaveWeb()
uint32_t lifetimeMinimum(); // stays correct while an operation is observed
uint32_t lifetimeMainMinimum();
Counters counters();
// One serial line per start stage: free heap and the bytes used since the
// previous stage. Stages on both cores share one sequence.
void bootStage(const char *stage);

}} // namespace fort::heap
