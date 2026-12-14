#ifndef G3RUH_BASEBAND_H
#define G3RUH_BASEBAND_H
#include "aprs_packet.h"

/* Offline 9600-baud exciter. Sixteen signed samples per symbol at the
 * existing 153600 Hz sample clock. No hardware or TX dispatch here. */
struct g3ruh_source {
    const struct aprs_packet *packet;
    uint32_t history;
    unsigned symbol, sample;
    int32_t first, second;
};
int g3ruh_begin(struct g3ruh_source *s,const struct aprs_packet *p);
int g3ruh_next(struct g3ruh_source *s,int16_t *out);
#endif
