#include "sc_model.h"

#include <stdio.h>
#include <string.h>

static void set_cc(sc_midi_preset_t *p, uint8_t idx, const char *label,
                   uint8_t cc_num, uint8_t def_val, uint8_t bipolar) {
    if (idx >= SC_PRESET_MAX_CCS) return;
    snprintf(p->ccs[idx].label, SC_LABEL_MAX_LEN, "%s", label);
    p->ccs[idx].cc_num      = cc_num;
    p->ccs[idx].min_val     = 0;
    p->ccs[idx].max_val     = 127;
    p->ccs[idx].default_val = def_val;
    p->ccs[idx].bipolar     = bipolar;
}

static void init_default_gm_pads(sc_midi_preset_t *p, uint8_t drum_ch) {
    static const char *k_drum_names[16] = {
        "Kick",   "Rim",    "Snare",  "Clap",
        "LoTom",  "CHat",   "MidTom", "PedHat",
        "HiTom",  "OHat",   "Crash",  "Ride",
        "Perc1",  "Perc2",  "Cowbl",  "FX"
    };
    for (uint8_t i = 0; i < SC_PRESET_PAD_COUNT; ++i) {
        p->pads[i].note      = (uint8_t)(36u + i);
        p->pads[i].channel   = (i < 16u) ? drum_ch : 0xFFu;
        p->pads[i].color_idx = (uint8_t)(i % 8u);
        if (i < 16u) {
            snprintf(p->pads[i].label, SC_LABEL_MAX_LEN, "%s", k_drum_names[i]);
        } else {
            snprintf(p->pads[i].label, SC_LABEL_MAX_LEN, "Pad %u", (unsigned)(i + 1u));
        }
    }
}

void sc_preset_reset_slot(sc_midi_preset_t *preset, uint8_t slot_id) {
    if (!preset || slot_id >= SC_PRESET_SLOTS) return;
    memset(preset, 0, sizeof(*preset));
    preset->slot_id = slot_id;

    for (uint8_t t = 0; t < SC_MAX_TRACKS; ++t) {
        preset->default_channels[t] = t; /* MIDI Ch 1..8 */
    }

    if (slot_id == 0u) {
        /* Slot 1: M-VAVE FM-1 (Sloop Custom Firmware) */
        preset->is_factory = 1u;
        snprintf(preset->name, SC_NAME_MAX_LEN, "M-VAVE FM-1 Sloop");
        /* Tracks 1-3: Synths (Ch 1-3), Track 4: Drums (Ch 4 / remappable to Ch 10), Tracks 5-8: Ch 5-8 */
        preset->default_channels[0] = 0;
        preset->default_channels[1] = 1;
        preset->default_channels[2] = 2;
        preset->default_channels[3] = 3;

        preset->cc_count = 8;
        set_cc(preset, 0, "Bank Sel",  0,   0,  0);
        set_cc(preset, 1, "Mod Wheel", 1,   0,  0);
        set_cc(preset, 2, "Volume",    7,  100, 0);
        set_cc(preset, 3, "Pan",       10,  64, 1);
        set_cc(preset, 4, "Express",   11, 127, 0);
        set_cc(preset, 5, "Filter",    74,  64, 0);
        set_cc(preset, 6, "Reverb",    91,  32, 0);
        set_cc(preset, 7, "Drm Delay", 94,   0, 0);
        init_default_gm_pads(preset, 3u);
    } else if (slot_id == 1u) {
        /* Slot 2: M-VAVE FM-1 (Jiant Custom Firmware) */
        preset->is_factory = 1u;
        snprintf(preset->name, SC_NAME_MAX_LEN, "M-VAVE FM-1 Jiant");

        /* Jiant maps EDIT 1 / EDIT 2 sound-shaping macros to CC 16..23 */
        preset->cc_count = 10;
        set_cc(preset, 0, "Edit 1A",   16, 64, 0);
        set_cc(preset, 1, "Edit 1B",   17, 64, 0);
        set_cc(preset, 2, "Edit 1C",   18, 64, 0);
        set_cc(preset, 3, "Edit 1D",   19, 64, 0);
        set_cc(preset, 4, "Edit 2A",   20, 64, 0);
        set_cc(preset, 5, "Edit 2B",   21, 64, 0);
        set_cc(preset, 6, "Edit 2C",   22, 64, 0);
        set_cc(preset, 7, "Edit 2D",   23, 64, 0);
        set_cc(preset, 8, "Mod Wheel",  1,  0, 0);
        set_cc(preset, 9, "Volume",     7, 100, 0);
        init_default_gm_pads(preset, 9u); /* Standard Ch 10 */
    } else {
        /* Slots 3..8: 6 User-Configurable Preset Slots */
        preset->is_factory = 0u;
        snprintf(preset->name, SC_NAME_MAX_LEN, "User Preset %u", (unsigned)(slot_id - 1u));
        preset->cc_count = 6;
        set_cc(preset, 0, "Mod Wheel",  1,   0, 0);
        set_cc(preset, 1, "Volume",     7, 100, 0);
        set_cc(preset, 2, "Pan",       10,  64, 1);
        set_cc(preset, 3, "Resonance", 71,  64, 0);
        set_cc(preset, 4, "Cutoff",    74,  64, 0);
        set_cc(preset, 5, "Reverb",    91,  20, 0);
        init_default_gm_pads(preset, 9u);
    }
}

void sc_presets_init_defaults(sc_midi_preset_t presets[SC_PRESET_SLOTS]) {
    for (uint8_t i = 0; i < SC_PRESET_SLOTS; ++i) {
        sc_preset_reset_slot(&presets[i], i);
    }
}
