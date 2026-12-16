#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "sc_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Handle OTA streaming protocol frames (SC_MSG_OTA_*) received over SDIO from ESP32-C6.
 * Returns true if the frame was an OTA frame and handled.
 */
bool sc_p4_ota_handle_frame(const sc_frame_header_t *hdr, const uint8_t *payload);

#ifdef __cplusplus
}
#endif
