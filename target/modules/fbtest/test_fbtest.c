/* Host model of the fbtest tick: marker, link gating, frame order, end. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "fbtest.h"

uint8_t fbtest_ram[0x20000];
static uint8_t sent_frame[FB_BYTES];
static unsigned sends;

void fbtest_send(uint32_t offset, const uint8_t *src, uint32_t len)
{
    assert(!(fbtest_ram[0x1207a] & 0xf3) && !(fbtest_ram[0x12423] & 1));
    assert(offset >= FB_LINK && offset + len <= FB_LINK + FB_BYTES && len == FB_CHUNK);
    memcpy(sent_frame + offset - FB_LINK, src, len);
    fbtest_ram[0x1207a] |= 2;               /* stock sender: transfer in flight */
    ++sends;
}

int main(void)
{
    unsigned i, x;
    tick();                                 /* first pass: marker + dirty, no frame */
    assert(fbtest_ram[0xc94 + 0x43e] == 'F' && fbtest_ram[0xc94 + 0x43f] == 'B');
    assert((fbtest_ram[0x12423] & 1) && !sends);
    tick(); assert(!sends);                 /* stock's block update goes first */
    fbtest_ram[0x12423] = 0;
    for (i = 0; i < 16; ++i) {
        tick(); assert(sends == i + 1);
        tick(); assert(sends == i + 1);     /* busy: waits */
        fbtest_ram[0x1207a] = 0;            /* transfer done */
    }
    assert(fbtest.frames == 1 && fbtest.next == 0);
    for (x = 0; x < FB_BYTES; ++x) assert(sent_frame[x] == fbtest_byte(x / FB_W, x % FB_W, 0));
    assert(sent_frame[0] & 1 && sent_frame[FB_W - 1] & 1);   /* border corners */
    fbtest_ram[0x1207a] = 0x10;             /* a stock request pending: wait */
    tick(); assert(sends == 16);
    fbtest_ram[0x1207a] = 0;
    while (fbtest.passes < FB_RUN_PASSES - 1) { tick(); fbtest_ram[0x1207a] = 0; }
    tick();                                 /* run over: restore */
    assert(fbtest.state == FB_DONE && !fbtest_ram[0xc94 + 0x43e] && !fbtest_ram[0xc94 + 0x43f]);
    assert(fbtest_ram[0x12423] & 1);
    i = sends; tick(); assert(sends == i);
    printf("fbtest: marker, stock-first gating, one-page frames in order, %u frames streamed, restore passed\n",
           fbtest.frames);
    return 0;
}
