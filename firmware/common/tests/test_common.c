#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "sc_model.h"
#include "sc_protocol.h"
#include "sc_ringbuf.h"
#include "sc_sequencer.h"
#include "sc_version.h"

static void test_protocol_roundtrip(void) {
    uint8_t buf[SC_PROTO_MAX_FRAME];
    sc_playhead_status_t status = {
        .tick = 1920u,
        .bpm_x10 = 1245u,
        .pattern_idx = 3u,
        .playing = 1u,
        .recording = 0u,
        .usb_connected = 1u,
        .active_preset_slot = 0u,
        .sd_present = 1u,
    };

    size_t len = sc_proto_encode(buf, sizeof(buf), SC_MSG_PLAYHEAD_TICK, 42u,
                                 &status, (uint16_t)sizeof(status));
    assert(len == SC_PROTO_HEADER_SIZE + sizeof(status) + SC_PROTO_CRC_SIZE);

    sc_frame_header_t hdr;
    const uint8_t *payload = NULL;
    assert(sc_proto_decode(buf, len, &hdr, &payload));
    assert(hdr.type == SC_MSG_PLAYHEAD_TICK);
    assert(hdr.seq_id == 42u);
    assert(memcmp(payload, &status, sizeof(status)) == 0);

    buf[SC_PROTO_HEADER_SIZE + 2] ^= 0xFFu;
    assert(!sc_proto_decode(buf, len, &hdr, &payload));
}

static void test_lockfree_ringbuf(void) {
    sc_midi_ring_t ring;
    sc_midi_ring_init(&ring);
    for (uint32_t i = 0; i < SC_MIDI_RING_CAP; ++i) {
        assert(sc_midi_ring_push(&ring, sc_midi_make_3b(0, 0x90u, (uint8_t)(i & 0x7Fu), 100u)));
    }
    assert(!sc_midi_ring_push(&ring, sc_midi_make_3b(0, 0x90u, 60u, 100u)));
    for (uint32_t i = 0; i < SC_MIDI_RING_CAP; ++i) {
        sc_usb_midi_pkt_t out;
        assert(sc_midi_ring_pop(&ring, &out));
        assert(out.midi[1] == (uint8_t)(i & 0x7Fu));
    }
    assert(sc_midi_ring_count(&ring) == 0u);
}

static void test_eight_slot_presets(void) {
    sc_midi_preset_t presets[SC_PRESET_SLOTS];
    sc_presets_init_defaults(presets);
    assert(SC_PRESET_SLOTS == 8u);
    assert(SC_MAX_TRACKS == 8u);
    assert(strcmp(presets[0].name, "M-VAVE FM-1 Sloop") == 0);
    assert(presets[0].ccs[7].cc_num == 94u);
    assert(strcmp(presets[1].name, "M-VAVE FM-1 Jiant") == 0);
    assert(presets[1].ccs[0].cc_num == 16u);
    assert(presets[1].ccs[7].cc_num == 23u);
    for (uint8_t i = 2u; i < SC_PRESET_SLOTS; ++i) {
        assert(presets[i].is_factory == 0u);
    }
}

