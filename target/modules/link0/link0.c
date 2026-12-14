/* NI7O4 tick module: SCI4 link v0 (notes/LINK.md), the RAM prototype of the
 * resident MAIN<->XIAO link. Outbound only (CP322 TxD4 -> XIAO D7, 9600 8N1).
 *
 * Streams, in priority order:
 *   LINK_T_AX25    committed ARX1 receiver slots (as kissrx did)
 *   LINK_T_RUN     changed runs of the 0x444-byte display block MAIN sends the head
 *                (RAM 0xC94), diffed against a shadow of what we already sent
 *   LINK_T_COMMIT  after a sweep that sent runs: the receiver publishes a snapshot
 *   LINK_T_RUN     background refresh, one chunk per ~100 ms, so a XIAO that
 *                rebooted or lost bytes converges without being asked
 *   LINK_T_STATS   counters every ~2 s
 *
 * Reads MAIN RAM and owns SCI4 only. No interrupt vectors, DMA or DTC. The
 * refresh keeps SCI4 enabled while the module runs. Unload through
 * tools/link0.py, which stops SCI4 after clearing the module pointer.
 * The display block is built by foreground code (stock sender FFF8F81C and
 * our home builder), and this tick runs in the foreground too, so a run never
 * sees a half-written record. The shadow lives at SHADOW, outside the image,
 * so it is not uploaded; garbage there just means the first sweep sends more. */
#include "../../platform/plat.h"
#include "../aprsrx/afsk.h"
#include "../../../hardware/xiao-kiss/main/frames.h"

#define BLOCK_ADDR 0xc94u
#define BLK(i) R(BLOCK_ADDR + (i))
#define SCAN_PER_TICK 128u
#define REFRESH_TICKS 113u /* ~100 ms at ~1130 passes/s */
#define STATS_TICKS 2260u  /* ~2 s */
#define IDLE_OFF 1130u     /* return SCI4 to module stop after ~1 s idle */

#ifdef MODULE_HOST_TEST
#define R(a) registers[a]
#define L(a) words[(a) / 4]
#define SLOTS(base) fake_slots
#define SHADOW shadow_host
static uint8_t shadow_host[LINK_BLOCK];
void host_tx(uint8_t b);
#define TDR_WRITE(b) host_tx(b)
#else
#define R(a) (*(volatile uint8_t *)(a))
#define L(a) (*(volatile uint32_t *)(a))
#define SLOTS(base) ((const volatile struct afsk_frame *)(base))
#define SHADOW ((uint8_t *)0x1e000u) /* 0x1E000..0x1E443, inside the module window */
#define TDR_WRITE(b) (R(0x88263) = (b))
#endif
#define STOP (1u << 27)
#define MSTP L(0x80014)
#define SCR R(0x88262)
#define SSR R(0x88264)
#define BRR R(0x88261)

struct link {
    /* ARX1 follower (same rules as kissrx) */
    uint32_t base, next;
    /* output */
    unsigned n, pos, wait, idle;
    uint8_t saved, on, dirty, commit_due, gen;
    /* display */
    unsigned cursor, refresh_at;
    uint32_t passes, last_refresh, last_stats;
    uint32_t ax_lost, ax_sent, runs, commits, refreshes, wire_lost;
    uint8_t run[3 + LINK_RUN_MAX];
    uint8_t wire[MAX_WIRE];
};
static struct link k;
void tick(void);
MODULE_HEADER_HOOKS(1, 0, tick);

static void put32(uint8_t *p, uint32_t v) {
    p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v;
}

static unsigned take_ax(void) {
    if (L(0x1b700) != 0x41525831 || R(0x1b705) != 1) {
        k.base = 0;
        return 0;
    }
    uint32_t base = L(0x1b724), wr = L(0x1b728);
    const volatile struct afsk_frame *slots = SLOTS(base);
    if ((base & 1) || base < 0x1e800 || base > 0x1f800 - AFSK_SLOTS * sizeof(*slots)) {
        k.base = 0;
        return 0;
    }
    if (k.base != base || wr - k.next > 0x7fffffffu) { /* attach: skip old slots */
        k.base = base;
        k.next = wr;
        return 0;
    }
    if (k.next == wr)
        return 0;
    if (wr - k.next > AFSK_SLOTS) {
        k.ax_lost += wr - k.next - AFSK_SLOTS;
        k.next = wr - AFSK_SLOTS;
    }
    uint32_t seq = k.next++;
    const volatile struct afsk_frame *f = slots + seq % AFSK_SLOTS;
    unsigned len = f->len;
    if (f->seq == (uint16_t)seq && len >= 16 && len <= MAX_AX) {
        unsigned n = encode_typed(k.wire, LINK_T_AX25, 0, 0, f->data, len);
        if (f->len == len && f->seq == (uint16_t)seq) { /* slot not overwritten meanwhile */
            k.ax_sent++;
            return n;
        }
    }
    k.ax_lost++;
    return 0;
}

