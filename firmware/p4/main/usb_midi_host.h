#pragma once

#include <stdbool.h>
#include "sc_ringbuf.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize ESP32-P4 USB Host MIDI stack on Core 0 and start draining tx_ring. */
void sc_usb_midi_host_init(sc_midi_ring_t *tx_ring);

/** Returns true when a class-compliant USB MIDI device (e.g. M-VAVE FM-1) is enumerated. */
bool sc_usb_midi_host_is_connected(void);

#ifdef __cplusplus
}
#endif
