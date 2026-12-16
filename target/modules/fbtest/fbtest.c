/* Head framebuffer-mode bench test (notes/HEAD-UI.md "Framebuffer mode").
 * Needs head 1.30 (target/ui/head_fb.S, FBZ frames). Upload with
 * tools/dbg.py load target/modules/build/fbtest.bin after unloading the link.
 *
 * For RUN_PASSES the tick sets 0xFB at display block +0x43F and animates an
 * auto-played Pong rally: each update encodes the change from frame k to k+1 (the first
 * sends everything) with
 * fbz.c, a page of old and new pixels at a time, and sends the frames
 * through stock's frame sender, one per idle link; the head shows each
 * update whole. Then it clears the marker, marks the block dirty and stops:
 * the head returns to its own screen. A power cycle also ends it.
 *
 * The link rule is stock's (FFF8F81C): send only with no transfer in
 * flight and nothing of stock's pending, so stock frames always go first.
 * wait_busy / wait_dirty count the passes a ready frame was held. */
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
#define MARK (0xc94u + FBZ_MARK_AT)

struct fbtest fbtest;          /* .data: zeroed in the image */
static struct fbz z;
static uint8_t page_old[FB_W], page_new[FB_W];
static unsigned frame_k;         /* encoding frame_k -> frame_k + 1 */

/* Frame k of an auto-played rally: field border, dashed centre line, two
 * paddles that chase the ball, and a 6x6 ball bouncing at (5, 3) px/frame.
 * Positions are closed-form in k, so any frame renders without history. */
static unsigned bounce(unsigned t, unsigned span)    /* triangle wave 0..span */
{
    t %= 2u * span;
    return t < span ? t : 2u * span - t;
}

#define BALL 6u
#define PAD_H 24u
#define PAD_W 4u

static unsigned clamp_pad(int y)
{
    if (y < 2) return 2u;
    if (y > (int)(FB_H - 2u - PAD_H)) return FB_H - 2u - PAD_H;
    return (unsigned)y;
}

uint8_t fbtest_byte(unsigned page, unsigned x, unsigned k)
{
    unsigned bx = 12u + bounce(k * 5u, FB_W - 24u - BALL), by = 2u + bounce(k * 3u + 40u, FB_H - 4u - BALL);
    unsigned ly = clamp_pad((int)bounce((k > 4u ? k - 4u : 0u) * 3u + 40u, FB_H - 4u - BALL) + 2 - 9);
    unsigned ry = clamp_pad((int)by - 9);
    uint8_t out = 0;
    unsigned bit;
    for (bit = 0; bit < 8u; ++bit) {
        unsigned y = page * 8u + bit;
        unsigned on = y == 0 || y == FB_H - 1u ||
            (x == FB_W / 2u && (y / 4u) % 2u == 0) ||
            (x >= 6u && x < 6u + PAD_W && y >= ly && y < ly + PAD_H) ||
            (x >= FB_W - 6u - PAD_W && x < FB_W - 6u && y >= ry && y < ry + PAD_H) ||
            (x >= bx && x < bx + BALL && y >= by && y < by + BALL);
        if (on) out = (uint8_t)(out | 1u << bit);
    }
    return out;
}

static void make_page(uint8_t *out, unsigned page, unsigned k)
{
    unsigned x;
    for (x = 0; x < FB_W; ++x) out[x] = fbtest_byte(page, x, k);
}

static int first;                   /* head contents unknown: send every byte */

void tick(void)
{
    if (fbtest.state == FB_DONE) return;
    ++fbtest.passes;
    if (fbtest.state == FB_IDLE) {
        R8(MARK) = FBZ_MARK;
        R8(BLOCK_DIRTY) = (uint8_t)(R8(BLOCK_DIRTY) | 1u);   /* stock sends the marker */
        fbz_begin(&z);
        frame_k = 0;
        first = 1;
        fbtest.state = FB_STREAM;
        return;
    }
    if (z.ready) {
        if (R8(LINK_STATE) & 0xf3u) { fbtest.wait_busy++; return; }
        if (R8(BLOCK_DIRTY) & 1u) { fbtest.wait_dirty++; return; }
        SEND(FBZ_LINK + z.start, z.buf, z.len);
        fbtest.sent++;
        fbtest.wire += z.len + 5u;
        fbz_sent(&z);
        return;
    }
    if (z.pos >= FB_BYTES) {            /* update committed */
        fbtest.updates++;
        frame_k++;
        first = 0;
        if (fbtest.passes >= FB_RUN_PASSES) {
            if (R8(LINK_STATE) & 0xf3u) return;
            R8(MARK) = 0;
            R8(BLOCK_DIRTY) = (uint8_t)(R8(BLOCK_DIRTY) | 1u);
            fbtest.state = FB_DONE;
            return;
        }
        fbz_begin(&z);
        return;
    }
    {                                   /* encode the rest of the current page */
        unsigned page = z.pos / FB_W, x = z.pos % FB_W;
        make_page(page_new, page, frame_k + 1u);
        if (first) {
            unsigned i;
            for (i = 0; i < FB_W; ++i) page_old[i] = (uint8_t)~page_new[i];
        } else {
            make_page(page_old, page, frame_k);
        }
        fbz_feed(&z, page_old + x, page_new + x, FB_W - x);
    }
}
