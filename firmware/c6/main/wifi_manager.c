#include "wifi_manager.h"

#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "link_sdio_slave.h"
#include "mdns.h"
#include "nvs.h"
#include "sc_protocol.h"
#include "sc_version.h"

static const char *TAG = "sc_wifi";

#define SC_AP_SSID          "SynthCtrl"
#define SC_AP_PASS          "synthctrl"
#define SC_MDNS_HOSTNAME    "synthctrl"
#define SC_UDP_DISC_PORT    5006
#define SC_WIFI_NVS_NS      "sc_wifi"
#define SC_STA_MAX_RETRY  5

static bool         s_is_ap_mode = true;
static int          s_sta_retries = 0;
static char         s_active_ssid[33] = SC_AP_SSID;
static char         s_active_ip[16]   = "192.168.4.1";
static bool         s_dns_running = false;
static TaskHandle_t s_dns_task = NULL;

/* Minimal wildcard DNS server (UDP 53) replying with 192.168.4.1 for all A queries in AP mode */
static void captive_dns_task(void *arg) {
    (void)arg;
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        ESP_LOGE(TAG, "Captive DNS socket failed");
        s_dns_running = false;
        s_dns_task = NULL;
        vTaskDelete(NULL);
        return;
    }

    struct sockaddr_in addr = { 0 };
    addr.sin_family      = AF_INET;
    addr.sin_port        = htons(53);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(sock);
        s_dns_running = false;
        s_dns_task = NULL;
        vTaskDelete(NULL);
        return;
    }

    struct timeval tv = { .tv_sec = 1, .tv_usec = 0 };
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    uint8_t buf[256];
    ESP_LOGI(TAG, "Captive portal DNS server listening on UDP 53 -> 192.168.4.1");

    while (s_dns_running) {
        struct sockaddr_in src = { 0 };
        socklen_t src_len = sizeof(src);
        int len = recvfrom(sock, buf, sizeof(buf) - 16, 0, (struct sockaddr *)&src, &src_len);
        if (len < 12) continue;

        /* Build standard DNS response pointing to 192.168.4.1 */
        buf[2] = 0x81; /* QR=1 (response), RD=1 */
        buf[3] = 0x80; /* RA=1, NOERROR */
        buf[6] = 0x00;
        buf[7] = 0x01; /* ANCOUNT = 1 */
        buf[8] = 0x00; buf[9] = 0x00;
        buf[10] = 0x00; buf[11] = 0x00;

        /* Append compressed name pointer (0xC00C) + Type A + Class IN + TTL 60 + 192.168.4.1 */
        static const uint8_t ans[16] = {
            0xC0, 0x0C, 0x00, 0x01, 0x00, 0x01,
            0x00, 0x00, 0x00, 0x3C, 0x00, 0x04,
            192, 168, 4, 1
        };
        memcpy(buf + len, ans, sizeof(ans));
        sendto(sock, buf, len + (int)sizeof(ans), 0, (struct sockaddr *)&src, src_len);
    }

    close(sock);
    s_dns_task = NULL;
    vTaskDelete(NULL);
}

static void start_captive_dns(void) {
    if (s_dns_running) return;
    s_dns_running = true;
    xTaskCreate(captive_dns_task, "sc_dns", 3072, NULL, 4, &s_dns_task);
}

static void stop_captive_dns(void) {
    s_dns_running = false;
}

static void start_ap_fallback(const char *reason) {
    ESP_LOGW(TAG, "Starting SoftAP + Captive Portal (%s)", reason);
    s_is_ap_mode = true;
    s_sta_retries = 0;
    snprintf(s_active_ssid, sizeof(s_active_ssid), "%s", SC_AP_SSID);
    snprintf(s_active_ip, sizeof(s_active_ip), "192.168.4.1");

    esp_wifi_stop();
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
    start_captive_dns();
    sc_wifi_notify_p4();
}

