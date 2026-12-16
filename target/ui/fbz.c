/* FBZ encoder (fbz.h). Greedy: skip unchanged runs, fill runs of three or
 * more identical bytes, literal everything else; each frame's decode work
 * stays within FBZ_COST head instructions. */
#include "fbz.h"

#define LIT_COST 4u              /* head_fb.S loop instructions per byte */
#define FILL_COST 3u
#define TOKEN_COST 13u           /* per literal or fill token: dispatch and setup */
#define SKIP_COST 8u
#define FRAME_COST 20u           /* entry and exit */

void fbz_begin(struct fbz *s)
{
    s->pos = s->start = s->len = 0;
    s->cost = FRAME_COST;
    s->open = s->ready = 0;
}

void fbz_sent(struct fbz *s)
{
    s->start = s->pos;
    s->len = 0;
    s->cost = FRAME_COST;
    s->ready = 0;
    if (s->pos >= FBZ_BYTES) s->open = 0;    /* that frame reached the end: committed */
}

static unsigned same(const uint8_t *a, const uint8_t *b, unsigned n, unsigned max)
{
    unsigned k = 0;
    while (k < n && k < max && a[k] == b[k]) ++k;
    return k;
}

static unsigned repeat(const uint8_t *a, unsigned n, unsigned max)
{
    unsigned k = 1;
    while (k < n && k < max && a[k] == a[0]) ++k;
    return k;
}

unsigned fbz_feed(struct fbz *s, const uint8_t *old, const uint8_t *now, unsigned n)
{
    unsigned i = 0;
    if (s->ready) return 0;
    if (n > FBZ_BYTES - s->pos) n = FBZ_BYTES - s->pos;
    while (i < n) {
        unsigned run = same(old + i, now + i, n - i, 128u), budget;
        if (run) {
            if (!s->len) {                       /* frame empty: start it later instead */
                s->start = (uint16_t)(s->pos + run);
            } else {
                if (s->len + 1u > FBZ_FRAME || s->cost + SKIP_COST > FBZ_COST) break;
                s->buf[s->len++] = (uint8_t)(run - 1u);
                s->cost = (uint16_t)(s->cost + SKIP_COST);
            }
            s->pos = (uint16_t)(s->pos + run);
            i += run;
            continue;
        }
        if (s->len + 3u > FBZ_FRAME || s->cost + TOKEN_COST + LIT_COST > FBZ_COST) break;
        budget = FBZ_COST - s->cost - TOKEN_COST;
        run = repeat(now + i, n - i, 61u);
        if (run >= 3u) {
            if (run > budget / FILL_COST) run = budget / FILL_COST;
            s->buf[s->len++] = (uint8_t)(0xbfu + run);
            s->buf[s->len++] = now[i];
            s->cost = (uint16_t)(s->cost + TOKEN_COST + run * FILL_COST);
        } else {
            unsigned room = FBZ_FRAME - s->len - 1u, at = s->len++;
            if (room > 64u) room = 64u;
            if (room > budget / LIT_COST) room = budget / LIT_COST;
            run = 0;
            do {                                 /* stop before a skip pair or a fill */
                s->buf[s->len++] = now[i + run];
                ++run;
            } while (run < room && i + run < n &&
                     same(old + i + run, now + i + run, n - i - run, 2u) < 2u &&
                     repeat(now + i + run, n - i - run, 3u) < 3u);
            s->buf[at] = (uint8_t)(0x7fu + run);
            s->cost = (uint16_t)(s->cost + TOKEN_COST + run * LIT_COST);
        }
        s->pos = (uint16_t)(s->pos + run);
        s->open = 1;
        i += run;
    }
    if (i < n || (s->pos >= FBZ_BYTES && s->len)) s->ready = 1;
    else if (s->pos >= FBZ_BYTES && s->open) {   /* earlier frames sent: commit with a skip */
        s->start = FBZ_BYTES - 1u;
        s->buf[0] = 0;
        s->len = 1;
        s->cost = FRAME_COST + SKIP_COST;
        s->ready = 1;
    }
    return i;
}
