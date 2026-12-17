#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "sc_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Mount the onboard MicroSD (TF) card at /sdcard and create /sdcard/fm1/. */
void sc_sd_init(void);

/** Returns true when a FAT32 MicroSD card is mounted and ready. */
bool sc_sd_is_mounted(void);

/** Handle SC_MSG_SD_* frames arriving over SDIO from ESP32-C6. */
bool sc_sd_handle_frame(const sc_frame_header_t *hdr, const uint8_t *payload);

#ifdef __cplusplus
}
#endif