static void test_polyphonic_chords_and_ratchets(void) {
    sc_sequencer_t seq;
    sc_midi_ring_t ring;
    sc_sequencer_init(&seq);
    sc_midi_ring_init(&ring);
    seq.send_midi_clock = 0u;

    /* Track 0 (Ch 1): Cmaj triad on tick 0, gate 60 */
    uint8_t chord[3] = { 60, 64, 67 };
    for (int i = 0; i < 3; ++i) {
        sc_note_event_t ev = {
            .start_tick = 0u, .gate_ticks = 60u, .pitch = chord[i],
            .velocity = 110u, .probability = 100u, .ratchet = 1u, .condition = SC_COND_ALWAYS
        };
        assert(sc_sequencer_add_note(&seq, 0u, &ev) >= 0);
    }

    /* Track 3 (Ch 4 Drums): 4x ratchet snare on step 1 (tick 120) */
    sc_note_event_t snare = {
        .start_tick = 120u, .gate_ticks = 30u, .pitch = 38u,
        .velocity = 120u, .probability = 100u, .ratchet = 4u, .condition = SC_COND_ALWAYS
    };
    assert(sc_sequencer_add_note(&seq, 3u, &snare) >= 0);

    sc_sequencer_play(&seq, &ring);
    int ch1_on = 0, ch1_off = 0, snare_on = 0;
    for (uint32_t t = 0; t < 240u; ++t) {
        sc_sequencer_tick(&seq, &ring);
        sc_usb_midi_pkt_t p;
        while (sc_midi_ring_pop(&ring, &p)) {
            if (p.midi[0] == 0x90u) ch1_on++;
            if (p.midi[0] == 0x80u) ch1_off++;
            if (p.midi[0] == 0x93u && p.midi[1] == 38u) snare_on++;
        }
    }
    assert(ch1_on == 3);
    assert(ch1_off == 3);
    assert(snare_on == 4);
}

static void test_cc_interpolation_and_euclidean_and_scale(void) {
    sc_sequencer_t seq;
    sc_midi_ring_t ring;
    sc_sequencer_init(&seq);
    sc_midi_ring_init(&ring);
    seq.send_midi_clock = 0u;

    /* Smooth CC 16 ramp from 0 -> 100 over 100 ticks on Track 1 (Ch 2) */
    assert(sc_sequencer_set_cc_point(&seq, 1u, 0u, 16u, 0u, 0u, true));
    assert(sc_sequencer_set_cc_point(&seq, 1u, 0u, 16u, 100u, 100u, false));

    sc_sequencer_play(&seq, &ring);
    int cc_count = 0;
    uint8_t last_val = 255u;
    for (uint32_t t = 0; t <= 100u; ++t) {
        sc_sequencer_tick(&seq, &ring);
        sc_usb_midi_pkt_t p;
        while (sc_midi_ring_pop(&ring, &p)) {
            if (p.midi[0] == 0xB1u && p.midi[1] == 16u) {
                assert(p.midi[2] != last_val); /* duplicate suppression */
                last_val = p.midi[2];
                cc_count++;
            }
        }
    }
    assert(cc_count == 101);
    assert(last_val == 100u);

    /* Euclidean E(5, 16) */
    sc_sequencer_clear_track(&seq, 3u);
    uint8_t hits = sc_sequencer_generate_euclidean(&seq, 3u, 36u, 16u, 5u, 0u, 115u, 60u);
    assert(hits == 5u);

    /* Scale quantizer: C Major snaps C# (61) -> C (60), leaves E (64) intact */
    assert(sc_sequencer_quantize_scale(61u, 0u, SC_SCALE_MAJOR) == 60u);
    assert(sc_sequencer_quantize_scale(64u, 0u, SC_SCALE_MAJOR) == 64u);
}

static void test_conditional_triggers_and_fill(void) {
    sc_sequencer_t seq;
    sc_midi_ring_t ring;
    sc_sequencer_init(&seq);
    sc_midi_ring_init(&ring);
    seq.send_midi_clock = 0u;
    seq.tracks[0].length_steps = 1u; /* 120 ticks per cycle */

    sc_note_event_t ev_fill = {
        .start_tick = 0u, .gate_ticks = 30u, .pitch = 60u,
        .velocity = 100u, .probability = 100u, .ratchet = 1u, .condition = SC_COND_FILL
    };
    sc_sequencer_add_note(&seq, 0u, &ev_fill);
    sc_sequencer_play(&seq, &ring);

    /* Cycle 0: fill OFF -> 0 hits */
    int hits = 0;
    for (uint32_t t = 0; t < 120u; ++t) {
        sc_sequencer_tick(&seq, &ring);
        sc_usb_midi_pkt_t p;
        while (sc_midi_ring_pop(&ring, &p)) if (p.midi[0] == 0x90u) hits++;
    }
    assert(hits == 0);

    /* Cycle 1: fill ON -> 1 hit */
    sc_sequencer_set_fill(&seq, true);
    for (uint32_t t = 0; t < 120u; ++t) {
        sc_sequencer_tick(&seq, &ring);
        sc_usb_midi_pkt_t p;
        while (sc_midi_ring_pop(&ring, &p)) if (p.midi[0] == 0x90u) hits++;
    }
    assert(hits == 1);
}

