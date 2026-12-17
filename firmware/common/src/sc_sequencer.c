#include "sc_sequencer.h"

#include <string.h>

/* Fast deterministic xorshift32 PRNG (no locks, no libc overhead in real-time Core 1 loop) */
static inline uint32_t xorshift32(uint32_t *state) {
    uint32_t x = *state;
    if (x == 0u) x = 0x53435452u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static inline uint32_t clk_div_step_ticks(sc_clk_div_t div) {
    switch (div) {
        case SC_CLK_DIV_1_4:   return 480u;
        case SC_CLK_DIV_1_8:   return 240u;
        case SC_CLK_DIV_1_8T:  return 160u;
        case SC_CLK_DIV_1_16:  return 120u;
        case SC_CLK_DIV_1_16T: return 80u;
        case SC_CLK_DIV_1_32:  return 60u;
        case SC_CLK_DIV_2X:    return 60u;
        default:               return 120u;
    }
}

static inline bool eval_condition(uint8_t cond, uint32_t cycle, bool fill_active) {
    switch ((sc_trig_cond_t)cond) {
        case SC_COND_ALWAYS:   return true;
        case SC_COND_1_OF_2:   return (cycle % 2u) == 0u;
        case SC_COND_2_OF_2:   return (cycle % 2u) == 1u;
        case SC_COND_1_OF_4:   return (cycle % 4u) == 0u;
        case SC_COND_2_OF_4:   return (cycle % 4u) == 1u;
        case SC_COND_3_OF_4:   return (cycle % 4u) == 2u;
        case SC_COND_4_OF_4:   return (cycle % 4u) == 3u;
        case SC_COND_FIRST:    return cycle == 0u;
        case SC_COND_FILL:     return fill_active;
        case SC_COND_NOT_FILL: return !fill_active;
        default:               return true;
    }
}

static inline void schedule_voice_off(sc_sequencer_t *seq, uint8_t ch, uint8_t pitch, uint32_t off_tick) {
    /* Refresh existing active voice on same channel+pitch if retriggered */
    for (uint32_t i = 0; i < SC_MAX_ACTIVE_VOICES; ++i) {
        if (seq->voices[i].active && seq->voices[i].channel == ch && seq->voices[i].pitch == pitch) {
            seq->voices[i].off_tick = off_tick;
            return;
        }
    }
    for (uint32_t i = 0; i < SC_MAX_ACTIVE_VOICES; ++i) {
        if (!seq->voices[i].active) {
            seq->voices[i].channel  = ch;
            seq->voices[i].pitch    = pitch;
            seq->voices[i].off_tick = off_tick;
            seq->voices[i].active   = 1u;
            return;
        }
    }
}

static inline void schedule_ratchet(sc_sequencer_t *seq, uint8_t ch, uint8_t pitch,
                                    uint8_t vel, uint32_t fire_tick, uint16_t gate_ticks) {
    for (uint32_t i = 0; i < SC_MAX_ACTIVE_VOICES; ++i) {
        if (!seq->ratchets[i].active) {
            seq->ratchets[i].channel    = ch;
            seq->ratchets[i].pitch      = pitch;
            seq->ratchets[i].velocity   = vel;
            seq->ratchets[i].fire_tick  = fire_tick;
            seq->ratchets[i].gate_ticks = gate_ticks;
            seq->ratchets[i].active     = 1u;
            return;
        }
    }
}

static void flush_all_notes_off(sc_sequencer_t *seq, sc_midi_ring_t *out_ring) {
    for (uint32_t i = 0; i < SC_MAX_ACTIVE_VOICES; ++i) {
        if (seq->voices[i].active) {
            if (out_ring) {
                uint8_t st = (uint8_t)(0x80u | (seq->voices[i].channel & 0x0Fu));
                sc_midi_ring_push(out_ring, sc_midi_make_3b(0, st, seq->voices[i].pitch, 0u));
            }
            seq->voices[i].active = 0u;
        }
        seq->ratchets[i].active = 0u;
    }
}

static void eval_cc_lanes(sc_sequencer_t *seq, uint8_t t, uint32_t local_tick,
                          uint32_t track_len_ticks, sc_midi_ring_t *out_ring) {
    const sc_track_t *trk = &seq->tracks[t];
    for (uint8_t l = 0; l < SC_MAX_CC_LANES; ++l) {
        const sc_cc_lane_t *lane = &trk->cc_lanes[l];
        if (!lane->enabled || lane->point_count == 0u) continue;

        /* Find surrounding points (points kept sorted by tick) */
        int prev_idx = -1;
        int next_idx = -1;
        for (uint16_t i = 0; i < lane->point_count; ++i) {
            if (lane->points[i].tick <= local_tick) {
                prev_idx = (int)i;
            } else {
                next_idx = (int)i;
                break;
            }
        }
        if (prev_idx < 0) continue;

        const sc_cc_point_t *p0 = &lane->points[prev_idx];
        uint8_t val = p0->value;

        if (p0->interpolate && next_idx >= 0) {
            const sc_cc_point_t *p1 = &lane->points[next_idx];
            uint32_t span = p1->tick - p0->tick;
            if (span > 0u) {
                uint32_t elapsed = local_tick - p0->tick;
                int32_t dv = (int32_t)p1->value - (int32_t)p0->value;
                int32_t interp = (int32_t)p0->value + (dv * (int32_t)elapsed) / (int32_t)span;
                if (interp < 0) interp = 0;
                if (interp > 127) interp = 127;
                val = (uint8_t)interp;
            }
        } else if (!p0->interpolate && p0->tick != local_tick) {
            continue;
        }
        (void)track_len_ticks;

        if (val != seq->last_cc_val[t][l]) {
            seq->last_cc_val[t][l] = val;
            uint8_t st = (uint8_t)(0xB0u | (trk->midi_channel & 0x0Fu));
            sc_midi_ring_push(out_ring, sc_midi_make_3b(0, st, lane->cc_num & 0x7Fu, val));
        }
    }
}

void sc_sequencer_init(sc_sequencer_t *seq) {
    memset(seq, 0, sizeof(*seq));
    sc_presets_init_defaults(seq->presets);
    seq->prng_state        = 0x53435452u;
    seq->bpm_x10           = 1200u; /* 120.0 BPM */
    seq->queued_pattern    = 0xFFu;
    seq->send_midi_clock   = 1u;
    seq->quantize_div_ticks = SC_TICKS_PER_16TH;

    memset(seq->last_cc_val, 0xFF, sizeof(seq->last_cc_val));

    for (uint8_t t = 0; t < SC_MAX_TRACKS; ++t) {
        seq->tracks[t].track_id     = t;
        seq->tracks[t].midi_channel = t; /* MIDI Ch 1..8 */
        seq->tracks[t].default_view = (t == 3u) ? SC_VIEW_PAD_8X8 : SC_VIEW_PIANO_ROLL;
        seq->tracks[t].preset_slot  = 0u; /* Slot 1: M-VAVE FM-1 Sloop */
        seq->tracks[t].length_steps = 16u;
        seq->tracks[t].clk_div      = SC_CLK_DIV_1_16;
        seq->tracks[t].swing_pct    = 50u;
        seq->tracks[t].program_num  = 0xFFu;
        seq->tracks[t].bank_msb     = 0xFFu;
        seq->tracks[t].bank_lsb     = 0xFFu;
    }
}

void sc_sequencer_play(sc_sequencer_t *seq, sc_midi_ring_t *out_ring) {
    seq->global_tick = 0u;
    seq->song_pos = 0u;
    seq->song_rep_counter = 0u;
    memset(seq->track_cycle, 0, sizeof(seq->track_cycle));
    memset(seq->last_cc_val, 0xFF, sizeof(seq->last_cc_val));
    if (out_ring && seq->send_midi_clock) {
        sc_usb_midi_pkt_t start_pkt = { .cin_cable = 0x0Fu, .midi = { 0xFAu, 0u, 0u } };
        sc_midi_ring_push(out_ring, start_pkt);
    }
    seq->playing = 1u;
}

void sc_sequencer_continue(sc_sequencer_t *seq, sc_midi_ring_t *out_ring) {
    if (out_ring && seq->send_midi_clock) {
        sc_usb_midi_pkt_t cont_pkt = { .cin_cable = 0x0Fu, .midi = { 0xFBu, 0u, 0u } };
        sc_midi_ring_push(out_ring, cont_pkt);
    }
    seq->playing = 1u;
}

void sc_sequencer_stop(sc_sequencer_t *seq, sc_midi_ring_t *out_ring) {
    seq->playing = 0u;
    flush_all_notes_off(seq, out_ring);
    if (out_ring && seq->send_midi_clock) {
        sc_usb_midi_pkt_t stop_pkt = { .cin_cable = 0x0Fu, .midi = { 0xFCu, 0u, 0u } };
        sc_midi_ring_push(out_ring, stop_pkt);
    }
}

void sc_sequencer_set_fill(sc_sequencer_t *seq, bool active) {
    seq->fill_active = active ? 1u : 0u;
}

void sc_sequencer_panic(sc_sequencer_t *seq, sc_midi_ring_t *out_ring) {
    flush_all_notes_off(seq, out_ring);
    if (!out_ring) return;
    for (uint8_t ch = 0; ch < 16u; ++ch) {
        uint8_t st = (uint8_t)(0xB0u | ch);
        sc_midi_ring_push(out_ring, sc_midi_make_3b(0, st, 123u, 0u)); /* All Notes Off */
    }
}

bool sc_sequencer_set_lfo(sc_sequencer_t *seq, uint8_t track_idx, uint8_t lfo_idx,
                          const sc_midi_lfo_t *cfg) {
    if (!seq || !cfg || track_idx >= SC_MAX_TRACKS || lfo_idx >= SC_LFOS_PER_TRACK) return false;
    seq->lfos[track_idx][lfo_idx] = *cfg;
    seq->lfos[track_idx][lfo_idx].last_val = 0xFFu;
    if (seq->lfos[track_idx][lfo_idx].period_ticks == 0u) {
        seq->lfos[track_idx][lfo_idx].period_ticks = 1920u; /* 1 bar default */
    }
    return true;
}

/* 32-step integer sine LUT (-64 .. +64) — zero float math in Core 1 real-time tick */
static const int8_t k_sine_lut[32] = {
      0,  12,  24,  36,  45,  53,  59,  63,
     64,  63,  59,  53,  45,  36,  24,  12,
      0, -12, -24, -36, -45, -53, -59, -63,
    -64, -63, -59, -53, -45, -36, -24, -12
};

static void eval_midi_lfos(sc_sequencer_t *seq, uint8_t t, uint32_t tick, sc_midi_ring_t *out_ring) {
    /* Evaluate every 10 ticks (48 Hz @ 120 BPM) to keep USB-MIDI bandwidth silky smooth */
    if ((tick % 10u) != 0u) return;
    const sc_track_t *trk = &seq->tracks[t];
    for (uint8_t i = 0; i < SC_LFOS_PER_TRACK; ++i) {
        sc_midi_lfo_t *lfo = &seq->lfos[t][i];
        if (!lfo->enabled || lfo->wave == SC_LFO_OFF || lfo->period_ticks == 0u) continue;
        uint32_t phase = (tick % lfo->period_ticks) * 32u / lfo->period_ticks;
        int32_t bipolar = 0; /* -64 .. +64 */
        switch ((sc_lfo_wave_t)lfo->wave) {
            case SC_LFO_SINE:
                bipolar = k_sine_lut[phase & 31u];
                break;
            case SC_LFO_TRI:
                bipolar = (phase < 16u) ? (-64 + (int32_t)phase * 8) : (64 - (int32_t)(phase - 16u) * 8);
                break;
            case SC_LFO_SAW:
                bipolar = -64 + (int32_t)phase * 4;
                break;
            case SC_LFO_SQUARE:
                bipolar = (phase < 16u) ? 64 : -64;
                break;
            case SC_LFO_SH:
                if (phase == 0u) {
                    lfo->sh_val = (uint8_t)(xorshift32(&seq->prng_state) & 0x7Fu);
                }
                bipolar = (int32_t)lfo->sh_val - 64;
                break;
            default:
                continue;
        }
        int32_t val = (int32_t)lfo->offset + (bipolar * (int32_t)lfo->depth) / 64;
        if (val < 0) val = 0;
        if (val > 127) val = 127;
        if ((uint8_t)val != lfo->last_val) {
            lfo->last_val = (uint8_t)val;
            uint8_t st = (uint8_t)(0xB0u | (trk->midi_channel & 0x0Fu));
            sc_midi_ring_push(out_ring, sc_midi_make_3b(0, st, lfo->cc_num & 0x7Fu, (uint8_t)val));
        }
    }
}

void sc_sequencer_tick(sc_sequencer_t *seq, sc_midi_ring_t *out_ring) {
    if (!seq->playing || !out_ring) return;

    uint32_t tick = seq->global_tick++;

    /* 1. Emit due Note-Offs FIRST to avoid voice stealing */
    for (uint32_t i = 0; i < SC_MAX_ACTIVE_VOICES; ++i) {
        if (seq->voices[i].active && tick >= seq->voices[i].off_tick) {
            uint8_t st = (uint8_t)(0x80u | (seq->voices[i].channel & 0x0Fu));
            sc_midi_ring_push(out_ring, sc_midi_make_3b(0, st, seq->voices[i].pitch, 0u));
            seq->voices[i].active = 0u;
        }
    }

    /* 2. Emit scheduled ratchet retrigs */
    for (uint32_t i = 0; i < SC_MAX_ACTIVE_VOICES; ++i) {
        if (seq->ratchets[i].active && tick >= seq->ratchets[i].fire_tick) {
            uint8_t ch = seq->ratchets[i].channel;
            uint8_t pitch = seq->ratchets[i].pitch;
            uint8_t st = (uint8_t)(0x90u | (ch & 0x0Fu));
            sc_midi_ring_push(out_ring, sc_midi_make_3b(0, st, pitch, seq->ratchets[i].velocity));
            schedule_voice_off(seq, ch, pitch, tick + seq->ratchets[i].gate_ticks);
            seq->ratchets[i].active = 0u;
        }
    }

    /* 3. Emit 24 PPQN MIDI Clock (every 20 ticks at 480 PPQN) */
    if (seq->send_midi_clock && (tick % 20u) == 0u) {
        sc_usb_midi_pkt_t clk = { .cin_cable = 0x0Fu, .midi = { 0xF8u, 0u, 0u } };
        sc_midi_ring_push(out_ring, clk);
    }

    /* Check if any track is soloed */
    bool any_solo = false;
    for (uint8_t t = 0; t < SC_MAX_TRACKS; ++t) {
        if (seq->tracks[t].solo) {
            any_solo = true;
            break;
        }
    }

    /* 4. Evaluate all 8 independent tracks */
    for (uint8_t t = 0; t < SC_MAX_TRACKS; ++t) {
        const sc_track_t *trk = &seq->tracks[t];
        if (trk->length_steps == 0u) continue;

        uint32_t step_ticks = clk_div_step_ticks((sc_clk_div_t)trk->clk_div);
        uint32_t track_len_ticks = (uint32_t)trk->length_steps * step_ticks;
        uint32_t local_tick = tick % track_len_ticks;
        if (tick > 0u && local_tick == 0u) {
            seq->track_cycle[t]++;
        }

        bool audible = any_solo ? (trk->solo != 0u) : (trk->muted == 0u);
        if (seq->song_mode && seq->song_len > 0u) {
            if (seq->song[seq->song_pos].mute_mask & (1u << t)) {
                audible = false;
            }
        }
        if (!audible) continue;

        /* CC Automation, Parameter Locks & Built-In MIDI LFOs */
        eval_cc_lanes(seq, t, local_tick, track_len_ticks, out_ring);
        eval_midi_lfos(seq, t, tick, out_ring);

        /* Polyphonic Note Events */
        for (uint16_t n = 0; n < trk->note_count; ++n) {
            const sc_note_event_t *ev = &trk->notes[n];
            if (!ev->active) continue;

            /* Calculate swing offset on odd steps */
            int32_t swing_ticks = 0;
            uint32_t step_idx = ev->start_tick / step_ticks;
            if ((step_idx & 1u) != 0u && trk->swing_pct > 50u) {
                swing_ticks = (int32_t)(((uint32_t)(trk->swing_pct - 50u) * step_ticks) / 50u);
            }

            int32_t target = (int32_t)ev->start_tick + (int32_t)ev->micro_offset + swing_ticks;
            while (target < 0) target += (int32_t)track_len_ticks;
            uint32_t fire_tick = (uint32_t)target % track_len_ticks;

            if (fire_tick != local_tick) continue;

            /* Conditional trigger check */
            if (!eval_condition(ev->condition, seq->track_cycle[t], seq->fill_active != 0u)) {
                continue;
            }

            /* Probability check (0..100%) */
            if (ev->probability < 100u) {
                if (ev->probability == 0u) continue;
                uint32_t roll = xorshift32(&seq->prng_state) % 100u;
                if (roll >= ev->probability) continue;
            }

            uint8_t ch = trk->midi_channel & 0x0Fu;
            uint8_t ratchets = (ev->ratchet >= 1u && ev->ratchet <= 8u) ? ev->ratchet : 1u;
            uint16_t gate = (ev->gate_ticks > 0u) ? ev->gate_ticks : (uint16_t)(step_ticks / 2u);

            if (ratchets == 1u) {
                uint8_t st = (uint8_t)(0x90u | ch);
                sc_midi_ring_push(out_ring, sc_midi_make_3b(0, st, ev->pitch & 0x7Fu, ev->velocity & 0x7Fu));
                schedule_voice_off(seq, ch, ev->pitch & 0x7Fu, tick + gate);
            } else {
                uint32_t sub_interval = step_ticks / ratchets;
                if (sub_interval < 1u) sub_interval = 1u;
                uint16_t sub_gate = (uint16_t)(sub_interval > 2u ? sub_interval - 1u : 1u);

                /* Immediate first hit */
                uint8_t st = (uint8_t)(0x90u | ch);
                sc_midi_ring_push(out_ring, sc_midi_make_3b(0, st, ev->pitch & 0x7Fu, ev->velocity & 0x7Fu));
                schedule_voice_off(seq, ch, ev->pitch & 0x7Fu, tick + sub_gate);

                /* Schedule remaining ratchets */
                for (uint8_t r = 1u; r < ratchets; ++r) {
                    schedule_ratchet(seq, ch, ev->pitch & 0x7Fu, ev->velocity & 0x7Fu,
                                     tick + (uint32_t)r * sub_interval, sub_gate);
                }
            }
        }
    }

    /* 5. Bar-quantized pattern queueing & Song Mode advancement (Track 0 master length) */
    uint32_t master_len = (uint32_t)seq->tracks[0].length_steps *
                          clk_div_step_ticks((sc_clk_div_t)seq->tracks[0].clk_div);
    if (master_len > 0u && ((tick + 1u) % master_len) == 0u) {
        if (seq->queued_pattern != 0xFFu) {
            seq->active_pattern         = seq->queued_pattern;
            seq->queued_pattern         = 0xFFu;
            seq->pattern_change_pending = 1u;
            seq->song_mode              = 0u;
        } else if (seq->song_mode && seq->song_len > 0u) {
            seq->song_rep_counter++;
            uint8_t reps = seq->song[seq->song_pos].repeats;
            if (reps == 0u) reps = 1u;
            if (seq->song_rep_counter >= reps) {
                seq->song_rep_counter = 0u;
                seq->song_pos = (uint8_t)((seq->song_pos + 1u) % seq->song_len);
                uint8_t next_pat = seq->song[seq->song_pos].pattern_idx;
                if (next_pat != seq->active_pattern) {
                    seq->active_pattern         = next_pat;
                    seq->pattern_change_pending = 1u;
                }
            }
        }
    }
}

void sc_sequencer_queue_pattern(sc_sequencer_t *seq, uint8_t pattern_idx, bool immediate) {
    if (!seq || pattern_idx >= SC_MAX_PATTERNS) return;
    if (immediate || !seq->playing) {
        if (pattern_idx != seq->active_pattern) {
            seq->active_pattern         = pattern_idx;
            seq->pattern_change_pending = 1u;
        }
        seq->queued_pattern = 0xFFu;
        seq->song_mode      = 0u;
    } else {
        seq->queued_pattern = pattern_idx;
    }
}

int sc_sequencer_add_note(sc_sequencer_t *seq, uint8_t track_idx, const sc_note_event_t *ev) {
    if (!seq || !ev || track_idx >= SC_MAX_TRACKS) return -1;
    sc_track_t *trk = &seq->tracks[track_idx];
    for (uint16_t i = 0; i < trk->note_count; ++i) {
        if (!trk->notes[i].active) {
            trk->notes[i] = *ev;
            trk->notes[i].active = 1u;
            return (int)i;
        }
    }
    if (trk->note_count >= SC_MAX_NOTES_PER_TRACK) return -1;
    uint16_t idx = trk->note_count++;
    trk->notes[idx] = *ev;
    trk->notes[idx].active = 1u;
    return (int)idx;
}

bool sc_sequencer_remove_note(sc_sequencer_t *seq, uint8_t track_idx, uint16_t note_idx) {
    if (!seq || track_idx >= SC_MAX_TRACKS) return false;
    sc_track_t *trk = &seq->tracks[track_idx];
    if (note_idx >= trk->note_count) return false;
    trk->notes[note_idx].active = 0u;
    return true;
}

void sc_sequencer_clear_track(sc_sequencer_t *seq, uint8_t track_idx) {
    if (!seq || track_idx >= SC_MAX_TRACKS) return;
    seq->tracks[track_idx].note_count = 0u;
    memset(seq->tracks[track_idx].notes, 0, sizeof(seq->tracks[track_idx].notes));
}

bool sc_sequencer_set_cc_point(sc_sequencer_t *seq, uint8_t track_idx, uint8_t lane_idx,
                               uint8_t cc_num, uint32_t tick, uint8_t value, bool interpolate) {
    if (!seq || track_idx >= SC_MAX_TRACKS || lane_idx >= SC_MAX_CC_LANES) return false;
    sc_cc_lane_t *lane = &seq->tracks[track_idx].cc_lanes[lane_idx];
    lane->cc_num  = cc_num & 0x7Fu;
    lane->enabled = 1u;

    /* Replace if point at exact tick exists */
    for (uint16_t i = 0; i < lane->point_count; ++i) {
        if (lane->points[i].tick == tick) {
            lane->points[i].value       = value & 0x7Fu;
            lane->points[i].interpolate = interpolate ? 1u : 0u;
            return true;
        }
    }
    if (lane->point_count >= SC_MAX_CC_POINTS) return false;

    /* Insert sorted by tick */
    uint16_t pos = lane->point_count;
    while (pos > 0u && lane->points[pos - 1u].tick > tick) {
        lane->points[pos] = lane->points[pos - 1u];
        pos--;
    }
    lane->points[pos].tick        = tick;
    lane->points[pos].value       = value & 0x7Fu;
    lane->points[pos].interpolate = interpolate ? 1u : 0u;
    lane->point_count++;
    return true;
}

void sc_sequencer_handle_live_note_on(sc_sequencer_t *seq, uint8_t track_idx,
                                      uint8_t pitch, uint8_t velocity,
                                      sc_midi_ring_t *out_ring) {
    if (!seq || track_idx >= SC_MAX_TRACKS) return;
    sc_track_t *trk = &seq->tracks[track_idx];
    uint8_t ch = trk->midi_channel & 0x0Fu;

    /* Immediate zero-latency soft MIDI Thru */
    if (out_ring) {
        uint8_t st = (uint8_t)(0x90u | ch);
        sc_midi_ring_push(out_ring, sc_midi_make_3b(0, st, pitch & 0x7Fu, velocity & 0x7Fu));
    }

    /* Live record into active track if armed and playing */
    if (seq->playing && seq->recording) {
        uint32_t step_ticks = clk_div_step_ticks((sc_clk_div_t)trk->clk_div);
        uint32_t len_ticks = (uint32_t)trk->length_steps * step_ticks;
        uint32_t pos = seq->global_tick % len_ticks;

        if (seq->quantize_div_ticks > 0u) {
            uint32_t q = seq->quantize_div_ticks;
            pos = ((pos + (q / 2u)) / q) * q;
            pos %= len_ticks;
        }

        sc_note_event_t ev = {
            .start_tick   = pos,
            .gate_ticks   = (uint16_t)(step_ticks / 2u),
            .micro_offset = 0,
            .pitch        = pitch & 0x7Fu,
            .velocity     = velocity & 0x7Fu,
            .probability  = 100u,
            .ratchet      = 1u,
            .condition    = SC_COND_ALWAYS,
            .active       = 1u,
        };
        sc_sequencer_add_note(seq, track_idx, &ev);
    }
}

uint8_t sc_sequencer_generate_euclidean(sc_sequencer_t *seq, uint8_t track_idx,
                                        uint8_t pitch, uint8_t steps, uint8_t pulses,
                                        uint8_t rotation, uint8_t velocity, uint16_t gate_ticks) {
    if (!seq || track_idx >= SC_MAX_TRACKS || steps == 0u || steps > SC_MAX_STEPS) return 0u;
    if (pulses > steps) pulses = steps;

    sc_track_t *trk = &seq->tracks[track_idx];
    trk->length_steps = steps;
    uint32_t step_ticks = clk_div_step_ticks((sc_clk_div_t)trk->clk_div);
    uint8_t added = 0u;

    /* Bresenham / Euclidean pulse distribution: exact equivalence to Bjorklund E(k, n) */
    for (uint8_t i = 0u; i < steps; ++i) {
        uint8_t prev = (uint8_t)(((uint16_t)i * pulses) / steps);
        uint8_t curr = (uint8_t)(((uint16_t)(i + 1u) * pulses) / steps);
        if (curr > prev) {
            uint8_t rot_step = (uint8_t)((i + rotation) % steps);
            sc_note_event_t ev = {
                .start_tick   = (uint32_t)rot_step * step_ticks,
                .gate_ticks   = gate_ticks,
                .micro_offset = 0,
                .pitch        = pitch & 0x7Fu,
                .velocity     = velocity & 0x7Fu,
                .probability  = 100u,
                .ratchet      = 1u,
                .condition    = SC_COND_ALWAYS,
                .active       = 1u,
            };
            if (sc_sequencer_add_note(seq, track_idx, &ev) >= 0) {
                added++;
            }
        }
    }
    return added;
}

uint8_t sc_sequencer_quantize_scale(uint8_t note, uint8_t root_pc, sc_scale_t scale) {
    static const uint16_t k_scale_masks[SC_SCALE_COUNT] = {
        [SC_SCALE_CHROMATIC]  = 0x0FFFu,
        [SC_SCALE_MAJOR]      = 0x0AB5u, /* 0,2,4,5,7,9,11 */
        [SC_SCALE_MINOR]      = 0x05ADu, /* 0,2,3,5,7,8,10 */
        [SC_SCALE_DORIAN]     = 0x06ADu, /* 0,2,3,5,7,9,10 */
        [SC_SCALE_PHRYGIAN]   = 0x05ABu, /* 0,1,3,5,7,8,10 */
        [SC_SCALE_LYDIAN]     = 0x0AD5u, /* 0,2,4,6,7,9,11 */
        [SC_SCALE_MIXOLYDIAN] = 0x06B5u, /* 0,2,4,5,7,9,10 */
        [SC_SCALE_HARM_MINOR] = 0x09ADu, /* 0,2,3,5,7,8,11 */
        [SC_SCALE_PENT_MAJOR] = 0x0295u, /* 0,2,4,7,9 */
        [SC_SCALE_PENT_MINOR] = 0x04A9u, /* 0,3,5,7,10 */
        [SC_SCALE_BLUES]      = 0x04E9u, /* 0,3,5,6,7,10 */
    };
    if (scale >= SC_SCALE_COUNT || scale == SC_SCALE_CHROMATIC) return note & 0x7Fu;

    uint16_t mask = k_scale_masks[scale];
    uint8_t pc = (uint8_t)((note + 12u - (root_pc % 12u)) % 12u);
    if (mask & (1u << pc)) return note & 0x7Fu;

    /* Search nearest allowed pitch class (prefer downward tie-break) */
    for (int d = 1; d <= 6; ++d) {
        int down = (int)note - d;
        if (down >= 0) {
            uint8_t dpc = (uint8_t)((down + 12 - (int)(root_pc % 12u)) % 12);
            if (mask & (1u << dpc)) return (uint8_t)down;
        }
        int up = (int)note + d;
        if (up <= 127) {
            uint8_t upc = (uint8_t)((up + 12 - (int)(root_pc % 12u)) % 12);
            if (mask & (1u << upc)) return (uint8_t)up;
        }
    }
    return note & 0x7Fu;
}

void sc_sequencer_apply_preset_slot(sc_sequencer_t *seq, uint8_t slot_id) {
    if (!seq || slot_id >= SC_PRESET_SLOTS) return;
    seq->active_preset_slot = slot_id;
    const sc_midi_preset_t *p = &seq->presets[slot_id];
    for (uint8_t t = 0; t < SC_MAX_TRACKS; ++t) {
        seq->tracks[t].preset_slot  = slot_id;
        seq->tracks[t].midi_channel = p->default_channels[t] & 0x0Fu;
    }
}

sc_playhead_status_t sc_sequencer_get_status(const sc_sequencer_t *seq, bool usb_connected) {
    sc_playhead_status_t st = {
        .tick               = seq->global_tick,
        .bpm_x10            = seq->bpm_x10,
        .pattern_idx        = seq->active_pattern,
        .playing            = seq->playing,
        .recording          = seq->recording,
        .usb_connected      = usb_connected ? 1u : 0u,
        .active_preset_slot = seq->active_preset_slot,
        .sd_present         = 0u,
    };
    return st;
}