static void start_sta_connect(const char *ssid, const char *pass) {
    ESP_LOGI(TAG, "Attempting Wi-Fi STA connection to '%s'...", ssid);
    s_is_ap_mode = false;
    s_sta_retries = 0;
    snprintf(s_active_ssid, sizeof(s_active_ssid), "%s", ssid);
    snprintf(s_active_ip, sizeof(s_active_ip), "connecting");

    stop_captive_dns();
    esp_wifi_stop();

    wifi_config_t sta_cfg = { 0 };
    snprintf((char *)sta_cfg.sta.ssid, sizeof(sta_cfg.sta.ssid), "%s", ssid);
    snprintf((char *)sta_cfg.sta.password, sizeof(sta_cfg.sta.password), "%s", pass);
    sta_cfg.sta.threshold.authmode = (pass && pass[0] != '\0') ? WIFI_AUTH_WPA_WPA2_PSK : WIFI_AUTH_OPEN;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    esp_wifi_connect();
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED && !s_is_ap_mode) {
        s_sta_retries++;
        if (s_sta_retries <= SC_STA_MAX_RETRY) {
            ESP_LOGW(TAG, "STA disconnected, retry %d/%d...", s_sta_retries, SC_STA_MAX_RETRY);
            esp_wifi_connect();
        } else {
            start_ap_fallback("STA connection failed after max retries");
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = (ip_event_got_ip_t *)data;
        snprintf(s_active_ip, sizeof(s_active_ip), IPSTR, IP2STR(&ev->ip_info.ip));
        s_sta_retries = 0;
        s_is_ap_mode = false;
        stop_captive_dns();
        /* Disable Wi-Fi modem power-save (DTIM sleep) for sub-5ms WebSocket MIDI latency */
        esp_wifi_set_ps(WIFI_PS_NONE);
        ESP_LOGI(TAG, "Connected to Wi-Fi '%s' — IP: http://%s (WIFI_PS_NONE)", s_active_ssid, s_active_ip);
        sc_wifi_notify_p4();
    }
}

/* UDP discovery responder (UDP 5006): replies to "SYNTHCTRL_DISCOVER" with JSON */
static void udp_discovery_task(void *arg) {
    (void)arg;
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        vTaskDelete(NULL);
        return;
    }
    int yes = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes));

    struct sockaddr_in addr = { 0 };
    addr.sin_family      = AF_INET;
    addr.sin_port        = htons(SC_UDP_DISC_PORT);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(sock);
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "UDP discovery listening on port %d (send 'SYNTHCTRL_DISCOVER')", SC_UDP_DISC_PORT);
    char rx[64];
    char tx[220];
    for (;;) {
        struct sockaddr_in src = { 0 };
        socklen_t src_len = sizeof(src);
        int n = recvfrom(sock, rx, sizeof(rx) - 1, 0, (struct sockaddr *)&src, &src_len);
        if (n <= 0) continue;
        rx[n] = '\0';
        if (strstr(rx, "SYNTHCTRL_DISCOVER") != NULL) {
            int len = snprintf(tx, sizeof(tx),
                               "{\"name\":\"SynthCtrl\",\"hostname\":\"%s.local\",\"mode\":\"%s\","
                               "\"ssid\":\"%s\",\"ip\":\"%s\",\"http\":80,\"ws\":\"/ws\",\"version\":\"%s\"}",
                               SC_MDNS_HOSTNAME,
                               s_is_ap_mode ? "AP" : "STA",
                               s_active_ssid,
                               s_active_ip,
                               SC_FW_VERSION_STR);
            if (len > 0) {
                sendto(sock, tx, (size_t)len, 0, (struct sockaddr *)&src, src_len);
            }
        }
    }
}

