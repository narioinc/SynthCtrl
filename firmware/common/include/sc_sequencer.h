#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "sc_model.h"
#include "sc_protocol.h"
#include "sc_ringbuf.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SC_MAX_ACTIVE_VOICES 64u
#define SC_MAX_SONG_STEPS    64u

typedef enum {
    SC_SCALE_CHROMATIC = 0,
    SC_SCALE_MAJOR,
    SC_SCALE_MINOR,
    SC_SCALE_DORIAN,
    SC_SCALE_PHRYGIAN,
    SC_SCALE_LYDIAN,
    SC_SCALE_MIXOLYDIAN,
    SC_SCALE_HARM_MINOR,
    SC_SCALE_PENT_MAJOR,
    SC_SCALE_PENT_MINOR,
    SC_SCALE_BLUES,
    SC_SCALE_COUNT
} sc_scale_t;

typedef enum {
    SC_ARP_OFF = 0,
    SC_ARP_UP,
    SC_ARP_DOWN,
    SC_ARP_UP_DOWN,
    SC_ARP_RANDOM,
} sc_arp_mode_t;

typedef enum {
    SC_CLOCK_INTERNAL = 0,
    SC_CLOCK_EXTERNAL_USB,
} sc_clock_source_t;

#define SC_LFOS_PER_TRACK 2u

typedef enum {
    SC_LFO_OFF = 0,
    SC_LFO_SINE,
    SC_LFO_TRI,
    SC_LFO_SAW,
    SC_LFO_SQUARE,
    SC_LFO_SH,
} sc_lfo_wave_t;

typedef struct {
    uint8_t  enabled;
    uint8_t  wave;       /* sc_lfo_wave_t */
    uint8_t  cc_num;     /* 0..127 */
    uint8_t  depth;      /* 0..63 (+/- around offset) */
    uint8_t  offset;     /* 0..127 center value */
    uint16_t period_ticks; /* cycle length in 480 PPQN ticks (e.g. 1920 = 1 bar) */
    uint8_t  last_val;   /* duplicate suppression */
    uint8_t  sh_val;     /* latched S&H value */
} sc_midi_lfo_t;

typedef struct {
    uint8_t pattern_idx;
    uint8_t repeats;
    uint8_t mute_mask; /* bit 0..7 = track 0..7 muted */
} sc_song_row_t;

typedef struct {
    uint32_t off_tick;
    uint8_t  channel;
    uint8_t  pitch;
    uint8_t  active;
} sc_voice_slot_t;

typedef struct {
    uint32_t fire_tick;
    uint16_t gate_ticks;
    uint8_t  channel;
    uint8_t  pitch;
    uint8_t  velocity;
    uint8_t  active;
} sc_ratchet_slot_t;

typedef struct {
    sc_track_t        tracks[SC_MAX_TRACKS];
    sc_midi_preset_t  presets[SC_PRESET_SLOTS];
    sc_voice_slot_t   voices[SC_MAX_ACTIVE_VOICES];
    sc_ratchet_slot_t ratchets[SC_MAX_ACTIVE_VOICES];
    sc_song_row_t     song[SC_MAX_SONG_STEPS];

    uint8_t           last_cc_val[SC_MAX_TRACKS][SC_MAX_CC_LANES];
    sc_midi_lfo_t     lfos[SC_MAX_TRACKS][SC_LFOS_PER_TRACK];
    uint32_t          track_cycle[SC_MAX_TRACKS];
    uint32_t          prng_state;

    uint32_t          global_tick;
    uint16_t          bpm_x10;
    uint8_t           playing;
    uint8_t           recording;
    uint8_t           fill_active;
    uint8_t           song_mode;
    uint8_t           song_len;
    uint8_t           song_pos;
    uint8_t           song_rep_counter;
    uint8_t           active_pattern;
    uint8_t           queued_pattern;          /* 0xFF = none queued */
    uint8_t           pattern_change_pending;  /* 1 when host engine should swap active_pattern bank */
    uint8_t           active_preset_slot;
    uint8_t           clock_source;
    uint8_t           send_midi_clock;
    uint8_t           quantize_div_ticks; /* 0 = off, 120 = 1/16, 60 = 1/32 */
} sc_sequencer_t;

/** Initialize sequencer with 8 tracks (Ch 1-8) and 8 default MIDI preset slots. */
void sc_sequencer_init(sc_sequencer_t *seq);

/** Deterministic 480 PPQN tick step (zero heap allocation, safe for Core 1). */
void sc_sequencer_tick(sc_sequencer_t *seq, sc_midi_ring_t *out_ring);

/** Transport controls. */
void sc_sequencer_play(sc_sequencer_t *seq, sc_midi_ring_t *out_ring);
void sc_sequencer_stop(sc_sequencer_t *seq, sc_midi_ring_t *out_ring);
void sc_sequencer_continue(sc_sequencer_t *seq, sc_midi_ring_t *out_ring);
void sc_sequencer_set_fill(sc_sequencer_t *seq, bool active);

/** Emit CC 123 (All Notes Off) on all 16 MIDI channels and clear active voice slots. */
void sc_sequencer_panic(sc_sequencer_t *seq, sc_midi_ring_t *out_ring);

/** Configure a per-track BPM-synced MIDI LFO (works with any USB-MIDI synth CC). */
bool sc_sequencer_set_lfo(sc_sequencer_t *seq, uint8_t track_idx, uint8_t lfo_idx,
                          const sc_midi_lfo_t *cfg);

/** Note & CC editing APIs (zero heap allocation). */
int  sc_sequencer_add_note(sc_sequencer_t *seq, uint8_t track_idx, const sc_note_event_t *ev);
bool sc_sequencer_remove_note(sc_sequencer_t *seq, uint8_t track_idx, uint16_t note_idx);
void sc_sequencer_clear_track(sc_sequencer_t *seq, uint8_t track_idx);
bool sc_sequencer_set_cc_point(sc_sequencer_t *seq, uint8_t track_idx, uint8_t lane_idx,
                               uint8_t cc_num, uint32_t tick, uint8_t value, bool interpolate);

/** Live MIDI input (for recording with quantize + soft MIDI Thru). */
void sc_sequencer_handle_live_note_on(sc_sequencer_t *seq, uint8_t track_idx,
                                      uint8_t pitch, uint8_t velocity,
                                      sc_midi_ring_t *out_ring);

/** Euclidean rhythm generator (Bjorklund algorithm) onto a track/pitch. */
uint8_t sc_sequencer_generate_euclidean(sc_sequencer_t *seq, uint8_t track_idx,
                                        uint8_t pitch, uint8_t steps, uint8_t pulses,
                                        uint8_t rotation, uint8_t velocity, uint16_t gate_ticks);

/** Scale quantizer (snaps any MIDI note 0..127 into root + scale). */
uint8_t sc_sequencer_quantize_scale(uint8_t note, uint8_t root_pc, sc_scale_t scale);

/** Queue a pattern switch (immediate=true swaps now; false waits for next master bar wrap). */
void sc_sequencer_queue_pattern(sc_sequencer_t *seq, uint8_t pattern_idx, bool immediate);

/** Apply a preset slot (0..7) channel map to the 8 tracks. */
void sc_sequencer_apply_preset_slot(sc_sequencer_t *seq, uint8_t slot_id);

/** Status snapshot for C6 Web UI. */
sc_playhead_status_t sc_sequencer_get_status(const sc_sequencer_t *seq, bool usb_connected);

#ifdef __cplusplus
}
#endif
