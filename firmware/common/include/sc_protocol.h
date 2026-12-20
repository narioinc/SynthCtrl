#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SC_PROTO_MAGIC_0       0x53u /* 'S' */
#define SC_PROTO_MAGIC_1       0x43u /* 'C' */
#define SC_PROTO_HEADER_SIZE   8u
#define SC_PROTO_CRC_SIZE      2u
#define SC_PROTO_MAX_PAYLOAD   1024u
#define SC_PROTO_MAX_FRAME     (SC_PROTO_HEADER_SIZE + SC_PROTO_MAX_PAYLOAD + SC_PROTO_CRC_SIZE)

typedef enum {
    /* System & Handshake (0x01 - 0x0F) */
    SC_MSG_HELLO           = 0x01,
    SC_MSG_HELLO_ACK       = 0x02,
    SC_MSG_HEARTBEAT       = 0x03,
    SC_MSG_STATUS_SNAPSHOT = 0x04,
    SC_MSG_WIFI_STATUS     = 0x05, /* sc_wifi_status_t: C6 -> P4 (mode, ssid, ip) */

    /* Real-Time Live MIDI (0x10 - 0x2F) */
    SC_MSG_LIVE_MIDI       = 0x10, /* 4-byte USB-MIDI event packet(s) TX (notes, CC, SysEx) */
    SC_MSG_MIDI_PANIC      = 0x12, /* All Notes Off (CC 123) on all 16 channels */
    SC_MSG_SYSEX_RX        = 0x13, /* 4-byte USB-MIDI SysEx packet(s) RX (FM-1 -> C6 -> UI) */

    /* Transport & Clock (0x30 - 0x4F) */
    SC_MSG_TRANSPORT_PLAY  = 0x30,
    SC_MSG_TRANSPORT_STOP  = 0x31,
    SC_MSG_TRANSPORT_CONT  = 0x32,
    SC_MSG_RECORD_ARM      = 0x33,
    SC_MSG_SET_BPM         = 0x34, /* uint16_t bpm_x10 */
    SC_MSG_TAP_TEMPO       = 0x35,
    SC_MSG_PLAYHEAD_TICK   = 0x36, /* bar, step, tick, bpm_x10, playing */

    /* Sequencer Mutations (0x50 - 0x7F) */
    SC_MSG_TRACK_CONFIG    = 0x50,
    SC_MSG_NOTE_UPSERT     = 0x51,
    SC_MSG_NOTE_DELETE     = 0x52,
    SC_MSG_CC_POINT_SET    = 0x53,
    SC_MSG_PATTERN_SELECT  = 0x54,
    SC_MSG_PATTERN_CLEAR   = 0x55,
    SC_MSG_MUTE_SOLO       = 0x56,
    SC_MSG_EUCLIDEAN_GEN   = 0x57,
    SC_MSG_LFO_CONFIG      = 0x58, /* track, lfo_idx, wave, cc_num, rate_div, depth, offset, enabled */
    SC_MSG_SONG_CONFIG     = 0x59, /* song_mode, song_len, [pattern_idx, repeats, mute_mask] * len */

    /* Projects & 8-Slot Presets (0x80 - 0x9F) */
    SC_MSG_PRESET_GET      = 0x80,
    SC_MSG_PRESET_SET      = 0x81,
    SC_MSG_PRESET_RESET    = 0x82,
    SC_MSG_PROJECT_SAVE    = 0x83,
    SC_MSG_PROJECT_LOAD    = 0x84,
    SC_MSG_SD_WRITE_BEGIN  = 0x85, /* null-terminated filename inside /sdcard/fm1/ */
    SC_MSG_SD_WRITE_CHUNK  = 0x86, /* raw bytes appended to active SD file */
    SC_MSG_SD_WRITE_END    = 0x87, /* close & flush active SD file */
    SC_MSG_SD_LIST_REQ     = 0x88, /* request newline-separated list of .fwsc files in /sdcard/fm1 */
    SC_MSG_SD_LIST_RESP    = 0x89, /* newline-separated filenames */
    SC_MSG_SD_READ_REQ     = 0x8A, /* null-terminated filename inside /sdcard/fm1 to open & read */
    SC_MSG_SD_READ_NEXT    = 0x8B, /* request next chunk of active SD read file */
    SC_MSG_SD_READ_DATA    = 0x8C, /* 0..960 raw bytes (0 bytes = EOF or open error) */
    SC_MSG_FM1_FLASH_START  = 0x8D, /* null-terminated filename in /sdcard/fm1 to flash natively on P4 */
    SC_MSG_FM1_FLASH_STATUS = 0x8E, /* sc_fm1_flash_status_t progress/done/error update */

    /* P4 OTA Streaming (0xA0 - 0xAF) */
    SC_MSG_OTA_BEGIN       = 0xA0,
    SC_MSG_OTA_CHUNK       = 0xA1,
    SC_MSG_OTA_ACK         = 0xA2,
    SC_MSG_OTA_END_VERIFY  = 0xA3,
    SC_MSG_OTA_REBOOT      = 0xA4,
} sc_msg_type_t;

