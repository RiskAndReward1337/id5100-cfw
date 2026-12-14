/* APRS receiver on the chosen band's flat discriminator tap.
 * The standalone module uses band A. See notes/APRS-RX.md.
 *
 * Sampler (no CPU interrupt, no flash):
 *   CMT2 compare --CMI2--> DMAC3: starts the selected ADC conversion.
 *   Conversion end --ADI2 or ADI0--> DMAC2: copies the data register into a
 *   1024-sample ring at 0x1B800. Both channels free-run on their reload
 *   registers. A stock VIN read on the same unit costs at most one sample.
 *
 * tick() drains the ring into the demodulator (afsk.c), keeps a watchdog on
 * every register we own (re-arms if stock rewrote one), and backs off when
 * stock's band-A tone ISR (TPU9: TSQL/DTCS/WX alert) is running, because
 * that ISR converts on the same ADC unit.
 *
 * Host interface: a fixed control block at 0x1B700 (struct rxblk below), so
 * tools/aprsrx.py needs no symbol table. Ring and block live in the unused
 * RAM between the highest task stack (0x1B6A4) and our pool (0x1C000): if
 * the module is unloaded while running, the DMA keeps writing only there.
 * ctl = 0 stops everything and puts CMT unit 1 back in module stop. */
#include "../../platform/plat.h"
#include "afsk.h"
#ifdef INTEGRATED_BUILD
#include "../../aprs_channel.h"
#define FAST_PACKET aprs_fast(aprs_channel)
#define RX_BAND aprs_owner
#else
#define FAST_PACKET 0
#define RX_BAND 0
#endif

void page(uint8_t *buf, struct overlay *o);
void tick(void);

MODULE_HEADER_HOOKS(1, page, tick);

#define UNUSED_OK __attribute__((unused))
#define RXBLK_ADDR 0x0001B700u
#define RING_ADDR  0x0001B800u
#define RING_N     1024u                    /* samples, 16-bit each */
#define RXBLK_MAGIC 0x41525831u             /* "ARX1" */

enum { CTL_STOP = 0, CTL_RUN = 1, CTL_HOLD = 2 };
enum { ST_OFF = 0, ST_RUN = 1, ST_BUSY = 2, ST_HOLD = 3, ST_FAULT = 4, ST_TX = 5 };

struct rxblk {                              /* 0x1B700, big-endian like all RAM */
    uint32_t magic;                         /* +0x00 */
    uint8_t  ctl;                           /* +0x04 host writes: 0 stop, 1 run, 2 hold */
    uint8_t  state;                         /* +0x05 ST_* */
    uint8_t  adcsr;                         /* +0x06 DMAC3 source byte */
    uint8_t  fault;                         /* +0x07 last watchdog reason bit */
    uint32_t ticks;                         /* +0x08 */
    uint32_t rearms;                        /* +0x0C watchdog re-inits */
    uint32_t overruns;                      /* +0x10 ring lapped between ticks */
    uint32_t elapsed;                       /* +0x14 CMT periods seen */
    uint32_t delivered;                     /* +0x18 samples consumed */
    uint16_t lvl_min, lvl_max;              /* +0x1C last 1024 samples */
    uint16_t lvl_mean, lvl_sd;              /* +0x20 */
    uint32_t frames_addr;                   /* +0x24 &slot[0] (struct afsk_frame[8]) */
    uint32_t wr;                            /* +0x28 frames written */
    uint32_t frames, crc_bad, flags;        /* +0x2C, +0x30, +0x34 */
    uint16_t ridx, widx;                    /* +0x38 */
    uint32_t max_backlog;                   /* +0x3C samples */
    uint32_t cap_addr;                      /* +0x40 &cap[0] (CAP_N bytes, sample-128 offset) */
    uint16_t cap_pos;                       /* +0x44 next write index (oldest when frozen) */
    uint8_t  cap_state;                     /* +0x46 0 armed, 1 post-trigger, 2 frozen; host writes 0 to re-arm */
    uint8_t  cap_thr;                       /* +0x47 trigger: envelope (LSB) above this */
    uint16_t env;                           /* +0x48 envelope now, LSB x16 */
    uint16_t cap_trig_env;                  /* +0x4A envelope at trigger */
    uint32_t cap_count;                     /* +0x4C captures taken */
    /* appended after 1.31; existing offsets must not move */
    uint32_t cyc_sum;                       /* +0x50 TPU0 cycles in afsk_sample, sum */
    uint16_t cyc_max;                       /* +0x54 worst single sample */
    uint16_t gate_mode;                     /* +0x56 0 off (default), 1 squelch gate */
    uint32_t cyc_n;                         /* +0x58 samples timed */
    uint32_t busy_hits;                     /* +0x5C frames decoded with busy set */
    uint32_t busy_seen;                     /* +0x60 frames decoded while logging */
    uint8_t  busy_now;                      /* +0x64 last busy read (0/1) */
    uint8_t  gate_state;                    /* +0x65 0 closed, 1 open */
    uint16_t gate_opens;                    /* +0x66 gate open transitions */
    uint32_t gate_skipped;                  /* +0x68 samples not demodulated */
    uint32_t tx_stops;                      /* +0x6C stand-downs for a stock TX */
};

