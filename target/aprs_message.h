/* Phone APRS messaging rules, without hardware access (host-tested in
 * test_aprs_message.c; used by beacon_run.c). See target/link_msg.h. */
#ifndef APRS_MESSAGE_H
#define APRS_MESSAGE_H
#include <stdint.h>
#include "aprs_packet.h"
#include "link_msg.h"

#define APRS_MESSAGE_INFO_MAX (1u + 9u + 1u + LINK_MSG_TEXT_MAX + 1u + LINK_MSG_ID_MAX)

/* LINK_MSG_OK, or why the request is refused. On OK, *source is the frame's
 * source: the phone's SSID on this station's own base call. */
unsigned aprs_message_validate(const struct link_msg_req *r, const struct aprs_call *station,
                               struct aprs_call *source);
/* ":ADDRESSEE:text{id" or ":ADDRESSEE:ackid" for a validated request. */
unsigned aprs_message_info(const struct link_msg_req *r, uint8_t *info);
/* Validate, then build the frame with the station's tocall and path. */
int aprs_message_build(const struct link_msg_req *r, const struct aprs_config *station,
                       struct aprs_packet *out);
uint32_t aprs_message_hash(const struct link_msg_req *r);
uint16_t aprs_message_crc(const struct link_msg_req *r);

/* Gate state lives in struct link_msg_state; times are qualified ms. */
void aprs_message_gate_reset(struct link_msg_state *s, uint32_t now);
int aprs_message_authorized(const struct link_msg_state *s, uint32_t now);
/* LINK_MSG_OK (and a token is spent), LINK_MSG_DUPLICATE or LINK_MSG_RATE. */
unsigned aprs_message_admit(struct link_msg_state *s, uint32_t hash, uint32_t now);
void aprs_message_remember(struct link_msg_state *s, uint32_t hash, uint32_t now);
void aprs_message_forget(struct link_msg_state *s, uint32_t hash);
#endif