typedef struct __attribute__((packed)) {
    uint8_t  magic[2];
    uint8_t  version;
    uint8_t  type;
    uint16_t seq_id;
    uint16_t payload_len;
} sc_frame_header_t;

typedef struct __attribute__((packed)) {
    uint8_t  cin_cable; /* USB-MIDI cable (high nibble) | CIN (low nibble) */
    uint8_t  midi[3];   /* status, data1, data2 */
} sc_usb_midi_pkt_t;

typedef struct __attribute__((packed)) {
    uint32_t tick;
    uint16_t bpm_x10;
    uint8_t  pattern_idx;
    uint8_t  playing;
    uint8_t  recording;
    uint8_t  usb_connected;
    uint8_t  active_preset_slot;
    uint8_t  sd_present;        /* 1 if onboard MicroSD card is mounted at /sdcard */
} sc_playhead_status_t;

typedef struct __attribute__((packed)) {
    uint8_t is_ap;     /* 1 = SoftAP, 0 = STA */
    char    ssid[33];
    char    ip[16];
} sc_wifi_status_t;

typedef struct __attribute__((packed)) {
    uint8_t state;     /* 0=idle, 1=running, 2=done, 3=error */
    uint8_t pct;       /* 0..100 */
    char    msg[62];   /* null-terminated phase or error description */
} sc_fm1_flash_status_t;

/** Compute CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF). */
uint16_t sc_crc16(const uint8_t *data, size_t len);

/**
 * Encode a SynthCtrl protocol frame into out_buf.
 * Returns total encoded length on success, or 0 on error.
 */
size_t sc_proto_encode(uint8_t *out_buf, size_t out_cap,
                       sc_msg_type_t type, uint16_t seq_id,
                       const void *payload, uint16_t payload_len);

/**
 * Validate and decode a complete SynthCtrl protocol frame.
 * Sets *out_hdr and *out_payload (pointing inside frame_buf).
 */
bool sc_proto_decode(const uint8_t *frame_buf, size_t frame_len,
                     sc_frame_header_t *out_hdr,
                     const uint8_t **out_payload);

/** Helper to construct a 3-byte Channel Voice USB-MIDI packet (zero-alloc). */
static inline sc_usb_midi_pkt_t sc_midi_make_3b(uint8_t cable, uint8_t status, uint8_t d1, uint8_t d2) {
    uint8_t cin = (status >> 4) & 0x0Fu;
    sc_usb_midi_pkt_t p = {
        .cin_cable = (uint8_t)(((cable & 0x0Fu) << 4) | cin),
        .midi = { status, d1, d2 },
    };
    return p;
}

#ifdef __cplusplus
}
#endif