/* The 4 KB trigger-capture buffer and its envelope only exist when built in:
 * the module image is capped at 12 KB and this was a third of it. Off by
 * default; `make -C target/modules APRSRX_CAPTURE=1` to bring it back. */
#ifdef APRSRX_CAPTURE
#define CAP_N    4096u                      /* 0.43 s, 8-bit */
#define CAP_POST 3072u                      /* samples kept after the trigger */
static UNUSED_OK uint8_t cap[CAP_N];
static UNUSED_OK uint16_t cap_left;
static UNUSED_OK int32_t env16;                       /* |s - mean| envelope, x16 */
#define CAP_UNBUILT 0
#else
#define CAP_UNBUILT 3                       /* cap_state: build has no capture */
#endif

static struct afsk D;
static UNUSED_OK uint8_t inited;
static UNUSED_OK uint16_t ridx;
static UNUSED_OK uint16_t pend;          /* samples left in the ring after the last step */
static UNUSED_OK uint32_t last_cbc;
static UNUSED_OK int32_t acc_sum, acc_sq;             /* level stats, 1024-sample blocks */
static UNUSED_OK uint16_t acc_min = 0xFFFF, acc_max, acc_n;

#ifdef MODULE_HOST_TEST
void tick(void) { }
static struct rxblk host_blk;
#define BLK (&host_blk)
#else
#ifdef APRSRX_MMIO_TEST
extern uint8_t aprsrx_test_mmio[];
#define REG8(a)  (*(volatile uint8_t *)(aprsrx_test_mmio + (a)))
#define REG16(a) (*(volatile uint16_t *)(aprsrx_test_mmio + (a)))
#define REG32(a) (*(volatile uint32_t *)(aprsrx_test_mmio + (a)))
#else
#define REG8(a)  (*(volatile uint8_t *)(a))
#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))
#endif
#ifdef APRSRX_MMIO_TEST
#define BLK ((volatile struct rxblk *)(aprsrx_test_mmio + RXBLK_ADDR))
#define RING ((volatile uint16_t *)(aprsrx_test_mmio + RING_ADDR))
#else
#define BLK ((volatile struct rxblk *)RXBLK_ADDR)
#define RING ((volatile uint16_t *)RING_ADDR)
#endif

#define MSTPCRA   0x00080010u
#define MSTPA14   (1u << 14)                /* CMT unit 1 (CMT2/CMT3) */
#define CMSTR1    0x00088010u
#define CMCR2     0x00088012u
#define CMCNT2    0x00088014u
#define CMCOR2    0x00088016u
#define CMCR_VAL  0x0040u                   /* CMIE, PCLK/8 = 6.144 MHz (PCLK 49.152 MHz, measured) */
#define CMCOR_VAL 639u                      /* /640 -> 9600.000 Hz (319 measured 19200/s live) */

#define D2        0x00082020u               /* DMAC2 CSA/CDA/CBC/MOD */
#define D2R       0x00082220u               /* DMAC2 reload RSA/RDA/RBC */
#define D2C       0x00082410u               /* DMAC2 CRA(32) CRB CRC CRD CRE */
#define D3        0x00082030u
#define D3R       0x00082230u
#define D3C       0x00082418u
#define DMSCNT    0x00082502u

