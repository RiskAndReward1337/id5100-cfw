#pragma once
#include <stdint.h>
/* web.c: Wi-Fi station, heard-frame ring, web UI and OTA. */
void web_start(void);
void web_frame(const uint8_t *ax, unsigned len); /* one CRC-checked AX.25 frame, no FCS */
/* bridge.c */
int bridge_subscribed(void);
