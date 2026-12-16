#ifndef FBTEST_H
#define FBTEST_H
#include <stdint.h>
#include "../../ui/fbz.h"

#define FB_W FBZ_W
#define FB_H 128u
#define FB_BYTES FBZ_BYTES
#define FB_RUN_PASSES (30u * 1130u)     /* service passes: ~1 min at the measured ~560/s */

enum { FB_IDLE = 0, FB_STREAM = 1, FB_DONE = 2 };

struct fbtest {                         /* read live with dbg.py peek: big-endian words */
    uint32_t passes, sent, updates, wire;   /* frames, whole screens shown, frame bytes */
    uint32_t wait_busy, wait_dirty;     /* sends held: transfer in flight / stock pending */
    uint8_t state;
};
extern struct fbtest fbtest;

uint8_t fbtest_byte(unsigned page, unsigned x, unsigned k);
void tick(void);

#endif
