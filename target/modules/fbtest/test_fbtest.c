/* Host model of the fbtest tick: marker, stock-first gating, and the head's
 * framebuffer (decoded like head_fb.S) equal to each frame as updates land. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "fbtest.h"

uint8_t fbtest_ram[0x20000];
static uint8_t head[FB_BYTES];
static unsigned sends, redraws;

void fbtest_send(uint32_t offset, const uint8_t *t, uint32_t len)
{
    unsigned i = 0, dst = offset - FBZ_LINK;
    assert(!(fbtest_ram[0x1207a] & 0xf3) && !(fbtest_ram[0x12423] & 1));
    assert(offset >= FBZ_LINK && offset < FBZ_LINK + FB_BYTES && len && len <= FBZ_FRAME);
    while (i < len) {
        unsigned tok = t[i++], n;
        assert(tok < 0xfd);
        if (tok < 0x80) { dst += tok + 1; continue; }
        assert(dst < FB_BYTES);
        if (tok < 0xc0) for (n = tok - 0x7f; n; --n) head[dst++] = t[i++];
        else { uint8_t v = t[i++]; for (n = tok - 0xbf; n; --n) head[dst++] = v; }
    }
    assert(dst <= FB_BYTES);
    if (dst == FB_BYTES) ++redraws;
    fbtest_ram[0x1207a] |= 2;               /* stock sender: transfer in flight */
    ++sends;
}

static void check_frame(unsigned k)
{
    unsigned x;
    for (x = 0; x < FB_BYTES; ++x) assert(head[x] == fbtest_byte(x / FB_W, x % FB_W, k));
}

int main(void)
{
    unsigned k, guard, first_wire, held;
    memset(head, 0x5a, sizeof head);        /* whatever stock left on the head */
    tick();
    assert(fbtest_ram[0xc94 + 0x43f] == 0xfb && (fbtest_ram[0x12423] & 1) && !sends);
    for (guard = 0; fbtest.updates == 0 && guard < 10000; ++guard) {
        tick();
        if (guard == 3) { assert(!sends && fbtest.wait_dirty); fbtest_ram[0x12423] = 0; }
        if (sends && guard % 2) fbtest_ram[0x1207a] = 0;   /* transfer completes later */
    }
    assert(fbtest.updates == 1 && redraws == 1 && fbtest.wait_dirty);
    first_wire = fbtest.wire;
    check_frame(1);
    fbtest_ram[0x1207a] = 2;                /* a transfer in flight: ready frames wait */
    held = sends;
    for (guard = 0; guard < 50; ++guard) tick();
    assert(sends == held && fbtest.wait_busy);
    fbtest_ram[0x1207a] = 0;
    for (k = 2; k < 40; ++k) {
        for (guard = 0; fbtest.updates < k && guard < 10000; ++guard) { tick(); fbtest_ram[0x1207a] = 0; }
        assert(redraws == k);
        check_frame(k);
    }
    printf("fbtest: marker, stock-first gating, head frame exact after each of %u updates, "
           "first %u wire bytes, then %u per rally update\n",
           fbtest.updates, first_wire, (fbtest.wire - first_wire) / (fbtest.updates - 1u));
    while (fbtest.state != FB_DONE && fbtest.passes < FB_RUN_PASSES + 5u) { tick(); fbtest_ram[0x1207a] = 0; }
    for (guard = 0; fbtest.state != FB_DONE && guard < 100000; ++guard) { tick(); fbtest_ram[0x1207a] = 0; }
    assert(fbtest.state == FB_DONE && !fbtest_ram[0xc94 + 0x43f] && (fbtest_ram[0x12423] & 1));
    k = sends; tick(); assert(sends == k);
    puts("fbtest: restore passed");
    return 0;
}