static void test_midi_lfo_and_panic(void) {
    sc_sequencer_t seq;
    sc_midi_ring_t ring;
    sc_sequencer_init(&seq);
    sc_midi_ring_init(&ring);
    seq.send_midi_clock = 0u;

    sc_midi_lfo_t lfo = {
        .enabled = 1u, .wave = SC_LFO_SINE, .cc_num = 74u,
        .depth = 32u, .offset = 64u, .period_ticks = 320u
    };
    assert(sc_sequencer_set_lfo(&seq, 0u, 0u, &lfo));
    sc_sequencer_play(&seq, &ring);

    int lfo_ccs = 0;
    for (uint32_t t = 0; t < 320u; ++t) {
        sc_sequencer_tick(&seq, &ring);
        sc_usb_midi_pkt_t p;
        while (sc_midi_ring_pop(&ring, &p)) {
            if (p.midi[0] == 0xB0u && p.midi[1] == 74u) lfo_ccs++;
        }
    }
    assert(lfo_ccs > 10);

    sc_sequencer_panic(&seq, &ring);
    int panic_msgs = 0;
    sc_usb_midi_pkt_t p;
    while (sc_midi_ring_pop(&ring, &p)) {
        if ((p.midi[0] & 0xF0u) == 0xB0u && p.midi[1] == 123u) panic_msgs++;
    }
    assert(panic_msgs == 16);
}

static void test_pattern_queue_and_song_mode(void) {
    sc_sequencer_t seq;
    sc_midi_ring_t ring;
    sc_sequencer_init(&seq);
    sc_midi_ring_init(&ring);
    seq.tracks[0].length_steps = 4u; /* 4 * 120 = 480 ticks per bar */

    /* Song mode: pattern 0 for 1 rep, then pattern 2 */
    seq.song_mode = 1u;
    seq.song_len = 2u;
    seq.song[0] = (sc_song_row_t){ .pattern_idx = 0u, .repeats = 1u, .mute_mask = 0u };
    seq.song[1] = (sc_song_row_t){ .pattern_idx = 2u, .repeats = 2u, .mute_mask = 0u };
    sc_sequencer_play(&seq, &ring);

    for (uint32_t t = 0; t < 480u; ++t) sc_sequencer_tick(&seq, &ring);
    assert(seq.active_pattern == 2u);
    assert(seq.pattern_change_pending == 1u);
    seq.pattern_change_pending = 0u;

    /* Live bar-quantized queue to pattern 5 */
    sc_sequencer_queue_pattern(&seq, 5u, false);
    assert(seq.active_pattern == 2u);
    assert(seq.queued_pattern == 5u);
    for (uint32_t t = 0; t < 480u; ++t) sc_sequencer_tick(&seq, &ring);
    assert(seq.active_pattern == 5u);
    assert(seq.queued_pattern == 0xFFu);
    assert(seq.pattern_change_pending == 1u);
}

int main(void) {
    test_protocol_roundtrip();
    test_lockfree_ringbuf();
    test_eight_slot_presets();
    test_polyphonic_chords_and_ratchets();
    test_cc_interpolation_and_euclidean_and_scale();
    test_conditional_triggers_and_fill();
    test_midi_lfo_and_panic();
    test_pattern_queue_and_song_mode();
    printf("All SynthCtrl Phase 2 sequencer & common tests passed (v%s, proto v%d)\n",
           SC_FW_VERSION_STR, SC_PROTOCOL_VERSION);
    return 0;
}