/* Copy display bytes at..at+len-1 into the run buffer and the shadow, then frame them. */
static unsigned run_frame(unsigned at, unsigned len) {
    k.run[0] = k.gen;
    k.run[1] = at >> 8;
    k.run[2] = at;
    for (unsigned i = 0; i < len; i++)
        SHADOW[at + i] = k.run[3 + i] = BLK(at + i);
    return encode_typed(k.wire, LINK_T_RUN, k.run, 3 + len, 0, 0);
}

static unsigned commit_frame(void) {
    uint8_t g = k.gen++;
    k.commits++;
    k.commit_due = k.dirty = 0;
    return encode_typed(k.wire, LINK_T_COMMIT, &g, 1, 0, 0);
}

static unsigned display(void) {
    unsigned end = k.cursor + SCAN_PER_TICK;
    if (end > LINK_BLOCK)
        end = LINK_BLOCK;
    for (unsigned i = k.cursor; i < end; i++) {
        if (BLK(i) == SHADOW[i])
            continue;
        /* Run from i: extend over gaps of < 4 equal bytes, up to LINK_RUN_MAX. */
        unsigned last = i, j = i + 1;
        for (; j < LINK_BLOCK && j - i < LINK_RUN_MAX && j - last <= 4; j++)
            if (BLK(j) != SHADOW[j])
                last = j;
        k.cursor = last + 1;
        k.dirty = 1;
        k.runs++;
        return run_frame(i, last + 1 - i);
    }
    k.cursor = end;
    if (k.cursor < LINK_BLOCK)
        return 0;
    k.cursor = 0; /* sweep complete */
    if (k.dirty || k.commit_due)
        return commit_frame();
    if (k.passes - k.last_refresh >= REFRESH_TICKS) {
        unsigned at = k.refresh_at, len = LINK_BLOCK - at < LINK_RUN_MAX ? LINK_BLOCK - at : LINK_RUN_MAX;
        k.refresh_at = at + len >= LINK_BLOCK ? 0 : at + len;
        k.last_refresh = k.passes;
        k.refreshes++;
        k.commit_due = 1;
        return run_frame(at, len);
    }
    return 0;
}

static unsigned stats_frame(void) {
    uint8_t s[sizeof(struct link_stats)];
    s[0] = 0;
    s[1] = k.on;
    put32(s + 2, k.ax_lost);
    put32(s + 6, k.ax_sent);
    put32(s + 10, k.runs);
    put32(s + 14, k.commits);
    put32(s + 18, k.refreshes);
    put32(s + 22, k.wire_lost);
    k.last_stats = k.passes;
    return encode_typed(k.wire, LINK_T_STATS, s, sizeof s, 0, 0);
}

static unsigned next_frame(void) {
    unsigned n = take_ax();
    if (n)
        return n;
    if (k.passes - k.last_stats >= STATS_TICKS)
        return stats_frame();
    return display();
}

static void sci_off(void) {
    SCR = 0;
    BRR = k.saved;
    MSTP |= STOP;
    k.on = 0;
}

static int sci_on(void) {
    if (!(MSTP & STOP) || (R(0x8c000) & 0x10) || R(0x871e8) || (R(0x8721d) & 1))
        return 0; /* someone else owns SCI4, or the port mux is not ours */
    MSTP &= ~STOP;
    if (MSTP & STOP)
        return 0;
    if (SCR || R(0x88260) || (R(0x88266) & 1)) {
        MSTP |= STOP;
        return 0;
    }
    k.saved = BRR;
    BRR = 159; /* 9600 at PCLK 49.152 MHz */
    k.on = 1;
    return 1;
}

void tick(void) {
    k.passes++;
    if (!k.n) {
        unsigned n = next_frame();
        if (!n) {
            if (k.on && ++k.idle > IDLE_OFF)
                sci_off();
            return;
        }
        k.idle = 0;
        k.n = n;
        k.pos = k.wait = 0;
        if (!k.on) {
            if (!sci_on()) {
                k.n = 0;
                k.wire_lost++;
            }
            return; /* let the baud generator settle for one pass */
        }
    }
    if (!k.on) { /* SCI4 was taken from us mid-frame */
        k.n = 0;
        k.wire_lost++;
        return;
    }
    if (!(SCR & 0x20))
        SCR = 0x20; /* TE */
    if (k.pos < k.n && (SSR & 128)) {
        TDR_WRITE(k.wire[k.pos++]);
        k.wait = 0;
        return;
    }
    if (k.pos == k.n && (SSR & 4)) {
        k.n = 0; /* frame fully shifted out; keep SCI4 on for the next one */
        return;
    }
    if (++k.wait < 64)
        return;
    k.wire_lost++;
    k.n = 0;
    sci_off();
}
