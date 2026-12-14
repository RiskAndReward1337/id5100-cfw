/* Host test: link4 (link0.c -DLINK_DUPLEX -DLINK_MSG -DLINK_INPUT -DLINK_FAST)
 * against the XIAO side (link_rx.h, remote_in.h, link_speed.h) with simulated
 * SCI4 and DTC. Bytes only arrive when both sides use the same BRR.
 *   cc -std=c11 -fsanitize=address,undefined -DLINK_DUPLEX -DLINK_MSG -DLINK_INPUT -DLINK_FAST -DPARSER_MAX=128 test_fast.c */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define MODULE_HOST_TEST
#include "../../target/modules/aprsrx/afsk.h"
static uint8_t registers[0x90000] __attribute__((aligned(16)));
static uint32_t words[0x90000 / 4];
static struct afsk_frame fake_slots[AFSK_SLOTS];
#include "main/link_rx.h"
#include "main/remote_in.h"
#include "main/link_speed.h"

static struct parser parser;
static struct link_rx rx;
static struct rin xin;
static struct lspeed ls;
static unsigned polls, offers, dropped, deaf;
static uint32_t now_ms;
#define BRR_REG registers[0x88261]
void host_tx(uint8_t b) {
    if (BRR_REG != ls.brr) { dropped++; return; } /* framing garbage at the XIAO */
    unsigned len = feed(&parser, b);
    if (!len) return;
    lspeed_valid(&ls, now_ms);
    const uint8_t *ax;
    unsigned n;
    switch (link_rx_body(&rx, parser.data, len, &ax, &n)) {
    case LINK_EV_POLL: polls++; break;
    case LINK_EV_CAPS_OFFER: offers++; break;
    case LINK_EV_INPUT_RESULT: rin_result(&xin, rx.in_id, rx.in_result); break;
    }
}
#include "../../target/modules/link0/link0.c"

#define EVT (&registers[0x12046])
#define DTCST_ registers[0x8740c]
#define DTCVBR_ words[0x87404 / 4]
#define MSTPA_ words[0x80010 / 4]
static unsigned lose_next; /* drop the next activation, as the hardware did */
static void host_dtc_resume(void) { /* the TDRE edge of a hand-written byte */
    assert(registers[0x871e8] == 1 && (registers[0x8721d] & 1));
    for (unsigned i = 0; i < txrec.cra; i++) host_tx(registers[txrec.sar + i]);
    txrec.sar += txrec.cra;
    txrec.cra = 0;
}
static void host_dtc_kick(void) {
    /* What the DTC would do on each TXI4: the record and routing must be ours. */
    assert(registers[0x871e8] == 1 && (registers[0x8721d] & 1) && (DTCST_ & 1) && DTCVBR_ == 0x1d000u);
    assert(txrec.mra == 0x08 && txrec.mrb == 0 && txrec.dar == 0x88263u && txrec.cra >= 1);
    assert(txrec.sar == 0x1e449u);
    if (lose_next) { lose_next--; return; } /* TXI edge lost: nothing moves */
    for (unsigned i = 0; i < txrec.cra; i++) host_tx(registers[txrec.sar + i]);
    txrec.sar += txrec.cra;
    txrec.cra = 0;
}
static void ticks(unsigned n) {
    while (n--) {
        tick();
        now_ms = k.passes * 1000u / 1130u;
        if (lspeed_expired(&ls, now_ms)) parser.active = 0;
    }
}
static void inject(const uint8_t *w, unsigned n) { /* paced like bridge.c */
    ticks(35);
    for (unsigned j = 0; j < n; j++) {
        if (BRR_REG == ls.brr) { R(0x88265) = w[j]; SSR = 0xc4; tick(); SSR = 0x84; }
        ticks(3);
    }
}
/* Answer the next poll or offer as bridge.c does. 0 none, 1 reply, 2 input, 3 accept. */
static int answer(void) {
    unsigned p = polls, o = offers;
    for (unsigned i = 0; i < 4 * STATS_TICKS && polls == p && offers == o; i++) ticks(1);
    if (deaf || (polls == p && offers == o)) return 0;
    uint8_t w[MAX_WIRE];
    if (offers != o) {
        if (!lspeed_offer_ok(&ls, rx.caps_brr)) return 0;
        inject(w, link_caps_accept(w, &rx));
        lspeed_switch(&ls, now_ms);
        return 3;
    }
    if (rin_offerable(&xin, now_ms)) { inject(w, rin_offer(w, rx.challenge, &xin, now_ms)); return 2; }
    inject(w, link_reply(w, &rx, 1));
    return 1;
}
static int mirror_matches(void) { return !memcmp(rx.published, &registers[0xc94], LINK_BLOCK); }

