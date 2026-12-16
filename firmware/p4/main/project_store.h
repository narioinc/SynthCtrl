#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "sc_model.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize NVS storage on P4 Core 0 and load any saved 8-slot MIDI presets. */
void sc_store_init(sc_midi_preset_t presets[SC_PRESET_SLOTS]);

/** Save a single MIDI preset slot (0..7) to P4 flash. */
bool sc_store_save_preset(uint8_t slot_id, const sc_midi_preset_t *preset);

#ifdef __cplusplus
}
#endif