static void init_mdns_service(void) {
    if (mdns_init() != ESP_OK) {
        ESP_LOGW(TAG, "mDNS init failed");
        return;
    }
    mdns_hostname_set(SC_MDNS_HOSTNAME);
    mdns_instance_name_set("SynthCtrl USB MIDI Sequencer");
    mdns_txt_item_t txt[] = {
        { "version", SC_FW_VERSION_STR },
        { "path", "/" },
        { "ws", "/ws" },
    };
    mdns_service_add("SynthCtrl Web UI", "_http", "_tcp", 80, txt, 3);
    mdns_service_add("SynthCtrl", "_synthctrl", "_tcp", 80, txt, 3);
    ESP_LOGI(TAG, "mDNS started: http://%s.local", SC_MDNS_HOSTNAME);
}

void sc_wifi_manager_init(void) {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t *ap_netif = esp_netif_create_default_wifi_ap();
    esp_netif_t *sta_netif = esp_netif_create_default_wifi_sta();
    if (ap_netif) esp_netif_set_hostname(ap_netif, SC_MDNS_HOSTNAME);
    if (sta_netif) esp_netif_set_hostname(sta_netif, SC_MDNS_HOSTNAME);

    init_mdns_service();
    xTaskCreate(udp_discovery_task, "sc_udp_disc", 3072, NULL, 3, NULL);

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));

    /* Check NVS for saved Wi-Fi credentials */
    char ssid[33] = { 0 };
    char pass[65] = { 0 };
    nvs_handle_t hdl;
    bool has_saved = false;
    if (nvs_open(SC_WIFI_NVS_NS, NVS_READONLY, &hdl) == ESP_OK) {
        size_t sl = sizeof(ssid), pl = sizeof(pass);
        if (nvs_get_str(hdl, "ssid", ssid, &sl) == ESP_OK && ssid[0] != '\0') {
            nvs_get_str(hdl, "pass", pass, &pl);
            has_saved = true;
        }
        nvs_close(hdl);
    }

    if (has_saved) {
        start_sta_connect(ssid, pass);
    } else {
        start_ap_fallback("no saved Wi-Fi credentials");
    }
}

/* --- HTTP Endpoints & Captive Portal Redirects --- */

static bool extract_json_str(const char *json, const char *key, char *out, size_t out_sz) {
    char pat[36];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t') p++;
    if (*p != ':') return false;
    p++;
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '"') return false;
    p++;
    size_t i = 0;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1] != '\0') p++;
        if (i + 1u < out_sz) out[i++] = *p;
        p++;
    }
    if (*p != '"') return false;
    out[i] = '\0';
    return true;
}

static void delayed_restart_task(void *arg) {
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(1000));
    ESP_LOGI(TAG, "Restarting ESP32-C6 to apply Wi-Fi settings...");
    esp_restart();
}

static esp_err_t wifi_status_handler(httpd_req_t *req) {
    char json[160];
    snprintf(json, sizeof(json), "{\"mode\":\"%s\",\"ssid\":\"%s\",\"ip\":\"%s\"}",
             s_is_ap_mode ? "AP" : "STA", s_active_ssid, s_active_ip);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, json, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t wifi_post_handler(httpd_req_t *req) {
    char body[256];
    int total = req->content_len < (int)(sizeof(body) - 1) ? req->content_len : (int)(sizeof(body) - 1);
    int received = 0;
    while (received < total) {
        int r = httpd_req_recv(req, body + received, total - received);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (r <= 0) {
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Incomplete body");
            return ESP_FAIL;
        }
        received += r;
    }
    if (received <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Empty body");
        return ESP_FAIL;
    }
    body[received] = '\0';

    char ssid[33] = { 0 };
    char pass[65] = { 0 };
    if (!extract_json_str(body, "ssid", ssid, sizeof(ssid)) || ssid[0] == '\0') {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Missing ssid");
        return ESP_FAIL;
    }
    extract_json_str(body, "password", pass, sizeof(pass));

    esp_err_t err = ESP_FAIL;
    nvs_handle_t hdl;
    if (nvs_open(SC_WIFI_NVS_NS, NVS_READWRITE, &hdl) == ESP_OK) {
        err = nvs_set_str(hdl, "ssid", ssid);
        if (err == ESP_OK) err = nvs_set_str(hdl, "pass", pass);
        if (err == ESP_OK) err = nvs_commit(hdl);
        nvs_close(hdl);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save Wi-Fi credentials to NVS (%s)", esp_err_to_name(err));
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "NVS save failed");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Saved Wi-Fi SSID '%s' to NVS — scheduling restart", ssid);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, "{\"ok\":true,\"restarting\":true,\"message\":\"Saved! Restarting ESP32-C6 to connect in STA mode.\"}", HTTPD_RESP_USE_STRLEN);

    xTaskCreate(delayed_restart_task, "wifi_rst", 3072, NULL, 5, NULL);
    return ESP_OK;
}

static esp_err_t wifi_forget_handler(httpd_req_t *req) {
    nvs_handle_t hdl;
    if (nvs_open(SC_WIFI_NVS_NS, NVS_READWRITE, &hdl) == ESP_OK) {
        nvs_erase_all(hdl);
        nvs_commit(hdl);
        nvs_close(hdl);
    }
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, "{\"ok\":true,\"restarting\":true,\"mode\":\"AP\"}", HTTPD_RESP_USE_STRLEN);
    xTaskCreate(delayed_restart_task, "wifi_rst", 3072, NULL, 5, NULL);
    return ESP_OK;
}

