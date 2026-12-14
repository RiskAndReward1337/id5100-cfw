/* XIAO's single input slot, including retries across millisecond wrap. */
#include <assert.h>
#include <stdio.h>
#include "main/remote_in.h"

int main(void)
{
    struct rin r = {0};
    uint8_t seq[4] = {1, 2, 3, 4}, wire[MAX_WIRE];
    uint32_t start = UINT32_MAX - 500;
    uint16_t old = rin_tap(&r, 20, 30, start);
    uint16_t id = rin_tap(&r, 31, 42, start);
    assert(!rin_decoded(&r, old, 3, 1, start));
    assert(!rin_offerable(&r, start));
    assert(rin_decoded(&r, id, 3, 2, start));
    assert(rin_offerable(&r, start));
    assert(rin_offer(wire, seq, &r, start));
    assert(!rin_offerable(&r, start + RIN_REOFFER_MS - 1));
    assert(rin_offerable(&r, start + RIN_REOFFER_MS));
    seq[3]++;
    assert(rin_offer(wire, seq, &r, start + RIN_REOFFER_MS));
    assert(r.id == id);
    rin_result(&r, old, LINK_IN_APPLIED);
    assert(r.state == RIN_OFFERED && r.id == id);
    assert(!rin_offerable(&r, start + RIN_TTL_MS));
    assert(r.state == RIN_EMPTY && r.expired == 1);
    old = id;
    id = rin_key(&r, 1, 4000);
    assert(rin_offer(wire, seq, &r, 4000));
    rin_result(&r, old, LINK_IN_BUSY);
    assert(r.state == RIN_OFFERED && r.id == id);
    rin_result(&r, id, LINK_IN_BUSY);
    assert(r.state == RIN_EMPTY && !rin_offerable(&r, 5500));
    r.id = UINT16_MAX;
    assert(rin_tap(&r, 0, 0, 6000) == 1);
    assert(!rin_decoded(&r, 1, 3, 2, 6000 + RIN_TTL_MS));
    assert(r.state == RIN_EMPTY && r.expired == 2);
    puts("remote slot: supersession, retry, stale results, expiry and wrap passed");
}
