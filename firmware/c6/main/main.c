#include "sc_model.h"
#include "sc_protocol.h"
#include "sc_version.h"

#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_wifi.h"
#include "nvs_flash.h"

static const char *TAG = "synthctrl_c6";

#define SC_AP_SSID "SynthCtrl"
#define SC_AP_PASS "synthctrl"

static const char *k_phase1_html =
    "<!doctype html><html lang='en'><head><meta charset='utf-8'/>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'/>"
    "<title>SynthCtrl</title>"
    "<style>body{margin:0;background:#0b1120;color:#e2e8f0;font-family:system-ui,sans-serif;"
    "display:flex;align-items:center;justify-content:center;min-height:100vh}"
    ".card{max-width:540px;padding:24px;border-radius:14px;background:#131c31;border:1px solid #334155}"
    "h1{margin:0 0 8px;color:#22d3ee}code{color:#fcd34d}</style></head>"
    "<body><div class='card'><h1>SynthCtrl v" SC_FW_VERSION_STR "</h1>"
    "<p>ESP32-C6 Wi-Fi + Web UI host is online. Connect your synth to the ESP32-P4 USB Host port.</p>"
    "<p>8 Tracks (Ch 1-8) &middot; Piano Roll + 8x8 Pads &middot; 8 MIDI Preset Slots (Sloop, Jiant + 6 User)</p>"
    "<p>API: <code>/api/info</code> &middot; WebSocket: <code>/ws</code></p></div></body></html>";

static esp_err_t root_get_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, k_phase1_html, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t info_get_handler(httpd_req_t *req) {
    char json[256];
    snprintf(json, sizeof(json),
             "{\"name\":\"SynthCtrl\",\"mcu\":\"esp32c6\",\"version\":\"%s\","
             "\"protocol\":%d,\"tracks\":%u,\"presetSlots\":%u,\"repo\":\"%s\"}",
             SC_FW_VERSION_STR, SC_PROTOCOL_VERSION,
             (unsigned)SC_MAX_TRACKS, (unsigned)SC_PRESET_SLOTS, SC_REPO_SLUG);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, json, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t ws_handler(httpd_req_t *req) {
    if (req->method == HTTP_GET) {
        ESP_LOGI(TAG, "WebSocket client connected");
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
        /* Phase 1: echo/bridge hook to SDIO Slave -> ESP32-P4 */
        ret = httpd_ws_send_frame(req, &ws_pkt);
    }
    return ret;
}

static void start_http_server(void) {
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    httpd_handle_t server = NULL;
    if (httpd_start(&server, &cfg) != ESP_OK) {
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
    httpd_register_uri_handler(server, &uri_root);
    httpd_register_uri_handler(server, &uri_info);
    httpd_register_uri_handler(server, &uri_ws);
    ESP_LOGI(TAG, "HTTP + WebSocket server started on port %d", cfg.server_port);
}

static void start_wifi_softap(void) {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));

    wifi_config_t ap_cfg = {
        .ap = {
            .ssid           = SC_AP_SSID,
            .ssid_len       = strlen(SC_AP_SSID),
            .channel        = 6,
            .password       = SC_AP_PASS,
            .max_connection = 4,
            .authmode       = WIFI_AUTH_WPA2_PSK,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_LOGI(TAG, "Wi-Fi SoftAP ready — SSID: %s  Pass: %s  URL: http://192.168.4.1",
             SC_AP_SSID, SC_AP_PASS);
}

void app_main(void) {
    ESP_LOGI(TAG, "SynthCtrl ESP32-C6 Firmware v%s", SC_FW_VERSION_STR);
    esp_ota_mark_app_valid_cancel_rollback();

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }

    start_wifi_softap();
    start_http_server();
}