#define IR030     0x0008701Eu
#define IR098     0x00087062u
#define IR100     0x00087064u
#define ISELR030  0x0008711Eu
#define ISELR098  0x00087162u
#define ISELR100  0x00087164u
#define IER03     0x00087203u               /* IEN6 = CMI2 */
#define IER0C     0x0008720Cu               /* IEN2 = ADI0, IEN4 = ADI2 */

#define AD2_ADDRD 0x00088086u
#define AD2_ADCSR 0x00088090u
#define AD0_ADDRA 0x00088040u
#define AD0_ADCSR 0x00088050u
#define AD0_IPR   0x00087344u               /* IPR44 */
#define MSTPA23   (1u << 23)                /* AD0 */
#define TSTRB     0x00088170u               /* bit 3 = TPU9 (stock band-A tone ISR) */

/* Free-running TPU0 counter, PCLK/1 = 49.152 MHz, 16 bit: one sample is far
 * under 65536 cycles, so a single wrap is safe. Read only. */
#define TPU0_TCNT 0x00088116u

/* Band A squelch/busy witness, pinned and verified on hardware for the
 * beacon's busy gate (notes/APRS-SERVICE.md: holding MONI raises bit 7). */
#define BUSY_BAND0 0x00000685u
/* The address is small enough that gcc treats a direct load as a null-page
 * access (-Warray-bounds), so it goes through a register with an opacity
 * barrier; the value is still one byte read, unchanged. */
static uint8_t rd_low(uintptr_t a)
{
#ifndef APRSRX_MMIO_TEST
    __asm__ volatile("" : "+r"(a));
#endif
    return REG8(a);
}
/* This is the live DMA configuration, independent of a pending UI change. */
static uint8_t sampling_band, sampling_fast;
static uint8_t sampler_active;
static uint8_t ad0_idle_channel;
static uint8_t busy_byte(void) { return rd_low(BUSY_BAND0 + 0x20u * sampling_band); }

/* Transmit in progress on either band (notes/APRS-TX.md): the stock TX path
 * flag 0x12422 bit 7 (enter-TX sets it, leave-TX clears it) or a per-band
 * keyed flag, bit 7 of 0x675 + band*0x20. While it is up the receiver stands
 * down completely: AD2 also carries IDET (TX current sense) and our
 * per-sample ADCSR writes must not race stock's reads of it, and the
 * detector carries nothing useful anyway. */
#define TX_PATH   0x00012422u
#define TX_KEY_B0 0x00000675u
#define TX_KEY_B1 0x00000695u
static int tx_active(void)
{
    return (REG8(TX_PATH) & 0x80u) || (rd_low(TX_KEY_B0) & 0x80u) || (rd_low(TX_KEY_B1) & 0x80u);
}
#define GATE_PREROLL 128u                   /* 13 ms: 65-tap history + window */

#define ADCSR_A 0xE3u                       /* b7=1 (manual), ADIE, ADST, CH=3 */
#define ADCSR_B 0xE0u                       /* b7=1 (manual), ADIE, ADST, CH=0 */
#define CBC3_MAX  0x03FFFFFFu

static uint32_t adc_data(unsigned side) { return side ? AD0_ADDRA : AD2_ADDRD; }
static uint32_t adc_csr(unsigned side) { return side ? AD0_ADCSR : AD2_ADCSR; }
static uint32_t adc_request(unsigned side) { return side ? IR098 : IR100; }
static uint32_t adc_route(unsigned side) { return side ? ISELR098 : ISELR100; }
static uint8_t adc_enable(unsigned side) { return side ? 0x04u : 0x10u; }
static uint32_t adc_trigger(unsigned side) { return side ? 0x09u : 0x0Bu; }

static uint32_t irq_off(void)
{
#ifdef APRSRX_MMIO_TEST
    return 0;
#else
    uint32_t psw;
    __asm__ volatile("mvfc psw, %0\n\tclrpsw i" : "=r"(psw) :: "memory");
    return psw;
#endif
}

static void irq_restore(uint32_t psw)
{
#ifdef APRSRX_MMIO_TEST
    (void)psw;
#else
    if (psw & (1u << 16)) __asm__ volatile("setpsw i" ::: "memory");
#endif
}

