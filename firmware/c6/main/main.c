#include "link_sdio_slave.h"
#include "ota_manager.h"
#include "sc_model.h"
#include "sc_protocol.h"
#include "sc_version.h"
#include "webui_bundle.h"
#include "wifi_manager.h"

#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "nvs_flash.h"

static const char *TAG = "synthctrl_c6";

static httpd_handle_t s_httpd = NULL;
static int s_last_ws_fd = -1;
static uint32_t s_p4_rx_cnt = 0;
static uint32_t s_ws_tx_ok = 0;
static uint32_t s_ws_tx_err = 0;
static uint32_t s_ws_rx_cnt = 0;

/* Ring of stable payload buffers so sdio_slave_recv_load_buf() never overwrites
 * a SYSEX_RX or PLAYHEAD_TICK frame while httpd_ws_send_frame_async() is queued. */
#define SC_WS_TX_RING_SLOTS 16
static uint8_t s_ws_tx_ring[SC_WS_TX_RING_SLOTS][SC_PROTO_MAX_FRAME];
static uint32_t s_ws_tx_ring_idx = 0;

static void on_p4_sdio_frame(const uint8_t *frame, size_t len) {
    s_p4_rx_cnt++;
    int fd = s_last_ws_fd;
    if (!s_httpd || fd < 0 || !frame || len == 0 || len > SC_PROTO_MAX_FRAME) return;
    if (httpd_ws_get_fd_info(s_httpd, fd) != HTTPD_WS_CLIENT_WEBSOCKET) {
        s_last_ws_fd = -1;
        return;
    }

    bool is_playhead = (len >= 4 && frame[0] == 'S' && frame[1] == 'C' && frame[3] == SC_MSG_PLAYHEAD_TICK);
    uint8_t *copy = s_ws_tx_ring[(s_ws_tx_ring_idx++) % SC_WS_TX_RING_SLOTS];
    memcpy(copy, frame, len);
    httpd_ws_frame_t ws_pkt = {
        .type    = HTTPD_WS_TYPE_BINARY,
        .payload = copy,
        .len     = len,
    };

    /* Critical frames (SYSEX_RX, SD_LIST_RESP, SD_READ_DATA) MUST NOT be dropped
     * if httpd's async work queue is momentarily busy draining WebSocket RX chunks. */
    int max_tries = is_playhead ? 1 : 25;
    esp_err_t err = ESP_FAIL;
    for (int attempt = 0; attempt < max_tries; ++attempt) {
        err = httpd_ws_send_frame_async(s_httpd, fd, &ws_pkt);
        if (err == ESP_OK) {
            s_ws_tx_ok++;
            return;
        }
        if (httpd_ws_get_fd_info(s_httpd, fd) != HTTPD_WS_CLIENT_WEBSOCKET) {
            s_last_ws_fd = -1;
            break;
        }
        if (attempt + 1 < max_tries) {
            vTaskDelay(pdMS_TO_TICKS(5));
        }
    }
    s_ws_tx_err++;
}

static esp_err_t root_get_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    return httpd_resp_send(req, (const char *)k_webui_index_gz, (ssize_t)k_webui_index_gz_len);
}

static esp_err_t info_get_handler(httpd_req_t *req) {
    char json[320];
    snprintf(json, sizeof(json),
             "{\"name\":\"SynthCtrl\",\"mcu\":\"esp32c6\",\"version\":\"%s\","
             "\"protocol\":%d,\"tracks\":%u,\"presetSlots\":%u,\"repo\":\"%s\","
             "\"p4Rx\":%lu,\"wsRx\":%lu,\"wsTxOk\":%lu,\"wsTxErr\":%lu,\"wsFd\":%d}",
             SC_FW_VERSION_STR, SC_PROTOCOL_VERSION,
             (unsigned)SC_MAX_TRACKS, (unsigned)SC_PRESET_SLOTS, SC_REPO_SLUG,
             (unsigned long)s_p4_rx_cnt, (unsigned long)s_ws_rx_cnt,
             (unsigned long)s_ws_tx_ok, (unsigned long)s_ws_tx_err, s_last_ws_fd);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, json, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t ws_handler(httpd_req_t *req) {
    int fd = httpd_req_to_sockfd(req);
    if (fd >= 0) {
        s_last_ws_fd = fd;
    }
    if (req->method == HTTP_GET) {
        if (fd >= 0) {
            int nodelay = 1;
            setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));
        }
        ESP_LOGI(TAG, "WebSocket client connected (fd=%d, TCP_NODELAY=1)", s_last_ws_fd);
        return ESP_OK;
    }

    httpd_ws_frame_t ws_pkt = { 0 };
    esp_err_t ret = httpd_ws_recv_frame(req, &ws_pkt, 0);
    if (ret != ESP_OK || ws_pkt.len == 0) {
        return ret;
    }
    if (ws_pkt.len > SC_PROTO_MAX_FRAME) {
        return ESP_ERR_INVALID_SIZE;
    }

    uint8_t buf[SC_PROTO_MAX_FRAME];
    ws_pkt.payload = buf;
    ret = httpd_ws_recv_frame(req, &ws_pkt, ws_pkt.len);
    if (ret == ESP_OK) {
        sc_frame_header_t hdr;
        if (sc_proto_decode(buf, ws_pkt.len, &hdr, NULL)) {
            s_ws_rx_cnt++;
            sc_link_c6_send_raw(buf, ws_pkt.len);
        }
    }
    return ret;
}

static void start_http_server(void) {
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.max_uri_handlers = 16;
    cfg.lru_purge_enable = true;
    if (httpd_start(&s_httpd, &cfg) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start HTTP server");
        return;
    }

    static const httpd_uri_t uri_root = {
        .uri = "/", .method = HTTP_GET, .handler = root_get_handler
    };
    static const httpd_uri_t uri_info = {
        .uri = "/api/info", .method = HTTP_GET, .handler = info_get_handler
    };
    static const httpd_uri_t uri_ws = {
        .uri = "/ws", .method = HTTP_GET, .handler = ws_handler, .is_websocket = true
    };
    httpd_register_uri_handler(s_httpd, &uri_root);
    httpd_register_uri_handler(s_httpd, &uri_info);
    httpd_register_uri_handler(s_httpd, &uri_ws);
    sc_c6_ota_register_endpoints(s_httpd);
    sc_wifi_register_endpoints(s_httpd);
    ESP_LOGI(TAG, "HTTP + WebSocket + OTA + Captive Portal server started on port %d", cfg.server_port);
}

void app_main(void) {
    ESP_LOGI(TAG, "SynthCtrl ESP32-C6 Firmware v%s", SC_FW_VERSION_STR);
    esp_ota_mark_app_valid_cancel_rollback();

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }

    sc_link_c6_init(on_p4_sdio_frame);
    sc_wifi_manager_init();
    start_http_server();

    /* Periodically report Wi-Fi status/IP to ESP32-P4 over SDIO (non-blocking) */
    for (;;) {
        sc_wifi_notify_p4();
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}
