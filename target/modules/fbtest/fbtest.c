/* Head framebuffer-mode bench test (notes/HEAD-UI.md "Framebuffer mode").
 * Needs head 1.29 (target/ui/head_fb.S). Upload with
 * tools/dbg.py load target/modules/build/fbtest.bin after unloading the link.
 *
 * For RUN_PASSES (~30 s) the tick sets "FB" at display block +0x43E and
 * streams a moving test frame to link offsets 0x1000..0x23FF, one 320-byte
 * page per link frame (the head copies it inside its USART3 interrupt, so
 * frames stay short), through stock's frame sender, one frame per idle
 * link. Then it
 * clears the marker, marks the block dirty and stops: the head returns to
 * its own screen. A power cycle also ends it (the module is RAM only).
 *
 * The link rule is stock's (FFF8F81C): send only with no transfer in
 * flight and nothing of stock's pending, so stock frames always go first. */
#include <stdint.h>
#include "fbtest.h"

#ifndef MODULE_HOST_TEST
#include "../../platform/plat.h"
void tick(void);
MODULE_HEADER_HOOKS(1, 0, tick);
#define R8(a) (*(volatile uint8_t *)(a))
#define SEND ((void (*)(uint32_t, const uint8_t *, uint32_t))0xfff8fae3u)
#else
extern uint8_t fbtest_ram[0x20000];
#define R8(a) (fbtest_ram[(a)])
extern void fbtest_send(uint32_t offset, const uint8_t *src, uint32_t len);
#define SEND fbtest_send
#endif

#define LINK_STATE 0x1207au    /* bit1 TX busy, bit0 inbound pending, bits4-7 stock kinds */
#define BLOCK_DIRTY 0x12423u   /* bit0: stock delta sender due */
#define MARK (0xc94u + FB_MARK_OFFSET)

struct fbtest fbtest;          /* .data: zeroed in the image */
static uint8_t chunk[FB_CHUNK];

/* One column byte (8 vertical pixels) of frame k: border, two diagonals,
 * a checkerboard and a dithered disc that move a little each frame. */
uint8_t fbtest_byte(unsigned page, unsigned x, unsigned k)
{
    uint8_t out = 0;
    unsigned bit;
    for (bit = 0; bit < 8; ++bit) {
        unsigned y = page * 8u + bit, on;
        int dx = (int)x - (int)(200u + (k * 6u) % 100u), dy = (int)y - 64;
        unsigned cx = (x + k * 4u) % FB_W;
        on = x == 0 || x == FB_W - 1u || y == 0 || y == FB_H - 1u ||
             (x * 2u + 1u) / 5u == y || ((FB_W - 1u - x) * 2u + 1u) / 5u == y ||
             (dx * dx + dy * dy < 40 * 40 && ((x + y) & 1u) == 0) ||
             (cx >= 20u && cx < 100u && y >= 24u && y < 104u && ((cx / 10u + y / 10u) & 1u));
        if (on) out = (uint8_t)(out | 1u << bit);
    }
    return out;
}

static int link_idle(void)
{
    return !(R8(LINK_STATE) & 0xf3u) && !(R8(BLOCK_DIRTY) & 1u);
}

void tick(void)
{
    unsigned i, at;
    if (fbtest.state == FB_DONE) return;
    ++fbtest.passes;
    if (fbtest.state == FB_IDLE) {
        R8(MARK) = 'F'; R8(MARK + 1u) = 'B';
        R8(BLOCK_DIRTY) = (uint8_t)(R8(BLOCK_DIRTY) | 1u);   /* stock sends the marker */
        fbtest.state = FB_STREAM;
        return;
    }
    if (fbtest.passes >= FB_RUN_PASSES) {
        if (!link_idle()) return;
        R8(MARK) = 0; R8(MARK + 1u) = 0;
        R8(BLOCK_DIRTY) = (uint8_t)(R8(BLOCK_DIRTY) | 1u);
        fbtest.state = FB_DONE;
        return;
    }
    if (!link_idle()) return;
    at = fbtest.next;
    for (i = 0; i < FB_CHUNK; ++i) {
        unsigned n = at + i;
        chunk[i] = fbtest_byte(n / FB_W, n % FB_W, fbtest.frames);
    }
    SEND(FB_LINK + at, chunk, FB_CHUNK);
    fbtest.sent++;
    fbtest.next = at + FB_CHUNK;
    if (fbtest.next >= FB_BYTES) {
        fbtest.next = 0;
        fbtest.frames++;
    }
}