static void hw_stop(int to_module_stop)
{
    unsigned side = sampling_band;
    uint32_t psw = irq_off();
    REG16(CMSTR1) = (uint16_t)(REG16(CMSTR1) & ~1u);    /* no more ADC starts */
    REG8(D3C + 7) = 0;
    REG8(D2C + 7) = 0;
    REG8(IER03) = (uint8_t)(REG8(IER03) & ~0x40u);
    if (REG8(ISELR030) == 2u) REG8(ISELR030) = 0;
    REG8(IR030) = 0;
    /* AD0 belongs to stock between sessions. Undo our interrupt and any
     * in-flight AN0 start, but leave another channel's stock conversion alone. */
    if (side && (REG8(AD0_ADCSR) & 0x4fu) == 0x40u)
        REG8(AD0_ADCSR) = (uint8_t)(0x80u | ad0_idle_channel);
    if (REG8(adc_route(side)) == 2u) {
        REG8(IER0C) = (uint8_t)(REG8(IER0C) & ~adc_enable(side));
        REG8(adc_route(side)) = 0;
        REG8(adc_request(side)) = 0;
    }
    sampler_active = 0;
    if (to_module_stop) {
        REG16(CMCR2) = 0;
        if (!(REG16(CMSTR1) & 2u))          /* CMT3 shares the unit: leave it powered if in use */
            REG32(MSTPCRA) |= MSTPA14;
    }
    irq_restore(psw);
}

/* AD0 is shared with stock RSSI and tone reads. Use the existing software
 * single-conversion mode. Never set its clock, priority or module-stop bit. */
static int adc_available(unsigned side)
{
    if (side > 1u) return 0;
    if (sampler_active && side == sampling_band) return 1;
    if (REG8(adc_route(side)) || (REG8(IER0C) & adc_enable(side))) return 0;
    if (side && ((REG32(MSTPCRA) & MSTPA23) || (REG8(AD0_IPR) & 0x0fu) ||
                 (REG8(AD0_ADCSR) & 0x60u) || (REG8(AD0_ADCSR + 1u) & 0xf3u)))
        return 0;
    return 1;
}

int aprsrx_rx_available(unsigned side) { return adc_available(side); }

static int hw_start(void)
{
    volatile struct rxblk *b = BLK;
    unsigned side = RX_BAND;
    unsigned fast = FAST_PACKET;
    uint32_t psw;

    if (sampler_active) hw_stop(0);
    if (!adc_available(side)) return 0;
    if (REG8(ISELR030) || (REG8(IER03) & 0x40u) ||
        (REG16(CMSTR1) & 1u) || (REG8(D2C + 7) & 1u) || (REG8(D3C + 7) & 1u))
        return 0;
    if (side) ad0_idle_channel = REG8(AD0_ADCSR) & 0x0fu;
    if (sampling_band != side || sampling_fast != fast) {
        afsk_change_modem(&D);
        acc_sum = acc_sq = 0;
        acc_min = 0xffffu; acc_max = acc_n = 0;
        b->lvl_min = b->lvl_max = b->lvl_mean = b->lvl_sd = 0;
        b->gate_state = 0;
    }
    sampling_band = (uint8_t)side;
    sampling_fast = (uint8_t)fast;
    b->adcsr = side ? ADCSR_B : ADCSR_A;

    /* DMAC2: ADC result (16-bit, fixed) -> ring (plus), reload all three */
    REG32(D2 + 0xC) = 0x00010100u;          /* SZSEL=16, DMOD=plus, SMOD=fixed */
    REG32(D2 + 0x0) = adc_data(side); REG32(D2R + 0x0) = adc_data(side);
    REG32(D2 + 0x4) = RING_ADDR;  REG32(D2R + 0x4) = RING_ADDR;
    REG32(D2 + 0x8) = RING_N * 2u; REG32(D2R + 0x8) = RING_N * 2u;
    REG32(D2C + 0) = 0x00000700u | adc_trigger(side); /* BRLOD|SRLOD|DRLOD */
    REG8(D2C + 4) = 1;                      /* DSCLR */
    REG8(D2C + 5) = 0;                      /* ECLR=0: keep DEN at block end */
    REG8(D2C + 6) = 0;                      /* DREQ=0 */

    /* DMAC3: rxblk.adcsr (8-bit, fixed) -> ADC control (fixed) */
    REG32(D3 + 0xC) = 0x00000000u;
    REG32(D3 + 0x0) = RXBLK_ADDR + 6u; REG32(D3R + 0x0) = RXBLK_ADDR + 6u;
    REG32(D3 + 0x4) = adc_csr(side);   REG32(D3R + 0x4) = adc_csr(side);
    REG32(D3 + 0x8) = CBC3_MAX;        REG32(D3R + 0x8) = CBC3_MAX;
    REG32(D3C + 0) = 0x00000703u;           /* reloads, DCTG=CMI2 */
    REG8(D3C + 4) = 1;
    REG8(D3C + 5) = 0;
    REG8(D3C + 6) = 0;

    REG8(D2C + 7) = 1;                      /* DEN */
    REG8(D3C + 7) = 1;
    REG8(DMSCNT) = (uint8_t)(REG8(DMSCNT) | 1u);

    psw = irq_off();
    REG8(IR030) = 0;
    REG8(adc_request(side)) = 0;
    REG8(ISELR030) = 2;                     /* -> DMAC only; IPR stays 0 */
    REG8(adc_route(side)) = 2;
    REG8(IER03) = (uint8_t)(REG8(IER03) | 0x40u);
    REG8(IER0C) = (uint8_t)(REG8(IER0C) | adc_enable(side));
    REG32(MSTPCRA) &= ~MSTPA14;
    irq_restore(psw);

    REG16(CMCR2) = CMCR_VAL;
    /* G3RUH: PCLK / 8 / 160 = 38400 samples/s. */
    REG16(CMCOR2) = fast ? 159u : CMCOR_VAL;
    REG16(CMCNT2) = 0;
    REG16(CMSTR1) = (uint16_t)(REG16(CMSTR1) | 1u);

    last_cbc = REG32(D3 + 0x8);
    ridx = (uint16_t)((REG32(D2 + 0x4) - RING_ADDR) / 2u);
    pend = 0;
    afsk_reset_link(&D);
    sampler_active = 1;
    return 1;
}

