#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Core Sequencer Constants */
#define SC_PPQN                 480u
#define SC_TICKS_PER_16TH       (SC_PPQN / 4u) /* 120 ticks per 16th-note step */
#define SC_MAX_TRACKS           8u             /* 8 independent tracks (1 MIDI ch each) */
#define SC_MAX_PATTERNS         64u
#define SC_MAX_STEPS            128u
#define SC_MAX_NOTES_PER_TRACK  256u           /* Polyphonic chords + complex piano roll lines */
#define SC_MAX_CC_LANES         4u
#define SC_MAX_CC_POINTS        64u

/* 8-Slot Synth Mapping Preset Constants */
#define SC_PRESET_SLOTS         8u             /* Slot 0: Sloop, Slot 1: Jiant, Slots 2-7: User */
#define SC_PRESET_MAX_CCS       16u
#define SC_PRESET_PAD_COUNT     64u            /* 8x8 Pad Matrix */
#define SC_NAME_MAX_LEN         24u
#define SC_LABEL_MAX_LEN        12u

typedef enum {
    SC_VIEW_PIANO_ROLL = 0,
    SC_VIEW_PAD_8X8    = 1,
} sc_track_view_t;

typedef enum {
    SC_COND_ALWAYS = 0,
    SC_COND_1_OF_2,
    SC_COND_2_OF_2,
    SC_COND_1_OF_4,
    SC_COND_2_OF_4,
    SC_COND_3_OF_4,
    SC_COND_4_OF_4,
    SC_COND_FIRST,
    SC_COND_FILL,
    SC_COND_NOT_FILL,
} sc_trig_cond_t;

typedef enum {
    SC_CLK_DIV_1_4   = 0,
    SC_CLK_DIV_1_8,
    SC_CLK_DIV_1_8T,
    SC_CLK_DIV_1_16,
    SC_CLK_DIV_1_16T,
    SC_CLK_DIV_1_32,
    SC_CLK_DIV_2X,
} sc_clk_div_t;

typedef struct {
    uint32_t start_tick;   /* Position in ticks relative to pattern start (0 .. length*120 - 1) */
    uint16_t gate_ticks;   /* Note duration in ticks (supports ties/legato & chords) */
    int8_t   micro_offset; /* Fine microtiming offset (-60 .. +60 ticks) */
    uint8_t  pitch;        /* MIDI note 0..127 */
    uint8_t  velocity;     /* MIDI velocity 1..127 */
    uint8_t  probability;  /* 0..100% */
    uint8_t  ratchet;      /* 1..8 retrigs */
    uint8_t  condition;    /* sc_trig_cond_t */
    uint8_t  active;       /* 1 = valid slot, 0 = free */
} sc_note_event_t;

typedef struct {
    uint32_t tick;
    uint8_t  value;        /* 0..127 */
    uint8_t  interpolate;  /* 0 = stepped parameter lock, 1 = smooth linear ramp */
} sc_cc_point_t;

typedef struct {
    uint8_t       cc_num;
    uint8_t       enabled;
    uint16_t      point_count;
    sc_cc_point_t points[SC_MAX_CC_POINTS];
} sc_cc_lane_t;

typedef struct {
    uint8_t         track_id;      /* 0..7 */
    uint8_t         midi_channel;  /* 0..15 (MIDI Ch 1..16; default = track_id) */
    uint8_t         default_view;  /* sc_track_view_t (Piano Roll or 8x8 Pads) */
    uint8_t         preset_slot;   /* 0..7 active MIDI mapping preset slot */
    uint8_t         muted;
    uint8_t         solo;
    uint8_t         length_steps;  /* 1..128 (polymetric per track) */
    uint8_t         clk_div;       /* sc_clk_div_t */
    uint8_t         swing_pct;     /* 50..75 */
    uint8_t         program_num;   /* 0..127 (0xFF = none) */
    uint8_t         bank_msb;      /* CC 0 (0xFF = none) */
    uint8_t         bank_lsb;      /* CC 32 (0xFF = none) */
    uint16_t        note_count;
    sc_note_event_t notes[SC_MAX_NOTES_PER_TRACK];
    sc_cc_lane_t    cc_lanes[SC_MAX_CC_LANES];
} sc_track_t;

/* 8-Slot Synth Mapping Preset Structures */
typedef struct {
    char    label[SC_LABEL_MAX_LEN];
    uint8_t cc_num;
    uint8_t min_val;
    uint8_t max_val;
    uint8_t default_val;
    uint8_t bipolar;
} sc_cc_def_t;

typedef struct {
    char    label[SC_LABEL_MAX_LEN];
    uint8_t note;
    uint8_t channel; /* 0..15, or 0xFF to inherit track channel */
    uint8_t color_idx;
} sc_pad_def_t;

typedef struct {
    uint8_t      slot_id; /* 0..7 */
    uint8_t      is_factory;
    char         name[SC_NAME_MAX_LEN];
    uint8_t      default_channels[SC_MAX_TRACKS];
    uint8_t      cc_count;
    sc_cc_def_t  ccs[SC_PRESET_MAX_CCS];
    sc_pad_def_t pads[SC_PRESET_PAD_COUNT];
} sc_midi_preset_t;

/** Populate all 8 preset slots with factory defaults (Slot 0: Sloop, Slot 1: Jiant, Slots 2-7: User). */
void sc_presets_init_defaults(sc_midi_preset_t presets[SC_PRESET_SLOTS]);

/** Reset a single preset slot (0..7) to its factory default. */
void sc_preset_reset_slot(sc_midi_preset_t *preset, uint8_t slot_id);

#ifdef __cplusplus
}
#endif
