#include "link_sdio_slave.h"

#include <string.h>

#include "driver/sdio_slave.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sc_protocol.h"

static const char *TAG = "sc_sdio_c6";

#define SC_SDIO_RX_BUFS     8
#define SC_SDIO_TX_BUFS     32
#define SC_SDIO_BUF_SIZE    1088 /* >= SC_PROTO_MAX_FRAME (1034) and 4-byte aligned */

static WORD_ALIGNED_ATTR DMA_ATTR uint8_t s_rx_bufs[SC_SDIO_RX_BUFS][SC_SDIO_BUF_SIZE];
static WORD_ALIGNED_ATTR DMA_ATTR uint8_t s_tx_bufs[SC_SDIO_TX_BUFS][SC_SDIO_BUF_SIZE];
static bool                s_tx_in_use[SC_SDIO_TX_BUFS];
static sc_c6_sdio_rx_cb_t  s_rx_cb = NULL;
static bool                s_started = false;

static void sdio_slave_rx_task(void *arg) {
    (void)arg;
    for (;;) {
        sdio_slave_buf_handle_t hdl = NULL;
        size_t rx_len = 0;
        esp_err_t err = sdio_slave_recv(&hdl, NULL, &rx_len, pdMS_TO_TICKS(100));
        if (err == ESP_OK && hdl != NULL) {
            uint8_t *buf = sdio_slave_recv_get_buf(hdl, &rx_len);
            if (buf && rx_len > 0 && s_rx_cb) {
                s_rx_cb(buf, rx_len);
            }
            sdio_slave_recv_load_buf(hdl);
        }
    }
}

void sc_link_c6_init(sc_c6_sdio_rx_cb_t on_rx) {
    s_rx_cb = on_rx;

    sdio_slave_config_t cfg = {
        .sending_mode       = SDIO_SLAVE_SEND_PACKET,
        .send_queue_size    = SC_SDIO_TX_BUFS,
        .recv_buffer_size   = SC_SDIO_BUF_SIZE,
    };
    esp_err_t err = sdio_slave_initialize(&cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "sdio_slave_initialize failed: %s", esp_err_to_name(err));
        return;
    }

    for (int i = 0; i < SC_SDIO_RX_BUFS; ++i) {
        sdio_slave_buf_handle_t hdl = sdio_slave_recv_register_buf(s_rx_bufs[i]);
        ESP_ERROR_CHECK(sdio_slave_recv_load_buf(hdl));
    }

    sdio_slave_set_host_intena(SDIO_SLAVE_HOSTINT_SEND_NEW_PACKET);
    ESP_ERROR_CHECK(sdio_slave_start());
    s_started = true;
    ESP_LOGI(TAG, "SDIO Slave link online (listening for ESP32-P4)");

    xTaskCreate(sdio_slave_rx_task, "sdio_c6_rx", 4096, NULL, 12, NULL);
}

static void reclaim_tx_bufs(void) {
    void *arg = NULL;
    while (sdio_slave_send_get_finished(&arg, 0) == ESP_OK) {
        uintptr_t idx = (uintptr_t)arg;
        if (idx < SC_SDIO_TX_BUFS) {
            s_tx_in_use[idx] = false;
        }
    }
}

bool sc_link_c6_send_raw(const uint8_t *frame, size_t len) {
    if (!s_started || !frame || len == 0 || len > SC_SDIO_BUF_SIZE) return false;
    /* Never block the HTTP/WebSocket server task if ESP32-P4 is not draining SDIO */
    reclaim_tx_bufs();
    int slot = -1;
    for (int i = 0; i < SC_SDIO_TX_BUFS; ++i) {
        if (!s_tx_in_use[i]) {
            slot = i;
            break;
        }
    }
    if (slot < 0) return false;
    memcpy(s_tx_bufs[slot], frame, len);
    if (sdio_slave_send_queue(s_tx_bufs[slot], len, (void *)(uintptr_t)slot, 0) != ESP_OK) {
        return false;
    }
    s_tx_in_use[slot] = true;
    return true;
}
