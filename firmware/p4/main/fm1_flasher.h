#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "sc_protocol.h"
#include "sc_ringbuf.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize native ESP32-P4 FM-1 flasher with shared USB-MIDI TX & SysEx RX rings. */
void sc_fm1_flasher_init(sc_midi_ring_t *tx_ring, sc_midi_ring_t *sysex_rx_ring);

/** Handle SC_MSG_FM1_FLASH_START frames from C6. Returns true if consumed. */
bool sc_fm1_flasher_handle_frame(const sc_frame_header_t *hdr, const uint8_t *payload);

/** Returns true while native P4 FM-1 flashing owns the SysEx RX ring. */
bool sc_fm1_flasher_is_active(void);

#ifdef __cplusplus
}
#endif
