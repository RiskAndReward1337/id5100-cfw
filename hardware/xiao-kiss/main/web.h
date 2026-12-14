#pragma once
#include <stdint.h>
/* web.c: Wi-Fi station, heard-frame ring, web UI and OTA. */
void web_start(void);
void web_frame(const uint8_t *ax, unsigned len); /* one CRC-checked AX.25 frame, no FCS */
struct link_rx;
struct pout;
void web_phone_msg(const struct pout *o, unsigned dropped, int enabled); /* phone_msg.h counters */
void web_head(const struct link_rx *r);       /* display commit: snapshot the published block */
void web_link_stats(const struct link_rx *r); /* radio-side link counters */
/* bridge.c */
int bridge_subscribed(void);

void web_receipt(const struct link_rx *r);
