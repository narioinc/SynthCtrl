#pragma once

#include "esp_http_server.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Register /api/ota/c6, /api/ota/p4, and /api/wifi endpoints on C6 HTTP server. */
void sc_c6_ota_register_endpoints(httpd_handle_t server);

/** Load saved Wi-Fi STA credentials (if any) and enable AP+STA dual mode. */
void sc_c6_wifi_load_sta_if_saved(void);

#ifdef __cplusplus
}
#endif