/* 0 = all ours, else a bit naming the first register stock changed */
static uint8_t hw_check(void)
{
    unsigned side = sampling_band;
    if (REG32(MSTPCRA) & MSTPA14) return 0x01;
    if (!sampler_active || !(REG16(CMSTR1) & 1u)) return 0x02;
    if ((REG16(CMCR2) & 0x43u) != CMCR_VAL) return 0x04;
    if (!(REG8(D2C + 7) & 1u) || !(REG8(D3C + 7) & 1u)) return 0x08;
    if (REG8(ISELR030) != 2 || REG8(adc_route(side)) != 2) return 0x10;
    if (!(REG8(IER03) & 0x40u) || !(REG8(IER0C) & adc_enable(side))) return 0x20;
    if (!(REG8(DMSCNT) & 1u)) return 0x40;
    if (side && ((REG32(MSTPCRA) & MSTPA23) || (REG8(AD0_IPR) & 0x0fu) ||
                 (REG8(AD0_ADCSR + 1u) & 0xf3u))) return 0x80;
    return 0;
}

/* Hardware really idle: no conversion trigger, neither DMA channel enabled. */
static int hw_stopped(void)
{
    return !(REG16(CMSTR1) & 1u) && !(REG8(D2C + 7) & 1u) && !(REG8(D3C + 7) & 1u);
}

#ifdef INTEGRATED_BUILD
/* A warm startup can stop CMT2 and clear BSS without resetting DMA.
 * Only reclaim the exact stopped-timer pair left by hw_start. Unknown
 * ownership or a running timer must still fail the coordinator stop. */
static void recover_sampler(void)
{
    uint32_t psw = irq_off();
    unsigned side = REG32(D2) == AD0_ADDRA;
    if (!(REG16(CMSTR1) & 1u) &&
        (REG8(D2C + 7) & 1u) && (REG8(D3C + 7) & 1u) &&
        REG32(D2C) == (0x700u | adc_trigger(side)) && REG32(D3C) == 0x703u &&
        REG32(D2) == adc_data(side) && REG32(D2R + 4) == RING_ADDR &&
        REG32(D3) == RXBLK_ADDR + 6u && REG32(D3 + 4) == adc_csr(side) &&
        REG8(ISELR030) == 2u && REG8(adc_route(side)) == 2u) {
        sampling_band = (uint8_t)side;
        hw_stop(0);
    }
    irq_restore(psw);
}
#endif

