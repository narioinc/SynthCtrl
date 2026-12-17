#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "sc_model.h"
#include "sc_protocol.h"
#include "sc_ringbuf.h"
#include "sc_sequencer.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize the Core 1 real-time 8-track sequencer wrapper with 480 PPQN gptimer. */
void sc_seq_init(sc_midi_ring_t *tx_ring, sc_midi_ring_t *rx_ring, sc_midi_ring_t *sysex_rx_ring);

/** Thread-safe command dispatcher for frames arriving from ESP32-C6. */
void sc_seq_dispatch_frame(const sc_frame_header_t *hdr, const uint8_t *payload);

/** Transport & tempo controls. */
void sc_seq_play(void);
void sc_seq_stop(void);
void sc_seq_set_bpm_x10(uint16_t bpm_x10);

/** Status snapshot for ESP32-C6 UI. */
sc_playhead_status_t sc_seq_get_status(bool usb_connected);

/** Direct access to the underlying sequencer state (for persistence on Core 0). */
sc_sequencer_t *sc_seq_get_engine(void);

#ifdef __cplusplus
}
#endif
