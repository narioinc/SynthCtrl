#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "sc_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*sc_link_rx_cb_t)(const sc_frame_header_t *hdr, const uint8_t *payload);

/** Initialize Waveshare ESP32-P4 SDIO Host link to ESP32-C6 on Core 0. */
void sc_link_p4_init(sc_link_rx_cb_t on_rx);

/** Send an encoded SynthCtrl frame to ESP32-C6 over SDIO. */
bool sc_link_p4_send(sc_msg_type_t type, const void *payload, uint16_t payload_len);

/** Returns true once SDIO handshake with ESP32-C6 succeeds. */
bool sc_link_p4_is_ready(void);

#ifdef __cplusplus
}
#endif
