#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "sc_model.h"
#include "sc_sequencer.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SC_PROJECT_SLOTS 8u

/** Initialize NVS storage on P4 Core 0 and load any saved 8-slot MIDI presets. */
void sc_store_init(sc_midi_preset_t presets[SC_PRESET_SLOTS]);

/** Save a single MIDI preset slot (0..7) to P4 flash. */
bool sc_store_save_preset(uint8_t slot_id, const sc_midi_preset_t *preset);

/** Save full project snapshot (tracks, CCs, LFOs, song, BPM) to MicroSD or P4 storage flash. */
bool sc_store_save_project(uint8_t slot_id, const sc_sequencer_t *seq);

/** Load full project snapshot from MicroSD or P4 storage flash. */
bool sc_store_load_project(uint8_t slot_id, sc_sequencer_t *seq);

#ifdef __cplusplus
}
#endif