/* Receiver API for the coordinator (notes/APRS-SERVICE.md, target/service):
 * returns 1 only once the hardware is in the requested state. Disabling stops
 * the CMT trigger and both DMA channels (not CTL_HOLD) and drops a frame in
 * flight. Idempotent. */
int aprsrx_rx_set(unsigned enabled)
{
    if (enabled) {
        if (sampling_band == RX_BAND && sampling_fast == FAST_PACKET && !hw_check()) return 1;
        return hw_start() && hw_check() == 0;
    }
    if (sampler_active) {
        hw_stop(0);
        afsk_reset_link(&D);
        pend = 0;
    }
#ifdef INTEGRATED_BUILD
    else if (!hw_stopped()) recover_sampler();
#endif
    return hw_stopped();
}

static void drain(unsigned budget);
void aprsrx_rx_step(unsigned budget)
{
    volatile struct rxblk *b = BLK;
    uint8_t f = hw_check();
    if (f) { b->fault = f; b->state = ST_FAULT; return; }
    drain(budget);
    b->wr = D.wr; b->frames = D.st.frames;
    b->crc_bad = D.st.crc_bad; b->flags = D.st.flags;
}

static void level(uint16_t s)
{
    volatile struct rxblk *b = BLK;
    int32_t d = (int32_t)s - (int32_t)b->lvl_mean;
    if (s < acc_min) acc_min = s;
    if (s > acc_max) acc_max = s;
    acc_sum += s;
    acc_sq += d < 0 ? -d : d;               /* mean |deviation| */
    if (++acc_n == RING_N) {
        b->lvl_min = acc_min; b->lvl_max = acc_max;
        b->lvl_mean = (uint16_t)(acc_sum / (int32_t)RING_N);
        b->lvl_sd = (uint16_t)(acc_sq / (int32_t)RING_N);
        acc_sum = 0; acc_sq = 0; acc_n = 0; acc_min = 0xFFFF; acc_max = 0;
    }
}

#ifdef APRSRX_CAPTURE
static void capture(uint16_t s)
{
    volatile struct rxblk *b = BLK;
    int32_t d = (int32_t)s - (int32_t)b->lvl_mean, a = d < 0 ? -d : d;
    env16 += a * 16 - (env16 >> 5) * 1;     /* ~32-sample envelope, x16 -> scaled x512 */
    if (b->cap_state == 2) return;
    if (d > 127) d = 127;
    if (d < -128) d = -128;
    cap[b->cap_pos] = (uint8_t)(d + 128);
    b->cap_pos = (uint16_t)((b->cap_pos + 1u) & (CAP_N - 1u));
    if (b->cap_state == 0) {
        if ((env16 >> 9) > b->cap_thr && b->delivered > CAP_N) {
            b->cap_state = 1; cap_left = CAP_POST; b->cap_trig_env = (uint16_t)(env16 >> 5);
        }
    } else if (--cap_left == 0) {
        b->cap_state = 2; b->cap_count++;
    }
}
#endif

