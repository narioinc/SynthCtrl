#pragma once

#include "esp_http_server.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Initialize ESP32-C6 STA-first Wi-Fi manager:
 *  - If saved credentials exist in NVS, boots into WIFI_MODE_STA and attempts connection.
 *  - If no credentials exist OR connection fails after retries, falls back to WIFI_MODE_AP
 *    ("SynthCtrl") + Captive Portal wildcard DNS server (UDP 53 -> 192.168.4.1).
 */
void sc_wifi_manager_init(void);

/** Register /api/wifi, /api/wifi/status, /api/wifi/scan, /api/wifi/forget & captive-portal redirects. */
void sc_wifi_register_endpoints(httpd_handle_t server);

/** Send current Wi-Fi mode, SSID, and IP to ESP32-P4 over SDIO for serial logging. */
void sc_wifi_notify_p4(void);

#ifdef __cplusplus
}
#endif
