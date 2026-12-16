#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "sc_model.h"
#include "sc_protocol.h"
#include "sc_ringbuf.h"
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
        .reserved = 0u,
    };

    size_t len = sc_proto_encode(buf, sizeof(buf), SC_MSG_PLAYHEAD_TICK, 42u,
                                 &status, (uint16_t)sizeof(status));
    assert(len == SC_PROTO_HEADER_SIZE + sizeof(status) + SC_PROTO_CRC_SIZE);

    sc_frame_header_t hdr;
    const uint8_t *payload = NULL;
    assert(sc_proto_decode(buf, len, &hdr, &payload));
    assert(hdr.type == SC_MSG_PLAYHEAD_TICK);
    assert(hdr.seq_id == 42u);
    assert(hdr.payload_len == sizeof(status));
    assert(payload != NULL);
    assert(memcmp(payload, &status, sizeof(status)) == 0);

    /* Corrupt 1 byte and verify CRC rejects it */
    buf[SC_PROTO_HEADER_SIZE + 2] ^= 0xFFu;
    assert(!sc_proto_decode(buf, len, &hdr, &payload));
}

static void test_lockfree_ringbuf(void) {
    sc_midi_ring_t ring;
    sc_midi_ring_init(&ring);
    assert(sc_midi_ring_count(&ring) == 0u);

    for (uint32_t i = 0; i < SC_MIDI_RING_CAP; ++i) {
        sc_usb_midi_pkt_t p = sc_midi_make_3b(0, 0x90u, (uint8_t)(i & 0x7Fu), 100u);
        assert(sc_midi_ring_push(&ring, p));
    }
    /* Full */
    assert(!sc_midi_ring_push(&ring, sc_midi_make_3b(0, 0x90u, 60u, 100u)));
    assert(sc_midi_ring_count(&ring) == SC_MIDI_RING_CAP);

    for (uint32_t i = 0; i < SC_MIDI_RING_CAP; ++i) {
        sc_usb_midi_pkt_t out;
        assert(sc_midi_ring_pop(&ring, &out));
        assert(out.midi[0] == 0x90u);
        assert(out.midi[1] == (uint8_t)(i & 0x7Fu));
        assert(out.midi[2] == 100u);
    }
    assert(sc_midi_ring_count(&ring) == 0u);
}

static void test_eight_slot_presets(void) {
    sc_midi_preset_t presets[SC_PRESET_SLOTS];
    sc_presets_init_defaults(presets);

    assert(SC_PRESET_SLOTS == 8u);
    assert(SC_MAX_TRACKS == 8u);
    assert(presets[0].is_factory == 1u);
    assert(strcmp(presets[0].name, "M-VAVE FM-1 Sloop") == 0);
    assert(presets[0].ccs[7].cc_num == 94u); /* Drum Delay */

    assert(presets[1].is_factory == 1u);
    assert(strcmp(presets[1].name, "M-VAVE FM-1 Jiant") == 0);
    assert(presets[1].ccs[0].cc_num == 16u); /* EDIT 1A */
    assert(presets[1].ccs[7].cc_num == 23u); /* EDIT 2D */

    for (uint8_t i = 2u; i < SC_PRESET_SLOTS; ++i) {
        assert(presets[i].is_factory == 0u);
        assert(presets[i].slot_id == i);
    }
}

int main(void) {
    test_protocol_roundtrip();
    test_lockfree_ringbuf();
    test_eight_slot_presets();
    printf("All SynthCtrl common tests passed (v%s, proto v%d)\n",
           SC_FW_VERSION_STR, SC_PROTOCOL_VERSION);
    return 0;
}