static esp_err_t captive_redirect_handler(httpd_req_t *req) {
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
    return httpd_resp_send(req, NULL, 0);
}

static esp_err_t http_404_error_handler(httpd_req_t *req, httpd_err_code_t err) {
    (void)err;
    if (s_is_ap_mode) {
        return captive_redirect_handler(req);
    }
    httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Not found");
    return ESP_FAIL;
}

void sc_wifi_notify_p4(void) {
    static uint16_t seq = 0;
    sc_wifi_status_t st = { 0 };
    st.is_ap = s_is_ap_mode ? 1u : 0u;
    snprintf(st.ssid, sizeof(st.ssid), "%s", s_active_ssid);
    snprintf(st.ip, sizeof(st.ip), "%s", s_active_ip);
    uint8_t frame[SC_PROTO_HEADER_SIZE + sizeof(st) + SC_PROTO_CRC_SIZE];
    size_t len = sc_proto_encode(frame, sizeof(frame), SC_MSG_WIFI_STATUS, seq++, &st, (uint16_t)sizeof(st));
    if (len > 0u) {
        sc_link_c6_send_raw(frame, len);
    }
}

void sc_wifi_register_endpoints(httpd_handle_t server) {
    static const httpd_uri_t u_status = { .uri = "/api/wifi/status", .method = HTTP_GET,  .handler = wifi_status_handler };
    static const httpd_uri_t u_post   = { .uri = "/api/wifi",        .method = HTTP_POST, .handler = wifi_post_handler };
    static const httpd_uri_t u_forget = { .uri = "/api/wifi/forget", .method = HTTP_POST, .handler = wifi_forget_handler };
    /* OS captive-portal detection endpoints */
    static const httpd_uri_t u_cp1 = { .uri = "/generate_204",        .method = HTTP_GET, .handler = captive_redirect_handler };
    static const httpd_uri_t u_cp2 = { .uri = "/hotspot-detect.html", .method = HTTP_GET, .handler = captive_redirect_handler };
    static const httpd_uri_t u_cp3 = { .uri = "/connecttest.txt",     .method = HTTP_GET, .handler = captive_redirect_handler };
    static const httpd_uri_t u_cp4 = { .uri = "/canonical.html",      .method = HTTP_GET, .handler = captive_redirect_handler };

    httpd_register_uri_handler(server, &u_status);
    httpd_register_uri_handler(server, &u_post);
    httpd_register_uri_handler(server, &u_forget);
    httpd_register_uri_handler(server, &u_cp1);
    httpd_register_uri_handler(server, &u_cp2);
    httpd_register_uri_handler(server, &u_cp3);
    httpd_register_uri_handler(server, &u_cp4);
    httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, http_404_error_handler);
}