static void drain(unsigned budget)
{
    volatile struct rxblk *b = BLK;
    uint32_t cda = REG32(D2 + 0x4), cbc = REG32(D3 + 0x8), el;
    uint16_t widx, n, replay;

    if (cda < RING_ADDR || cda >= RING_ADDR + RING_N * 2u) { b->fault = 0x80; return; }
    widx = (uint16_t)((cda - RING_ADDR) / 2u);
    el = (last_cbc - cbc) & CBC3_MAX;       /* DMAC3 counts down once per CMT period */
    last_cbc = cbc;
    b->elapsed += el;
    n = (uint16_t)((widx - ridx) & (RING_N - 1u));
    /* lapped? leftover from a budgeted step plus what arrived since */
    if ((uint32_t)pend + el >= RING_N - 32u) {
        b->overruns++;
        ridx = widx;
        pend = 0;
        afsk_reset_link(&D);
        return;
    }
    if (n > b->max_backlog) b->max_backlog = n;
    replay = 0;
    if (b->gate_mode) {
        /* Squelch gate: only demodulate while this band reports busy, and when it
         * opens, replay the last GATE_PREROLL samples so the FIR history,
         * correlator window and DPLL see the flags that opened it. */
        uint8_t busy = (uint8_t)((busy_byte() >> 7) & 1u);
        b->busy_now = busy;
        if (busy && !b->gate_state) {
            ridx = (uint16_t)((widx - GATE_PREROLL) & (RING_N - 1u));
            replay = GATE_PREROLL;
            b->gate_skipped = b->gate_skipped > GATE_PREROLL
                              ? b->gate_skipped - GATE_PREROLL : 0;
            b->gate_opens++;
        } else if (!busy && b->gate_state) {
            afsk_reset_link(&D);            /* drop whatever was in flight */
        }
        b->gate_state = busy;
        if (!busy) {
            b->gate_skipped += n;
            ridx = widx;
            b->ridx = ridx; b->widx = widx;
            b->delivered += n;
            pend = 0;
            return;
        }
    }
    while (ridx != widx && budget) {
        budget--;
        uint16_t s = (uint16_t)(RING[ridx] & 0x3FFu);
        uint32_t wr0 = D.wr;
        uint16_t t0 = REG16(TPU0_TCNT), dt;
        if (sampling_fast) g3ruh_sample(&D, s);
        else afsk_sample(&D, s);
        dt = (uint16_t)(REG16(TPU0_TCNT) - t0);
        b->cyc_sum += dt;
        if (++b->cyc_n >= (1ul << 19)) {    /* keep the mean, never wrap the sum */
            b->cyc_sum >>= 1; b->cyc_n >>= 1;
        }
        if (dt > b->cyc_max) b->cyc_max = dt;
        level(s);
#ifdef APRSRX_CAPTURE
        capture(s);
#endif
        if (D.wr != wr0) {              /* a frame completed in this sample */
            b->busy_seen++;
            if (busy_byte() & 0x80u) b->busy_hits++;
        }
        ridx = (uint16_t)((ridx + 1u) & (RING_N - 1u));
        if (replay) replay--;                   /* already counted as skipped */
        else b->delivered++;
    }
    pend = (uint16_t)((widx - ridx) & (RING_N - 1u));
    b->ridx = ridx; b->widx = widx;
}

void aprsrx_init(void)
{
    volatile struct rxblk *b = BLK;

    if (!inited) {
#ifdef INTEGRATED_BUILD
        if (!sampler_active && !hw_stopped()) recover_sampler();
#endif
        afsk_init(&D);
        b->magic = RXBLK_MAGIC;
        b->ctl = CTL_RUN;
        b->state = ST_OFF;
        b->fault = 0;
        b->ticks = b->rearms = b->overruns = b->elapsed = b->delivered = 0;
        b->max_backlog = 0;
        b->frames_addr = (uint32_t)(uintptr_t)&D.slot[0];
#ifdef APRSRX_CAPTURE
        b->cap_addr = (uint32_t)&cap[0];
        b->cap_pos = 0; b->cap_state = 0; b->cap_thr = 14; b->cap_count = 0;
#else
        b->cap_addr = 0;
        b->cap_pos = 0; b->cap_state = CAP_UNBUILT; b->cap_thr = 0; b->cap_count = 0;
#endif
        b->lvl_min = 0; b->lvl_max = 0; b->lvl_mean = 0; b->lvl_sd = 0;
        b->cyc_sum = 0; b->cyc_max = 0; b->cyc_n = 0;
        b->gate_mode = 0;                       /* off unless the host sets it */
        b->busy_hits = 0; b->busy_seen = 0; b->busy_now = 0;
        b->gate_state = 0; b->gate_opens = 0; b->gate_skipped = 0;
        b->tx_stops = 0;
        inited = 1;
    }
}

