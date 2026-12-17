#pragma once

#include "esp_http_server.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Register /api/ota/c6 and /api/ota/p4 endpoints on C6 HTTP server. */
void sc_c6_ota_register_endpoints(httpd_handle_t server);

#ifdef __cplusplus
}
#endif
