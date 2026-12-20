#include "link_sdio_host.h"

#include <stdatomic.h>
#include <string.h>

#include "board_pins.h"
#include "driver/gpio.h"
#include "driver/sdmmc_host.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_serial_slave_link/essl_sdio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdmmc_cmd.h"

static const char *TAG = "sc_sdio_p4";

static sc_link_rx_cb_t   s_rx_cb = NULL;
static essl_handle_t     s_essl = NULL;
static sdmmc_card_t      s_card;
static SemaphoreHandle_t s_essl_mux = NULL;
static _Atomic bool      s_ready = false;
static _Atomic uint16_t s_seq_id = 0u;

static void reset_c6_coprocessor(void) {
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << SC_PIN_C6_RESET),
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);
    gpio_set_level(SC_PIN_C6_RESET, 0);
    vTaskDelay(pdMS_TO_TICKS(50));
    gpio_set_level(SC_PIN_C6_RESET, 1);
    vTaskDelay(pdMS_TO_TICKS(250));
}

#define SC_SDIO_BUF_SIZE 1088u /* Must match firmware/c6/main/link_sdio_slave.c */

static bool s_slot_inited = false;

static bool init_sdio_bus(void) {
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.slot         = SDMMC_HOST_SLOT_1;
    host.flags        = SDMMC_HOST_FLAG_4BIT | SDMMC_HOST_FLAG_ALLOC_ALIGNED_BUF;
    host.max_freq_khz = SDMMC_FREQ_DEFAULT; /* 20 MHz 4-bit SDIO (~10 MB/s) */

    if (!s_slot_inited) {
        sdmmc_slot_config_t slot_cfg = SDMMC_SLOT_CONFIG_DEFAULT();
        slot_cfg.flags = SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
        slot_cfg.width = 4;
        slot_cfg.clk   = SC_PIN_SDIO_CLK;
        slot_cfg.cmd   = SC_PIN_SDIO_CMD;
        slot_cfg.d0    = SC_PIN_SDIO_D0;
        slot_cfg.d1    = SC_PIN_SDIO_D1;
        slot_cfg.d2    = SC_PIN_SDIO_D2;
        slot_cfg.d3    = SC_PIN_SDIO_D3;

        esp_err_t h_err = sdmmc_host_init();
        if (h_err != ESP_OK && h_err != ESP_ERR_INVALID_STATE) {
            ESP_LOGW(TAG, "sdmmc_host_init failed: %s", esp_err_to_name(h_err));
            return false;
        }
        esp_err_t s_err = sdmmc_host_init_slot(host.slot, &slot_cfg);
        if (s_err != ESP_OK && s_err != ESP_ERR_INVALID_STATE) {
            ESP_LOGW(TAG, "sdmmc_host_init_slot failed: %s", esp_err_to_name(s_err));
            return false;
        }
        s_slot_inited = true;
    }
    esp_err_t err = sdmmc_card_init(&host, &s_card);
    if (err != ESP_OK) {
        static int wait_cnt = 0;
        if ((wait_cnt++ % 4) == 0) {
            ESP_LOGI(TAG, "Waiting for ESP32-C6 SDIO slave (%s)...", esp_err_to_name(err));
        }
        return false;
    }

    essl_sdio_config_t essl_cfg = {
        .card             = &s_card,
        .recv_buffer_size = SC_SDIO_BUF_SIZE,
    };
    if (s_essl) {
        essl_sdio_deinit_dev(s_essl);
        s_essl = NULL;
    }
    err = essl_sdio_init_dev(&s_essl, &essl_cfg);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "essl_sdio_init_dev failed: %s", esp_err_to_name(err));
        return false;
    }
    err = essl_init(s_essl, 1000);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "essl_init failed: %s", esp_err_to_name(err));
        essl_sdio_deinit_dev(s_essl);
        s_essl = NULL;
        return false;
    }
    return true;
}

