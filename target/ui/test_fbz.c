/* FBZ encoder against a reference of the head decoder (head_fb.S):
 * exact screens after every update, redraw only on an update's last frame,
 * frame and ISR-work bounds, no escape bytes in tokens, and sizes. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fbz.h"

static uint8_t head[FBZ_BYTES];

/* head_fb.S, byte for byte in behavior. Returns 1 when it requests a redraw. */
static int head_frame(unsigned offset, const uint8_t *t, unsigned len)
{
    static uint8_t mem[FBZ_BYTES + 64];
    unsigned i = 0, dst;
    if (offset < FBZ_LINK || offset >= FBZ_LINK + FBZ_BYTES) return 0;
    memcpy(mem, head, FBZ_BYTES);
    dst = offset - FBZ_LINK;
    while (i < len) {
        unsigned tok = t[i++], n;
        if (tok < 0x80) { dst += tok + 1; continue; }
        if (dst >= FBZ_BYTES) break;                 /* no run starts past the end */
        if (tok < 0xc0) for (n = tok - 0x7f; n; --n) mem[dst++] = t[i++];
        else { uint8_t v = t[i++]; for (n = tok - 0xbf; n; --n) mem[dst++] = v; }
    }
    assert(dst <= FBZ_BYTES);                        /* the encoder never overruns */
    memcpy(head, mem, FBZ_BYTES);
    return dst >= FBZ_BYTES;
}

struct stats { unsigned frames, bytes, redraws; };

static void update(const uint8_t *old, const uint8_t *now, struct stats *st)
{
    struct fbz s;
    unsigned guard = 0;
    fbz_begin(&s);
    while (s.pos < FBZ_BYTES || s.ready) {
        assert(++guard < 10000);
        if (s.ready) {
            assert(s.len && s.len <= FBZ_FRAME && s.start < FBZ_BYTES && s.cost <= FBZ_COST);
            int last = s.pos >= FBZ_BYTES;
            int redraw = head_frame(FBZ_LINK + s.start, s.buf, s.len);
            assert(redraw == last);                       /* only an update's last frame */
            st->frames++; st->bytes += s.len + 5; st->redraws += (unsigned)redraw;
            fbz_sent(&s);
            continue;
        }
        unsigned n = FBZ_BYTES - s.pos;
        if (n > 320) n = 320;                             /* a page at a time, as MAIN feeds */
        fbz_feed(&s, old + s.pos, now + s.pos, n);
    }
    assert(!memcmp(head, now, FBZ_BYTES));
}

/* token-stream checks on one frame: decode-side work and escape-free tokens */
static void check_tokens(const uint8_t *t, unsigned len)
{
    unsigned i = 0, cost = 20;
    while (i < len) {
        unsigned tok = t[i++];
        assert(tok < 0xfd);                          /* tokens never need the link escape */
        if (tok < 0x80) { cost += 8; continue; }
        if (tok < 0xc0) { cost += 13 + 4 * (tok - 0x7f); i += tok - 0x7f; }
        else { cost += 13 + 3 * (tok - 0xbf); i++; }
    }
    assert(i == len && cost <= FBZ_COST);
}

static void scenario(const char *name, const uint8_t *old, const uint8_t *now)
{
    struct stats st = {0, 0, 0};
    struct fbz s;
    memcpy(head, old, FBZ_BYTES);
    update(old, now, &st);
    /* re-run to check tokens per frame */
    fbz_begin(&s);
    while (s.pos < FBZ_BYTES || s.ready) {
        if (s.ready) { check_tokens(s.buf, s.len); fbz_sent(&s); continue; }
        unsigned n = FBZ_BYTES - s.pos; if (n > 320) n = 320;
        fbz_feed(&s, old + s.pos, now + s.pos, n);
    }
    printf("  %-28s %2u frames %5u wire bytes (raw 5,200) %.1f%%\n", name, st.frames, st.bytes,
           100.0 * st.bytes / 5200);
    assert(st.redraws == (memcmp(old, now, FBZ_BYTES) ? 1u : 0u));
}

static uint8_t pattern(unsigned page, unsigned x, unsigned k)
{
    uint8_t out = 0;
    for (unsigned bit = 0; bit < 8; ++bit) {
        unsigned y = page * 8 + bit, cx = (x + k * 4) % 320;
        int dx = (int)x - (int)(200 + (k * 6) % 100), dy = (int)y - 64;
        unsigned on = x == 0 || x == 319 || y == 0 || y == 127 || (x * 2 + 1) / 5 == y ||
            ((319 - x) * 2 + 1) / 5 == y || (dx * dx + dy * dy < 1600 && ((x + y) & 1) == 0) ||
            (cx >= 20 && cx < 100 && y >= 24 && y < 104 && ((cx / 10 + y / 10) & 1));
        if (on) out |= (uint8_t)(1u << bit);
    }
    return out;
}

int main(void)
{
    static uint8_t a[FBZ_BYTES], b[FBZ_BYTES];
    unsigned i, k;
    puts("FBZ sizes per update:");
    memset(a, 0, sizeof a); memset(b, 0, sizeof b);
    scenario("unchanged", a, b);
    b[1234] = 0x10; scenario("one pixel", a, b);
    memset(b, 0xff, sizeof b); scenario("clear to black", a, b);
    for (i = 0; i < FBZ_BYTES; ++i) a[i] = pattern(i / 320, i % 320, 0);
    for (i = 0; i < FBZ_BYTES; ++i) b[i] = pattern(i / 320, i % 320, 1);
    scenario("test pattern, one step", a, b);
    memset(a, 0, sizeof a); scenario("test pattern from blank", a, b);
    memcpy(a, b, sizeof a); for (i = 0; i < 40; ++i) b[2 * 320 + 100 + i] ^= 0x7e;
    scenario("one text line changes", a, b);
    srand(7);
    for (k = 0; k < 200; ++k) {                      /* random edits, every frame exact */
        struct stats st = {0, 0, 0};
        memcpy(a, b, sizeof a);
        for (i = rand() % 200; i; --i) b[rand() % FBZ_BYTES] = (uint8_t)rand();
        if (k % 17 == 0) for (i = 0; i < FBZ_BYTES; ++i) b[i] = (uint8_t)rand();
        if (k % 23 == 0) memset(b + rand() % 4000, rand() & 0xff, 1000);
        memcpy(head, a, FBZ_BYTES);
        update(a, b, &st);
    }
    memcpy(a, b, sizeof a); for (i = 0; i < FBZ_BYTES; ++i) b[i] = (uint8_t)rand();
    scenario("noise (worst case)", a, b);
    puts("FBZ: exact screens, redraw only on an update's last frame, bounds and token checks passed");
    return 0;
}
