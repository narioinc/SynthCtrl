#include "ota_receiver.h"

#include <string.h>

#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "link_sdio_host.h"
#include "psa/crypto.h"
#include "seq_engine.h"

static const char *TAG = "sc_ota_p4";

typedef struct __attribute__((packed)) {
    uint32_t total_size;
    uint8_t  expected_sha256[32];
} sc_ota_begin_t;

typedef struct __attribute__((packed)) {
    uint32_t offset;
    /* followed by chunk bytes */
} sc_ota_chunk_hdr_t;

typedef struct __attribute__((packed)) {
    uint8_t  status; /* 0 = OK, non-zero = error */
    uint32_t bytes_written;
} sc_ota_ack_t;

static struct {
    bool                   active;
    const esp_partition_t *part;
    esp_ota_handle_t       handle;
    uint32_t               total_size;
    uint32_t               written;
    uint8_t                expected_sha256[32];
    bool                   has_sha;
    psa_hash_operation_t   sha_op;
} s_ota;

static void send_ack(uint8_t status) {
    sc_ota_ack_t ack = {
        .status        = status,
        .bytes_written = s_ota.written,
    };
    sc_link_p4_send(SC_MSG_OTA_ACK, &ack, (uint16_t)sizeof(ack));
}

static void abort_ota(void) {
    if (s_ota.active) {
        if (s_ota.handle) {
            esp_ota_abort(s_ota.handle);
        }
        psa_hash_abort(&s_ota.sha_op);
    }
    memset(&s_ota, 0, sizeof(s_ota));
}

bool sc_p4_ota_handle_frame(const sc_frame_header_t *hdr, const uint8_t *payload) {
    if (!hdr) return false;

    switch ((sc_msg_type_t)hdr->type) {
        case SC_MSG_OTA_BEGIN: {
            if (!payload || hdr->payload_len < sizeof(uint32_t)) {
                send_ack(1u);
                return true;
            }
            abort_ota();
            sc_seq_stop();

            s_ota.part = esp_ota_get_next_update_partition(NULL);
            if (!s_ota.part) {
                ESP_LOGE(TAG, "No inactive OTA partition available");
                send_ack(2u);
                return true;
            }

            uint32_t total_size = 0;
            memcpy(&total_size, payload, sizeof(uint32_t));
            s_ota.total_size = total_size;
            s_ota.has_sha = false;

            if (hdr->payload_len >= sizeof(sc_ota_begin_t)) {
                memcpy(s_ota.expected_sha256, payload + sizeof(uint32_t), 32);
                for (int i = 0; i < 32; ++i) {
                    if (s_ota.expected_sha256[i] != 0u) {
                        s_ota.has_sha = true;
                        break;
                    }
                }
            }

            esp_err_t err = esp_ota_begin(s_ota.part, total_size ? total_size : OTA_WITH_SEQUENTIAL_WRITES, &s_ota.handle);
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "esp_ota_begin failed: %s", esp_err_to_name(err));
                send_ack(3u);
                return true;
            }

            s_ota.sha_op = psa_hash_operation_init();
            psa_hash_setup(&s_ota.sha_op, PSA_ALG_SHA_256);
            s_ota.written = 0;
            s_ota.active  = true;
            ESP_LOGI(TAG, "P4 OTA started -> %s (%lu bytes)", s_ota.part->label, (unsigned long)total_size);
            send_ack(0u);
            return true;
        }

        case SC_MSG_OTA_CHUNK: {
            if (!s_ota.active || !payload || hdr->payload_len <= sizeof(sc_ota_chunk_hdr_t)) {
                send_ack(4u);
                return true;
            }
            const uint8_t *data = payload + sizeof(sc_ota_chunk_hdr_t);
            size_t data_len = hdr->payload_len - sizeof(sc_ota_chunk_hdr_t);

            esp_err_t err = esp_ota_write(s_ota.handle, data, data_len);
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "esp_ota_write failed: %s", esp_err_to_name(err));
                abort_ota();
                send_ack(5u);
                return true;
            }
            psa_hash_update(&s_ota.sha_op, data, data_len);
            s_ota.written += (uint32_t)data_len;
            send_ack(0u);
            return true;
        }

        case SC_MSG_OTA_END_VERIFY: {
            if (!s_ota.active) {
                send_ack(6u);
                return true;
            }
            uint8_t digest[32] = { 0 };
            size_t digest_len = 0;
            psa_hash_finish(&s_ota.sha_op, digest, sizeof(digest), &digest_len);

            if (s_ota.has_sha && (digest_len != 32 || memcmp(digest, s_ota.expected_sha256, 32) != 0)) {
                ESP_LOGE(TAG, "P4 OTA SHA-256 mismatch! Aborting.");
                esp_ota_abort(s_ota.handle);
                memset(&s_ota, 0, sizeof(s_ota));
                send_ack(7u);
                return true;
            }

            esp_err_t err = esp_ota_end(s_ota.handle);
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "esp_ota_end failed: %s", esp_err_to_name(err));
                memset(&s_ota, 0, sizeof(s_ota));
                send_ack(8u);
                return true;
            }

            err = esp_ota_set_boot_partition(s_ota.part);
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "esp_ota_set_boot_partition failed: %s", esp_err_to_name(err));
                memset(&s_ota, 0, sizeof(s_ota));
                send_ack(9u);
                return true;
            }

            ESP_LOGI(TAG, "P4 OTA verified (%lu bytes) -> boot partition %s",
                     (unsigned long)s_ota.written, s_ota.part->label);
            s_ota.active = false;
            send_ack(0u);
            return true;
        }

        case SC_MSG_OTA_REBOOT: {
            ESP_LOGI(TAG, "P4 rebooting into new OTA slot...");
            send_ack(0u);
            vTaskDelay(pdMS_TO_TICKS(150));
            esp_restart();
            return true;
        }

        default:
            return false;
    }
}