static void sdio_host_task(void *arg) {
    (void)arg;
    static DMA_ATTR __attribute__((aligned(64))) uint8_t rx_buf[SC_SDIO_BUF_SIZE];
    int consecutive_errs = 0;

    reset_c6_coprocessor();
    for (;;) {
        if (!atomic_load_explicit(&s_ready, memory_order_acquire)) {
            bool ok = false;
            if (xSemaphoreTake(s_essl_mux, pdMS_TO_TICKS(100)) == pdTRUE) {
                ok = init_sdio_bus();
                xSemaphoreGive(s_essl_mux);
            }
            if (ok) {
                consecutive_errs = 0;
                atomic_store_explicit(&s_ready, true, memory_order_release);
                ESP_LOGI(TAG, "SDIO 4-bit link to ESP32-C6 online (GPIO14-19, RST=%d)", SC_PIN_C6_RESET);
            } else {
                vTaskDelay(pdMS_TO_TICKS(500));
                continue;
            }
        }
        size_t out_len = 0;
        esp_err_t err = ESP_ERR_TIMEOUT;
        if (xSemaphoreTake(s_essl_mux, pdMS_TO_TICKS(20)) == pdTRUE) {
            err = essl_get_packet(s_essl, rx_buf, sizeof(rx_buf), &out_len, 0);
            xSemaphoreGive(s_essl_mux);
        }
        if ((err == ESP_OK || err == ESP_ERR_NOT_FINISHED) && out_len >= (SC_PROTO_HEADER_SIZE + SC_PROTO_CRC_SIZE)) {
            consecutive_errs = 0;
            sc_frame_header_t hdr;
            const uint8_t *payload = NULL;
            if (sc_proto_decode(rx_buf, out_len, &hdr, &payload) && s_rx_cb) {
                s_rx_cb(&hdr, payload);
            }
        } else if (err == ESP_ERR_NOT_FOUND || err == ESP_ERR_NOT_FINISHED) {
            /* Normal idle: C6 slave answered cleanly with 0 queued packets.
             * Yield CPU 0 for 1 tick (1 ms) so IDLE0 and USB Host MIDI run cleanly (1 kHz poll). */
            consecutive_errs = 0;
            vTaskDelay(1);
        } else {
            /* ESP_ERR_TIMEOUT / CRC / I/O error: C6 likely rebooted (e.g. after Wi-Fi OTA) */
            consecutive_errs++;
            if (consecutive_errs > 15) {
                ESP_LOGW(TAG, "SDIO link lost (err=%s) — reconnecting...", esp_err_to_name(err));
                atomic_store_explicit(&s_ready, false, memory_order_release);
                vTaskDelay(pdMS_TO_TICKS(500));
            } else {
                vTaskDelay(pdMS_TO_TICKS(10));
            }
        }
    }
}

void sc_link_p4_init(sc_link_rx_cb_t on_rx) {
    s_rx_cb = on_rx;
    if (!s_essl_mux) {
        s_essl_mux = xSemaphoreCreateMutex();
    }
    xTaskCreatePinnedToCore(sdio_host_task, "sdio_p4", 4096, NULL, 15, NULL, 0);
}

bool sc_link_p4_send(sc_msg_type_t type, const void *payload, uint16_t payload_len) {
    if (!atomic_load_explicit(&s_ready, memory_order_acquire) || !s_essl || !s_essl_mux) return false;
    static DMA_ATTR __attribute__((aligned(64))) uint8_t tx_buf[SC_PROTO_MAX_FRAME];
    if (xSemaphoreTake(s_essl_mux, pdMS_TO_TICKS(25)) != pdTRUE) return false;
    uint16_t seq = atomic_fetch_add_explicit(&s_seq_id, 1u, memory_order_relaxed);
    size_t len = sc_proto_encode(tx_buf, sizeof(tx_buf), type, seq, payload, payload_len);
    esp_err_t err = ESP_ERR_INVALID_SIZE;
    if (len > 0u && s_essl) {
        err = essl_send_packet(s_essl, tx_buf, len, 20);
    }
    xSemaphoreGive(s_essl_mux);
    if (len == 0u) return false;
    if (err != ESP_OK) {
        static int tx_err_cnt = 0;
        if ((tx_err_cnt++ % 20) == 0) {
            ESP_LOGW(TAG, "SDIO TX failed (type=0x%02X len=%u err=%s)", (unsigned)type, (unsigned)len, esp_err_to_name(err));
        }
        return false;
    }
    return true;
}

bool sc_link_p4_is_ready(void) {
    return atomic_load_explicit(&s_ready, memory_order_acquire);
}
