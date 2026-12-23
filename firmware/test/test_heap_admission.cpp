// SPDX-License-Identifier: GPL-3.0-only
#include "heap_admission.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace fort::heap;

int main() {
    // The limits are sums of the inventory, not free-standing numbers.
    static_assert(PRIVATE_CA_FREE == PRIVATE_CA_SESSION + RESERVE, "derived");
    static_assert(PRIVATE_CA_BLOCK == 17396 && PRIVATE_CA_BLOCK > 16458, "takes one full record");
    static_assert(RESCUE_BLOCK == 5108 && WEB_BLOCK == 12276, "readings of 5,120 and 12,288-byte blocks");
    static_assert(WEB_FREE == 24576, "page free limit");
    static_assert(PUBLIC_CA_FREE == 53248 && PUBLIC_CA_BLOCK == 28672, "public path unchanged");
    static_assert(RESCUE_FREE > PRIVATE_CA_SESSION + 12 * 1024, "rescue keeps part of the reserve");

    // Admission edges for both trust modes.
    assert(tlsFits({PRIVATE_CA_FREE, PRIVATE_CA_BLOCK}, true));
    assert(!tlsFits({PRIVATE_CA_FREE - 1, 40000}, true));
    assert(!tlsFits({90000, PRIVATE_CA_BLOCK - 1}, true));
    assert(!tlsFits({40960, 40000}, true)); // the former private limit is not a normal admission
    assert(!tlsFits({PUBLIC_CA_FREE - 1, 40000}, false));
    assert(!tlsFits({90000, PUBLIC_CA_BLOCK - 1}, false));
    assert(tlsFits({PUBLIC_CA_FREE, PUBLIC_CA_BLOCK}, false));
    // The smaller reserve exists only for a private CA.
    assert(tlsFits({RESCUE_FREE, RESCUE_BLOCK}, true, true));
    assert(!tlsFits({RESCUE_FREE - 1, 40000}, true, true));
    assert(!tlsFits({RESCUE_FREE, 40000}, false, true));

    // Whatever is admitted normally, the private session leaves the reserve.
    for (uint32_t free = 0; free < 120000; free += 128)
        if (tlsFits({free, 32768}, true)) assert(free - PRIVATE_CA_SESSION >= RESERVE);

    const Room tight{55000, 30000};
    { // A tight heap serialises both ways.
        Ledger l;
        assert(l.beginTls(tight, true, false) == Admission::Go);
        assert(l.beginTls(tight, true, false) == Admission::Wait);
        assert(l.beginWeb({35000, 20000}) == Admission::Wait);
        l.endTls();
        // The waiting page has the next turn, then TLS.
        assert(l.beginTls(tight, true, false) == Admission::Wait);
        assert(l.beginWeb(tight) == Admission::Go);
        assert(l.beginTls({45000, 20000}, true, false) == Admission::Wait);
        l.endWeb();
        assert(l.beginWeb(tight) == Admission::Wait);
        assert(l.beginTls(tight, true, false) == Admission::Go);
        l.endTls();
        assert(l.beginWeb(tight) == Admission::Go);
    }
    { // A rescue session starts in a fragmented heap, but not below its free limit.
        assert(tlsFits({40960, 5108}, true, true) && !tlsFits({40960, 5107}, true, true));
        assert(!tlsFits({40959, 20000}, true, true));
        assert(!tlsFits({60000, 5108}, true) && !tlsFits({60000, 5108}, false, true));
    }
    { // Alternating demand over 100 rounds: neither side starves.
        for (bool tlsFirst : {false, true}) {
            Ledger l;
            unsigned tls = 0, web = 0;
            for (unsigned i = 0; i < 100; ++i) {
                Admission a = Admission::Wait, b = Admission::Wait;
                if (tlsFirst) a = l.beginTls(tight, true, false);
                b = l.beginWeb(tight);
                if (!tlsFirst) a = l.beginTls(tight, true, false);
                assert((a == Admission::Go) != (b == Admission::Go));
                if (a == Admission::Go) { ++tls; l.endTls(); }
                if (b == Admission::Go) { ++web; l.endWeb(); }
            }
            assert(tls >= 40 && web >= 40);
        }
    }
    { // PEAP: no page during a session, whatever the heap, and fair turns.
        const Room wide{200000, 100000};
        for (bool privateCa : {false, true}) {
            Ledger l;
            assert(l.beginTls(wide, privateCa, false, false, true) == Admission::Go);
            assert(l.beginWeb(wide) == Admission::Wait);
            l.endTls();
            assert(l.beginTls(wide, privateCa, false, false, true) == Admission::Wait);
            assert(l.beginWeb(wide) == Admission::Go);
            assert(l.beginTls(wide, privateCa, false, false, true) == Admission::Wait);
            l.endWeb();
            assert(l.beginTls(wide, privateCa, false, false, true) == Admission::Go);
        }
        Ledger l; // without PEAP the same heap serves both
        assert(l.beginTls(wide, true, false) == Admission::Go && l.beginWeb(wide) == Admission::Go);
    }
    { // A session that waits only for a scan leaves the pages free.
        Ledger l;
        assert(l.beginWeb(tight) == Admission::Go);
        assert(l.beginTls(tight, true, false) == Admission::Wait); // claims the next turn
        l.endWeb();
        for (unsigned i = 0; i < 10; ++i) {
            assert(l.beginTls(tight, true, true) == Admission::Wait);
            assert(l.beginWeb(tight) == Admission::Go);
            l.endWeb();
        }
        // After the scan the session waits for a page again and is next.
        assert(l.beginWeb(tight) == Admission::Go);
        assert(l.beginTls(tight, true, false) == Admission::Wait);
        l.endWeb();
        assert(l.beginWeb(tight) == Admission::Wait);
        assert(l.beginTls(tight, true, false) == Admission::Go);
    }
    { // A waiter that gives up releases the other side.
        Ledger l;
        assert(l.beginWeb(tight) == Admission::Go);
        assert(l.beginTls({45000, 20000}, true, false) == Admission::Wait);
        l.endWeb();
        l.cancelTls();
        assert(l.beginWeb(tight) == Admission::Go);
        l.endWeb();
        assert(l.beginTls(tight, true, false) == Admission::Go);
        assert(l.beginWeb(tight) == Admission::Wait);
        l.cancelWeb();
        l.endTls();
        assert(l.beginTls(tight, true, false) == Admission::Go);
    }
    { // Enough heap for both peaks: neither side waits.
        const uint32_t both = PRIVATE_CA_SESSION + WEB_PEAK + RESERVE;
        Ledger l;
        assert(l.beginTls({both, 40000}, true, false) == Admission::Go);
        assert(l.beginWeb({both - PRIVATE_CA_SESSION, 20000}) == Admission::Go);
        l.endTls();
        assert(l.beginTls({both, 40000}, true, false) == Admission::Go);
        l.endTls();
        l.endWeb();
        assert(l.beginTls({both - 1, 40000}, true, false) == Admission::Go);
        assert(l.beginWeb({60000, 40000}) == Admission::Wait);
    }
    { // Low heap is reported as such and never holds the ledger.
        Ledger l;
        assert(l.beginTls({30000, 9000}, true, false) == Admission::LowHeap);
        assert(!l.tlsActive());
        assert(l.beginWeb({30000, 9000}) == Admission::LowHeap);
        assert(!l.webActive());
        assert(l.beginWeb({30000, 13000}) == Admission::Go);
    }
    { // A page needs free heap as well as a block: its peak, a parse block and 4 KB.
        Ledger l;
        assert(l.beginWeb({24575, 20000}) == Admission::LowHeap);
        assert(!l.webActive());
        assert(l.beginWeb({24576, 20000}) == Admission::Go);
        l.endWeb();
        assert(l.beginWeb({24576, 12275}) == Admission::LowHeap);
    }
    { // A scan keeps TLS out and does not block pages for good.
        Ledger l;
        assert(l.beginTls({90000, 60000}, true, true) == Admission::Wait);
        l.cancelTls();
        assert(l.beginWeb({90000, 60000}) == Admission::Go);
        assert(l.beginTls({90000, 60000}, true, false) == Admission::Go);
    }
    { // A rescue session never shares the heap, whatever the reading says.
        Ledger l;
        assert(l.beginTls({90000, 60000}, true, true, true) == Admission::Wait);
        assert(l.beginWeb({90000, 60000}) == Admission::Go);
        assert(l.beginTls({90000, 60000}, true, false, true) == Admission::Wait);
        l.endWeb();
        assert(l.beginTls({RESCUE_FREE, 20000}, true, false, true) == Admission::Go);
        assert(l.beginWeb({90000, 60000}) == Admission::Wait);
    }
    { // Ten minutes of refusals, then one attempt per minute until a normal one.
        Rescue r;
        assert(!r.due(0) && !r.due(RESCUE_AFTER_MS * 5));
        r.refused(1000);
        r.refused(200000); // the first refusal counts
        assert(!r.due(1000 + RESCUE_AFTER_MS - 1) && r.due(1000 + RESCUE_AFTER_MS));
        r.attempted(700000);
        assert(!r.due(700000 + RESCUE_INTERVAL_MS - 1) && r.due(700000 + RESCUE_INTERVAL_MS));
        r.normal();
        assert(!r.due(9000000));
    }
    Footprint f;
    f.add({50000, 30000}, {49000, 29000}, 20000);
    assert(f.count == 1 && f.before.free == 50000 && f.after.largest == 29000 && f.least == 20000);
    f.add({50000, 30000}, {49000, 29000}, 0); // not observed
    assert(f.count == 2 && !f.lowest && f.least == 20000);
    f = Footprint{}; // main RAM may reach 0 while other areas are free
    f.add({50000, 30000}, {49000, 29000}, 0);
    f.add({50000, 30000}, {49000, 29000}, 20000, 0);
    f.add({50000, 30000}, {49000, 29000}, 21000, 2000);
    assert(f.least == 20000 && f.mainLowest == 2000 && f.mainLeast == 0);
    puts("heap admission: ok");
}
