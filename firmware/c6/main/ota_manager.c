#include "ota_manager.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "link_sdio_slave.h"
#include "sc_protocol.h"

static const char *TAG = "sc_ota_c6";

static void delayed_restart_task(void *arg) {
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
}

static esp_err_t ota_c6_post_handler(httpd_req_t *req) {
    if (req->content_len <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Empty firmware body");
        return ESP_FAIL;
    }

    const esp_partition_t *part = esp_ota_get_next_update_partition(NULL);
    if (!part) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "No inactive OTA slot");
        return ESP_FAIL;
    }

    esp_ota_handle_t ota_hdl = 0;
    esp_err_t err = esp_ota_begin(part, (size_t)req->content_len, &ota_hdl);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "esp_ota_begin failed");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "C6 OTA started -> %s (%d bytes)", part->label, req->content_len);
    uint8_t buf[1024];
    int remaining = req->content_len;
    int total_written = 0;

    while (remaining > 0) {
        int to_read = remaining < (int)sizeof(buf) ? remaining : (int)sizeof(buf);
        int r = httpd_req_recv(req, (char *)buf, to_read);
        if (r <= 0) {
            if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
            esp_ota_abort(ota_hdl);
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Upload interrupted");
            return ESP_FAIL;
        }
        if (esp_ota_write(ota_hdl, buf, (size_t)r) != ESP_OK) {
            esp_ota_abort(ota_hdl);
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Flash write failed");
            return ESP_FAIL;
        }
        remaining -= r;
        total_written += r;
    }

    if (esp_ota_end(ota_hdl) != ESP_OK || esp_ota_set_boot_partition(part) != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA verification failed");
        return ESP_FAIL;
    }

    char resp[128];
    snprintf(resp, sizeof(resp), "{\"ok\":true,\"target\":\"c6\",\"bytes\":%d,\"rebooting\":true}", total_written);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, resp, HTTPD_RESP_USE_STRLEN);

    ESP_LOGI(TAG, "C6 OTA complete (%d bytes); scheduling reboot", total_written);
    xTaskCreate(delayed_restart_task, "c6_reboot", 2048, NULL, 5, NULL);
    return ESP_OK;
}

static bool send_p4_frame(sc_msg_type_t type, uint16_t seq, const void *payload, uint16_t len) {
    uint8_t frame[SC_PROTO_MAX_FRAME];
    size_t flen = sc_proto_encode(frame, sizeof(frame), type, seq, payload, len);
    if (flen == 0u) return false;
    return sc_link_c6_send_raw(frame, flen);
}

static esp_err_t ota_p4_post_handler(httpd_req_t *req) {
    if (req->content_len <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Empty P4 firmware body");
        return ESP_FAIL;
    }

    uint16_t seq = 1u;
    uint8_t begin_payload[36];
    memset(begin_payload, 0, sizeof(begin_payload));
    uint32_t total_size = (uint32_t)req->content_len;
    memcpy(begin_payload, &total_size, sizeof(uint32_t));

    if (!send_p4_frame(SC_MSG_OTA_BEGIN, seq++, begin_payload, (uint16_t)sizeof(begin_payload))) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "SDIO link to P4 unavailable");
        return ESP_FAIL;
    }
    vTaskDelay(pdMS_TO_TICKS(20));

    uint8_t chunk_payload[4 + 960];
    int remaining = req->content_len;
    uint32_t offset = 0;

    while (remaining > 0) {
        int to_read = remaining < 960 ? remaining : 960;
        int r = httpd_req_recv(req, (char *)(chunk_payload + 4), to_read);
        if (r <= 0) {
            if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "P4 upload interrupted");
            return ESP_FAIL;
        }
        memcpy(chunk_payload, &offset, sizeof(uint32_t));
        if (!send_p4_frame(SC_MSG_OTA_CHUNK, seq++, chunk_payload, (uint16_t)(4 + r))) {
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "SDIO chunk relay failed");
            return ESP_FAIL;
        }
        offset += (uint32_t)r;
        remaining -= r;
        vTaskDelay(1);
    }

    send_p4_frame(SC_MSG_OTA_END_VERIFY, seq++, NULL, 0);
    vTaskDelay(pdMS_TO_TICKS(50));
    send_p4_frame(SC_MSG_OTA_REBOOT, seq++, NULL, 0);

    char resp[128];
    snprintf(resp, sizeof(resp), "{\"ok\":true,\"target\":\"p4\",\"bytes\":%lu,\"rebooting\":true}",
             (unsigned long)offset);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, resp, HTTPD_RESP_USE_STRLEN);
    ESP_LOGI(TAG, "Relayed %lu bytes P4 OTA over SDIO", (unsigned long)offset);
    return ESP_OK;
}

void sc_c6_ota_register_endpoints(httpd_handle_t server) {
    static const httpd_uri_t uri_ota_c6 = {
        .uri = "/api/ota/c6", .method = HTTP_POST, .handler = ota_c6_post_handler
    };
    static const httpd_uri_t uri_ota_p4 = {
        .uri = "/api/ota/p4", .method = HTTP_POST, .handler = ota_p4_post_handler
    };
    httpd_register_uri_handler(server, &uri_ota_c6);
    httpd_register_uri_handler(server, &uri_ota_p4);
}
