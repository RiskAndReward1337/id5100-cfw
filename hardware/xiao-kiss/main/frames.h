#pragma once
#include <stdint.h>

/* SCI4 carries SLIP-delimited AX.25 plus a fresh X.25 FCS, low byte first.
 * Only the phone-facing interface carries KISS (port zero, no FCS). */
enum { MAX_AX = 328, END = 0xc0, ESC = 0xdb, MAX_WIRE = 2 * (MAX_AX + 2) + 2 };
static inline uint16_t update_crc(uint16_t crc, uint8_t b) {
    crc ^= b;
    for (unsigned i = 0; i < 8; i++)
        crc = (crc >> 1) ^ ((crc & 1) ? 0x8408 : 0);
    return crc;
}
static inline unsigned stuff(uint8_t *out, unsigned n, uint8_t b) {
    if (b == END || b == ESC) {
        out[n++] = ESC;
        b = b == END ? 0xdc : 0xdd;
    }
    out[n++] = b;
    return n;
}
static inline unsigned encode(uint8_t *out, const volatile uint8_t *data, unsigned len, int kiss) {
    if (len < 16 || len > MAX_AX)
        return 0;
    unsigned n = 0;
    uint16_t crc = 0xffff;
    out[n++] = END;
    if (kiss)
        out[n++] = 0;
    for (unsigned i = 0; i < len; i++) {
        uint8_t b = data[i];
        if (!kiss)
            crc = update_crc(crc, b);
        n = stuff(out, n, b);
    }
    if (!kiss) {
        crc ^= 0xffff;
        n = stuff(out, n, (uint8_t)crc);
        n = stuff(out, n, crc >> 8);
    }
    out[n++] = END;
    return n;
}
struct parser {
    unsigned n, active, escape;
    uint16_t crc;
    uint8_t data[MAX_AX + 2];
};
static inline unsigned feed(struct parser *p, uint8_t b) {
    if (b == END) {
        unsigned len = p->active && !p->escape && p->n >= 18 && p->crc == 0xf0b8 ? p->n - 2 : 0;
        p->active = 1;
        p->n = p->escape = 0;
        p->crc = 0xffff;
        return len;
    }
    if (!p->active)
        return 0;
    if (p->escape) {
        p->escape = 0;
        if (b == 0xdc)
            b = END;
        else if (b == 0xdd)
            b = ESC;
        else {
            p->active = 0;
            return 0;
        }
    } else if (b == ESC) {
        p->escape = 1;
        return 0;
    }
    if (p->n >= sizeof p->data) {
        p->active = 0;
        return 0;
    }
    p->data[p->n++] = b;
    p->crc = update_crc(p->crc, b);
    return 0;
}
