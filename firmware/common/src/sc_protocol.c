#include "sc_protocol.h"
#include "sc_version.h"

#include <string.h>

uint16_t sc_crc16(const uint8_t *data, size_t len) {
    uint16_t crc = 0xFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= (uint16_t)data[i] << 8;
        for (int b = 0; b < 8; ++b) {
            if (crc & 0x8000u) {
                crc = (uint16_t)((crc << 1) ^ 0x1021u);
            } else {
                crc = (uint16_t)(crc << 1);
            }
        }
    }
    return crc;
}

size_t sc_proto_encode(uint8_t *out_buf, size_t out_cap,
                       sc_msg_type_t type, uint16_t seq_id,
                       const void *payload, uint16_t payload_len) {
    if (!out_buf || payload_len > SC_PROTO_MAX_PAYLOAD) {
        return 0;
    }
    size_t total_len = SC_PROTO_HEADER_SIZE + (size_t)payload_len + SC_PROTO_CRC_SIZE;
    if (out_cap < total_len) {
        return 0;
    }
    if (payload_len > 0 && !payload) {
        return 0;
    }

    sc_frame_header_t hdr = {
        .magic       = { SC_PROTO_MAGIC_0, SC_PROTO_MAGIC_1 },
        .version     = SC_PROTOCOL_VERSION,
        .type        = (uint8_t)type,
        .seq_id      = seq_id,
        .payload_len = payload_len,
    };

    memcpy(out_buf, &hdr, SC_PROTO_HEADER_SIZE);
    if (payload_len > 0) {
        memcpy(out_buf + SC_PROTO_HEADER_SIZE, payload, payload_len);
    }

    uint16_t crc = sc_crc16(out_buf, SC_PROTO_HEADER_SIZE + payload_len);
    out_buf[SC_PROTO_HEADER_SIZE + payload_len]     = (uint8_t)(crc & 0xFFu);
    out_buf[SC_PROTO_HEADER_SIZE + payload_len + 1] = (uint8_t)((crc >> 8) & 0xFFu);

    return total_len;
}

bool sc_proto_decode(const uint8_t *frame_buf, size_t frame_len,
                     sc_frame_header_t *out_hdr,
                     const uint8_t **out_payload) {
    if (!frame_buf || !out_hdr || frame_len < (SC_PROTO_HEADER_SIZE + SC_PROTO_CRC_SIZE)) {
        return false;
    }

    sc_frame_header_t hdr;
    memcpy(&hdr, frame_buf, SC_PROTO_HEADER_SIZE);

    if (hdr.magic[0] != SC_PROTO_MAGIC_0 || hdr.magic[1] != SC_PROTO_MAGIC_1) {
        return false;
    }
    if (hdr.version != SC_PROTOCOL_VERSION) {
        return false;
    }
    if (hdr.payload_len > SC_PROTO_MAX_PAYLOAD) {
        return false;
    }

    size_t expected_len = SC_PROTO_HEADER_SIZE + (size_t)hdr.payload_len + SC_PROTO_CRC_SIZE;
    if (frame_len != expected_len) {
        return false;
    }

    uint16_t expected_crc = sc_crc16(frame_buf, SC_PROTO_HEADER_SIZE + hdr.payload_len);
    uint16_t actual_crc = (uint16_t)frame_buf[SC_PROTO_HEADER_SIZE + hdr.payload_len] |
                          ((uint16_t)frame_buf[SC_PROTO_HEADER_SIZE + hdr.payload_len + 1] << 8);
    if (expected_crc != actual_crc) {
        return false;
    }

    *out_hdr = hdr;
    if (out_payload) {
        *out_payload = (hdr.payload_len > 0) ? (frame_buf + SC_PROTO_HEADER_SIZE) : NULL;
    }
    return true;
}
