#ifndef FBTEST_H
#define FBTEST_H
#include <stdint.h>

#define FB_W 320u
#define FB_H 128u
#define FB_BYTES (FB_W * FB_H / 8u)     /* 5,120: 16 pages x 320 column bytes */
#define FB_LINK 0x1000u                 /* head_fb.S window */
#define FB_CHUNK 320u                   /* one page per frame: head copies it in its USART ISR */
#define FB_MARK_OFFSET 0x43eu           /* "FB" in the display block */
#define FB_RUN_PASSES (30u * 1130u)     /* ~30 s of service passes */

enum { FB_IDLE = 0, FB_STREAM = 1, FB_DONE = 2 };

struct fbtest {                         /* read live with dbg.py peek */
    uint32_t passes, sent, frames, next;
    uint8_t state;
};
extern struct fbtest fbtest;

uint8_t fbtest_byte(unsigned page, unsigned x, unsigned k);
void tick(void);

#endif
