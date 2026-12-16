#pragma once

#include <stdbool.h>
#include "sc_ringbuf.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Initialize ESP32-P4 USB Host MIDI class-compliant driver on Core 0.
 * Drains tx_ring -> USB Bulk OUT and pushes USB Bulk IN -> rx_ring.
 */
void sc_usb_midi_host_init(sc_midi_ring_t *tx_ring, sc_midi_ring_t *rx_ring);

/** Returns true when a class-compliant USB MIDI synth (e.g., M-VAVE FM-1) is active. */
bool sc_usb_midi_host_is_connected(void);

#ifdef __cplusplus
}
#endif
