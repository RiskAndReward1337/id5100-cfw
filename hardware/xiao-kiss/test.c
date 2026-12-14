#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define MODULE_HOST_TEST
#include "../../target/modules/aprsrx/afsk.h"
static uint8_t registers[0x90000];
static uint32_t words[0x90000 / 4];
static struct afsk_frame fake_slots[8];
#include "../../target/modules/kissrx/kissrx.c"

static unsigned decode(struct parser *p, uint8_t *src, unsigned len) {
    for (unsigned i = 0; i + 1 < len; i++)
        assert(!feed(p, src[i]));
    return feed(p, src[len - 1]);
}
int main(void) {
    uint8_t wire[MAX_WIRE], kiss[MAX_WIRE], data[MAX_AX];
    struct parser parser = {0};
    uint16_t crc = 0xffff;
    for (int i = 0; i < 9; i++)
        crc = update_crc(crc, "123456789"[i]);
    crc ^= 0xffff;
    assert(crc == 0x906e);
    for (unsigned i = 0; i < MAX_AX; i++)
        data[i] = (i % 2) ? END : ESC;
    for (unsigned len = 16; len <= MAX_AX; len++) {
        unsigned n = encode(wire, data, len, 0);
        assert(decode(&parser, wire, n) == len);
        assert(!memcmp(parser.data, data, len));
        assert(encode(kiss, parser.data, len, 1) == len * 2 + 3);
        assert(kiss[0] == END && !kiss[1] && kiss[2] == ESC && kiss[3] == 0xdd && kiss[4] == ESC &&
               kiss[5] == 0xdc && kiss[2 * len + 2] == END);
        wire[2] ^= 1;
        assert(!decode(&parser, wire, n));
    }
    assert(!encode(wire, data, 329, 0) && !encode(wire, data, 15, 0));
    for (int i = 0; i < 500; i++)
        assert(!feed(&parser, 42));
    assert(!feed(&parser, END));
    uint8_t bad[] = {END, ESC, 0, END};
    assert(!decode(&parser, bad, sizeof bad));
    struct stream q = {0};
    assert(!take(&q, 0x1f700, 1, fake_slots) && !q.base);
    assert(!take(&q, 0x1e800, 0xffffffff, fake_slots));
    fake_slots[7].len = 16;
    fake_slots[7].seq = 65535;
    assert(take(&q, 0x1e800, 0, fake_slots));
    assert(!take(&q, 0x1e800, 12, fake_slots) && q.lost == 5 && q.next == 5);
    assert(!take(&q, 0x1e800, 0, fake_slots) && q.next == 0);

    /* Simulate one burst across counter wrap, with transmitter backpressure. */
    L(0x1b700) = 0x41525831;
    R(0x1b705) = 1;
    L(0x1b724) = 0x1e800;
    L(0x1b728) = 0xffffffff;
    MSTP = STOP | 123;
    BRR = 88;
    tick();
    assert(!s.n);
    memcpy(fake_slots[7].data, data, 16);
    L(0x1b728) = 0;
    tick();
    assert(s.n && BRR == 159);
    tick();
    assert(!s.pos && SCR == 32);
    unsigned count = 0;
    while (s.pos < s.n) {
        SSR = 128;
        tick();
        wire[count++] = R(0x88263);
    }
    SSR = 4;
    tick();
    assert(decode(&parser, wire, count) == 16 && !memcmp(parser.data, data, 16));
    assert(!SCR && MSTP == (STOP | 123) && BRR == 88 && s.sent == 1);
    fake_slots[0].len = 16;
    L(0x1b728) = 1;
    SSR = 0;
    tick();
    for (int i = 0; i < 65; i++)
        tick();
    assert(!SCR && MSTP == (STOP | 123) && BRR == 88 && s.lost == 1);
    puts("PASS: framing, CRC, bounds, wrap, overrun, SCI4 burst and timeout");
}
