/* Copy to local_config.h (gitignored) and fill in. The build fails without it. */
#pragma once
#define WIFI_SSID "your-ssid"
#define WIFI_PSK "your-wpa2-passphrase"
#define OTA_TOKEN "long-random-string" /* sent as X-Token to POST /api/ota */
/* Phone -> radio APRS messages (notes/LINK.md "Phone messaging"). 0 = phone writes
 * are discarded. 1 = addressed messages/acks are offered to MAIN, which still
 * refuses them unless the radio was locally authorized ('M', 30 minutes). */
#define PHONE_MSG_TX 0
