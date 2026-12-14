#include "g3ruh_baseband.h"

int g3ruh_begin(struct g3ruh_source *s,const struct aprs_packet *p)
{
    s->packet=0;
    if (!p || p->verdict!=APRS_ALLOWED || p->manual || !p->symbol_count ||
        p->symbol_count>APRS_SYMBOL_MAX || p->frame_len<18 || p->frame_len>APRS_FRAME_MAX) return 0;
    unsigned n=p->frame_len-2;
    if (aprs_crc16(p->frame,n)!=(uint16_t)(p->frame[n]|p->frame[n+1]<<8)) return 0;
    s->packet=p;
    s->history=s->symbol=s->sample=0;
    s->first=s->second=0;
    return 1;
}

int g3ruh_next(struct g3ruh_source *s,int16_t *out)
{
    if (!s->packet || s->symbol>=s->packet->symbol_count) return 0;
    if (!s->sample) {
        unsigned level=(s->packet->packed[s->symbol>>3]>>(s->symbol&7))&1u;
        unsigned bit=(level^(s->history>>11)^(s->history>>16))&1u;
        s->history=(s->history<<1)|bit;
    }
    /* Two one-pole sections smooth NRZ edges. RF deviation, occupied
     * bandwidth and the radio's analog response are unmeasured. */
    int target=(s->history&1u)?20000:-20000;
    s->first+=(target-s->first)/3;
    s->second+=(s->first-s->second)/3;
    *out=(int16_t)s->second;
    if (++s->sample==16) { ++s->symbol; s->sample=0; }
    return 1;
}