void tick(void)
{
    volatile struct rxblk *b = BLK;
    uint8_t f;
    aprsrx_init();
    b->ticks++;

    if (b->ctl == CTL_STOP) {
        if (sampler_active) hw_stop(1);
        b->state = ST_OFF;
        return;
    }
    if (tx_active()) {                      /* stand down; never counted as a fault */
        if (b->state != ST_TX) {
            (void)aprsrx_rx_set(0);
            b->state = ST_TX;
            b->tx_stops++;
        }
        return;
    }
    if (REG8(TSTRB) & 0x08u) {              /* stock band-A tone ISR owns AD2 */
        if (b->state == ST_RUN || b->state == ST_HOLD) hw_stop(1);
        b->state = ST_BUSY;
        return;
    }
    if (b->state == ST_OFF || b->state == ST_BUSY || b->state == ST_FAULT || b->state == ST_TX) {
        b->state = hw_start() ? ST_RUN : ST_BUSY;
        return;
    }
    if (b->ctl == CTL_HOLD) {               /* freeze the ring for a host dump */
        if (b->state != ST_HOLD) { REG8(D2C + 7) = 0; b->state = ST_HOLD; }
        return;
    }
    if (b->state == ST_HOLD) {              /* resume after a dump */
        b->state = hw_start() ? ST_RUN : ST_BUSY;
        return;
    }
    f = hw_check();
    if (f) {
        b->fault = f;
        b->rearms++;
        if (!hw_start()) b->state = ST_BUSY;
        return;
    }
    drain(RING_N);
    b->wr = D.wr;
    b->frames = D.st.frames;
    b->crc_bad = D.st.crc_bad;
    b->flags = D.st.flags;
#ifdef APRSRX_CAPTURE
    b->env = (uint16_t)(env16 >> 5);
#endif
}
#endif

/* ---- version page: rows 4-6 ---- */
static void blank(uint8_t *row)
{
    unsigned i;
    for (i = 0; i < PAGE_COLS; i++) row[i] = ' ';
}

static unsigned dec(uint8_t *row, unsigned x, uint32_t v, unsigned digits)
{
    unsigned i;
    for (i = digits; i-- > 0;) {
        if (x + i < PAGE_COLS) row[x + i] = (uint8_t)('0' + v % 10u);
        v /= 10u;
    }
    return x + digits;
}

static void text(uint8_t *row, unsigned x, const char *s)
{
    while (*s && x < PAGE_COLS) row[x++] = (uint8_t)*s++;
}

void page(uint8_t *buf, struct overlay *o)
{
    static const char sig[] = "CPU M";
    static const char *const st[] = { "OFF ", "RUN ", "BUSY", "HOLD", "FLT ", "TX  " };
    const uint8_t *l1 = (const uint8_t *)buf + PAGE_HDR + PAGE_COLS + 7;
    volatile struct rxblk *b = BLK;
    const struct afsk_frame *f;
    uint8_t *row;
    unsigned i, x;

    (void)o;
    for (i = 0; i < 5; i++)
        if (l1[i] != (uint8_t)sig[i]) return;

    row = buf + PAGE_HDR + 4u * PAGE_COLS;
    blank(row);
    text(row, 0, "RX ");
    text(row, 3, st[b->state < 6 ? b->state : 4]);
    text(row, 8, "L"); dec(row, 9, b->lvl_mean, 4);
    text(row, 14, "D"); dec(row, 15, b->lvl_sd, 3);
    text(row, 19, "O"); dec(row, 20, b->overruns % 1000u, 3);

    row = buf + PAGE_HDR + 5u * PAGE_COLS;
    blank(row);
    text(row, 0, "PKT"); dec(row, 3, D.st.frames % 10000u, 4);
    text(row, 8, "BAD"); dec(row, 11, D.st.crc_bad % 10000u, 4);
    text(row, 16, "FL"); dec(row, 18, D.st.flags % 100000000u, 8);

    row = buf + PAGE_HDR + 6u * PAGE_COLS;
    blank(row);
    if (!D.wr) { text(row, 0, "no packet yet"); return; }
    f = &D.slot[(D.wr - 1u) % AFSK_SLOTS];
    if (f->len < 14u) return;
    text(row, 0, "LAST ");
    x = 5;
    for (i = 7; i < 13u && x < PAGE_COLS; i++) {       /* source callsign */
        uint8_t c = (uint8_t)(f->data[i] >> 1);
        if (c != ' ' && c >= 32 && c < 127) row[x++] = c;
    }
    if ((f->data[13] >> 1 & 0x0Fu) && x + 3 < PAGE_COLS) {
        row[x++] = '-';
        x = dec(row, x, (uint32_t)(f->data[13] >> 1 & 0x0Fu), (f->data[13] >> 1 & 0x0Fu) > 9u ? 2u : 1u);
    }
}
