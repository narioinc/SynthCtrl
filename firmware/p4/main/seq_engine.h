#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "sc_model.h"
#include "sc_ringbuf.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize the real-time 8-track sequencer engine on Core 1 with 480 PPQN gptimer. */
void sc_seq_init(sc_midi_ring_t *tx_ring);

/** Transport controls (lock-free / atomic). */
void sc_seq_play(void);
void sc_seq_stop(void);
void sc_seq_set_bpm_x10(uint16_t bpm_x10);

/** Accessor for status snapshots sent to ESP32-C6 UI. */
sc_playhead_status_t sc_seq_get_status(void);

/** Accessor for the 8-slot MIDI mapping presets. */
sc_midi_preset_t *sc_seq_get_presets(void);

#ifdef __cplusplus
}
#endif
