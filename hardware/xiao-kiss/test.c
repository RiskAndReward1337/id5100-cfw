#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "main/frames.h"

static unsigned decode(struct parser *p, uint8_t *src, unsigned len) {
    for (unsigned i = 0; i + 1 < len; i++)
        assert(!feed(p, src[i]));
    return feed(p, src[len - 1]);
}
int main(void) {
    uint8_t wire[MAX_WIRE], kiss[MAX_WIRE], data[MAX_AX];
    struct parser parser = {0};
    uint16_t crc = 0xffff;
    for (int i = 0; i < 9; i++)
        crc = update_crc(crc, "123456789"[i]);
    crc ^= 0xffff;
    assert(crc == 0x906e);
    for (unsigned i = 0; i < MAX_AX; i++)
        data[i] = (i % 2) ? END : ESC;
    for (unsigned len = 16; len <= MAX_AX; len++) {
        unsigned n = encode(wire, data, len, 0);
        assert(decode(&parser, wire, n) == len);
        assert(!memcmp(parser.data, data, len));
        assert(encode(kiss, parser.data, len, 1) == len * 2 + 3);
        assert(kiss[0] == END && !kiss[1] && kiss[2] == ESC && kiss[3] == 0xdd && kiss[4] == ESC &&
               kiss[5] == 0xdc && kiss[2 * len + 2] == END);
        wire[2] ^= 1;
        assert(!decode(&parser, wire, n));
    }
    assert(!encode(wire, data, 329, 0) && !encode(wire, data, 15, 0));
    for (int i = 0; i < 500; i++)
        assert(!feed(&parser, 42));
    assert(!feed(&parser, END));
    uint8_t bad[] = {END, ESC, 0, END};
    assert(!decode(&parser, bad, sizeof bad));
    puts("PASS: framing, CRC, bounds");
}