int main(void) {
    words[0x80014 / 4] = 0xffff7f09;      /* SCI4 in module stop */
    MSTPA_ = 0x08000000u;                  /* DTC in module stop, as stock leaves it */
    registers[0x88264] = 0x84;
    lspeed_init(&ls);
    for (unsigned i = 0; i < LINK_BLOCK; i++) registers[0xc94 + i] = (uint8_t)(i * 7 + 3);

    /* Someone else (ACARS) owns the DTC: link4 never offers 153,600. */
    DTCST_ = 1; DTCVBR_ = 0x1c000u;
    remote_grant = 1800u * 1130u;
    for (int i = 0; i < 6; i++) assert(answer() == 1);
    assert(!offers && !fast.on && BRR_REG == LINK_BRR_SLOW && DTCVBR_ == 0x1c000u);
    DTCST_ = 0; DTCVBR_ = 0;

    /* Step-up: offered after an answered poll, accepted, both sides switch. */
    int r = 0;
    for (int i = 0; i < 6 && r != 3; i++) r = answer();
    assert(r == 3 && offers == 1);
    for (unsigned i = 0; i < 300 && !fast.on; i++) ticks(1);   /* after the 9600 frame in flight */
    assert(fast.on && fast.switches == 1 && BRR_REG == LINK_BRR_FAST && ls.brr == LINK_BRR_FAST);
    assert((DTCST_ & 1) && DTCVBR_ == 0x1d000u && !(MSTPA_ & 0x08000000u));

    /* At 153,600 the whole screen goes out through the DTC and converges. */
    unsigned kicks0 = fast.kicks, bad0 = rx.bad;
    for (int i = 0; i < 40; i++) assert(answer() == 1);
    assert(fast.kicks > kicks0 + 23 && rx.bad == bad0 && mirror_matches() && rx.complete);
    registers[0xc94 + 0x123] ^= 0x55;     /* one byte changes on the head */
    for (int i = 0; i < 3; i++) assert(answer() == 1);
    assert(mirror_matches());

    /* A lost activation is nudged back to life instead of dropping to 9600. */
    unsigned nudges0 = fast.nudges, fb0 = fast.fallbacks;
    lose_next = 3;
    registers[0xc94 + 0x200] ^= 0x33;
    for (int i = 0; i < 4; i++) assert(answer() == 1);
    assert(fast.on && fast.fallbacks == fb0 && fast.nudges == nudges0 + 3 && mirror_matches());
    assert(!(registers[0x8721d] & 1) && !registers[0x871e8]);   /* routing off between frames */

    /* Remote input still lands at 153,600 (the XIAO still paces bytes). */
    uint16_t id = rin_tap(&xin, 25, 118, now_ms);
    assert(rin_decoded(&xin, id, 0x03, 0x12, now_ms));
    assert(answer() == 2); ticks(5);
    assert(EVT[0] == 0x03 && EVT[1] == 0x12);
    ticks(600);
    assert(EVT[0] == 0 && xin.last_result == LINK_IN_APPLIED);

    /* XIAO reboots at 9600: MAIN hears no answers and falls back on its own. */
    lspeed_init(&ls); parser.active = 0;
    unsigned fb = fast.fallbacks;
    for (unsigned i = 0; i < FAST_TIMEOUT + 2 * STATS_TICKS && fast.on; i++) ticks(1);
    assert(!fast.on && fast.fallbacks == fb + 1 && BRR_REG == LINK_BRR_SLOW);
    assert(!(DTCST_ & 1) && (MSTPA_ & 0x08000000u) && !registers[0x871e8] && !(registers[0x8721d] & 1));
    for (int i = 0; i < 20; i++) assert(answer() == 1);   /* working at 9600, and no re-offer yet */
    assert(offers == 1 && mirror_matches());
    /* After FAST_RETRY it offers again and steps up again. */
    r = 0;
    for (int i = 0; i < 1000 && r != 3; i++) r = answer();
    assert(r == 3 && offers == 2);
    for (unsigned i = 0; i < 300 && !fast.on; i++) ticks(1);
    assert(fast.on && fast.switches == 2);

    /* MAIN goes quiet (remote expires, link idles off): the DTC is released and
     * the XIAO drops back to 9600 by itself. */
    rin.on = 1; rin.until = k.passes + 10;
    ticks(IDLE_OFF + 4 * STATS_TICKS);
    assert(!k.on && !fast.on && !(DTCST_ & 1) && (MSTPA_ & 0x08000000u));
    assert(!registers[0x871e8] && !(registers[0x8721d] & 1) && !(SCR & 0x80));
    assert(ls.brr == LINK_BRR_SLOW && ls.fallbacks == 1);

    printf("link4 passed: %u switches, %u fallbacks, %u DTC frames, %u bytes dropped across baud changes, %u bad\n",
           (unsigned)fast.switches, (unsigned)fast.fallbacks, (unsigned)fast.kicks, dropped, (unsigned)rx.bad);
    return 0;
}
