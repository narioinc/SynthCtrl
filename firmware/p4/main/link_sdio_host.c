#include "link_sdio_host.h"

#include <stdatomic.h>
#include <string.h>

#include "board_pins.h"
#include "driver/gpio.h"
#include "driver/sdmmc_host.h"
#include "esp_log.h"
#include "esp_serial_slave_link/essl_sdio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdmmc_cmd.h"

static const char *TAG = "sc_sdio_p4";

static sc_link_rx_cb_t  s_rx_cb = NULL;
static essl_handle_t    s_essl = NULL;
static sdmmc_card_t     s_card;
static _Atomic bool     s_ready = false;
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

static bool init_sdio_bus(void) {
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.slot         = SDMMC_HOST_SLOT_1;
    host.max_freq_khz = SDMMC_FREQ_DEFAULT; /* 20 MHz 4-bit SDIO (~10 MB/s) */

    sdmmc_slot_config_t slot_cfg = SDMMC_SLOT_CONFIG_DEFAULT();
    slot_cfg.width = 4;
    slot_cfg.clk   = SC_PIN_SDIO_CLK;
    slot_cfg.cmd   = SC_PIN_SDIO_CMD;
    slot_cfg.d0    = SC_PIN_SDIO_D0;
    slot_cfg.d1    = SC_PIN_SDIO_D1;
    slot_cfg.d2    = SC_PIN_SDIO_D2;
    slot_cfg.d3    = SC_PIN_SDIO_D3;

    if (sdmmc_host_init() != ESP_OK) return false;
    if (sdmmc_host_init_slot(host.slot, &slot_cfg) != ESP_OK) return false;
    if (sdmmc_card_init(&host, &s_card) != ESP_OK) return false;

    essl_sdio_config_t essl_cfg = {
        .card           = &s_card,
        .recv_buffer_size = SC_PROTO_MAX_FRAME,
    };
    if (essl_sdio_init_dev(&s_essl, &essl_cfg) != ESP_OK) return false;
    if (essl_init(s_essl, 1000) != ESP_OK) return false;
    return true;
}

static void sdio_host_task(void *arg) {
    (void)arg;
    static uint8_t rx_buf[SC_PROTO_MAX_FRAME];

    reset_c6_coprocessor();
    for (int attempt = 1; attempt <= 5; ++attempt) {
        if (init_sdio_bus()) {
            atomic_store_explicit(&s_ready, true, memory_order_release);
            ESP_LOGI(TAG, "SDIO 4-bit link to ESP32-C6 online (GPIO14-19, RST=%d)", SC_PIN_C6_RESET);
            break;
        }
        ESP_LOGW(TAG, "SDIO handshake attempt %d/5 waiting for C6 slave...", attempt);
        vTaskDelay(pdMS_TO_TICKS(500));
    }

    for (;;) {
        if (!atomic_load_explicit(&s_ready, memory_order_acquire)) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        size_t out_len = 0;
        esp_err_t err = essl_get_packet(s_essl, rx_buf, sizeof(rx_buf), &out_len, 20);
        if (err == ESP_OK && out_len >= (SC_PROTO_HEADER_SIZE + SC_PROTO_CRC_SIZE)) {
            sc_frame_header_t hdr;
            const uint8_t *payload = NULL;
            if (sc_proto_decode(rx_buf, out_len, &hdr, &payload) && s_rx_cb) {
                s_rx_cb(&hdr, payload);
            }
        } else if (err != ESP_ERR_TIMEOUT) {
            vTaskDelay(pdMS_TO_TICKS(5));
        }
    }
}

void sc_link_p4_init(sc_link_rx_cb_t on_rx) {
    s_rx_cb = on_rx;
    xTaskCreatePinnedToCore(sdio_host_task, "sdio_p4", 4096, NULL, 15, NULL, 0);
}

bool sc_link_p4_send(sc_msg_type_t type, const void *payload, uint16_t payload_len) {
    if (!atomic_load_explicit(&s_ready, memory_order_acquire) || !s_essl) return false;
    uint8_t tx_buf[SC_PROTO_MAX_FRAME];
    uint16_t seq = atomic_fetch_add_explicit(&s_seq_id, 1u, memory_order_relaxed);
    size_t len = sc_proto_encode(tx_buf, sizeof(tx_buf), type, seq, payload, payload_len);
    if (len == 0u) return false;
    return essl_send_packet(s_essl, tx_buf, len, 20) == ESP_OK;
}

bool sc_link_p4_is_ready(void) {
    return atomic_load_explicit(&s_ready, memory_order_acquire);
}
