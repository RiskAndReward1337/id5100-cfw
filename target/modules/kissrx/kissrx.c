/* NI7O4 tick module. Read committed ARX1 slots only. No SCI4 input. */
#include "../../platform/plat.h"
#include "../aprsrx/afsk.h"
#include "../../../hardware/xiao-kiss/main/frames.h"

struct stream {
    uint32_t base, next, lost, sent;
    unsigned n, pos, wait;
    uint8_t saved, wire[MAX_WIRE];
};
static unsigned take(struct stream *s, uint32_t base, uint32_t wr,
                     const volatile struct afsk_frame *slots) {
    if ((base & 1) || base < 0x1e800 || base > 0x1f800 - AFSK_SLOTS * sizeof(*slots)) {
        s->base = 0;
        return 0;
    }
    if (s->base != base || wr - s->next > 0x7fffffffu) {
        s->base = base;
        s->next = wr;
        return 0;
    }
    if (s->next == wr)
        return 0;
    if (wr - s->next > AFSK_SLOTS) {
        s->lost += wr - s->next - AFSK_SLOTS;
        s->next = wr - AFSK_SLOTS;
    }
    uint32_t seq = s->next++;
    const volatile struct afsk_frame *f = slots + seq % AFSK_SLOTS;
    unsigned len = f->len;
    if (f->seq == (uint16_t)seq) {
        unsigned n = encode(s->wire, f->data, len, 0);
        if (n && f->len == len && f->seq == (uint16_t)seq)
            return n;
    }
    s->lost++;
    return 0;
}

#ifdef MODULE_HOST_TEST
#define R(a) registers[a]
#define L(a) words[(a) / 4]
#define SLOTS(base) fake_slots
#else
#define R(a) (*(volatile uint8_t *)(a))
#define L(a) (*(volatile uint32_t *)(a))
#define SLOTS(base) ((const volatile struct afsk_frame *)(base))
#endif
#define STOP (1u << 27)
#define MSTP L(0x80014)
#define SCR R(0x88262)
#define SSR R(0x88264)
#define BRR R(0x88261)
static struct stream s;
void tick(void);
MODULE_HEADER_HOOKS(1, 0, tick);

void tick(void) {
    if (!s.n) {
        if (L(0x1b700) != 0x41525831 || R(0x1b705) != 1) {
            s.base = 0;
            return;
        }
        uint32_t base = L(0x1b724);
        unsigned n = take(&s, base, L(0x1b728), SLOTS(base));
        if (!n)
            return;
        if (!(MSTP & STOP) || (R(0x8c000) & 0x10) || R(0x871e8) || (R(0x8721d) & 1)) {
            s.lost++;
            return;
        }
        MSTP &= ~STOP;
        if (MSTP & STOP) {
            s.lost++;
            return;
        }
        if (SCR || R(0x88260) || (R(0x88266) & 1)) {
            MSTP |= STOP;
            s.lost++;
            return;
        }
        s.saved = BRR;
        BRR = 159;
        s.n = n;
        s.pos = s.wait = 0;
        return; /* allow baud generator to settle for a service pass */
    }
    if (MSTP & STOP) {
        s.n = 0;
        s.lost++;
        return;
    }
    if (!s.pos)
        SCR = 0x20;
    if (s.pos < s.n && (SSR & 128)) {
        R(0x88263) = s.wire[s.pos++];
        s.wait = 0;
        return;
    }
    if (s.pos == s.n && (SSR & 4))
        s.sent++;
    else if (++s.wait < 64)
        return;
    else
        s.lost++;
    SCR = 0;
    BRR = s.saved;
    MSTP |= STOP;
    s.n = 0;
}
