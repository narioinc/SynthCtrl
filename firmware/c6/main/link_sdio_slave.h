#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*sc_c6_sdio_rx_cb_t)(const uint8_t *frame, size_t len);

/** Initialize ESP32-C6 hardware SDIO Slave link to ESP32-P4. */
void sc_link_c6_init(sc_c6_sdio_rx_cb_t on_rx);

/** Transmit a raw encoded SynthCtrl frame to ESP32-P4 over SDIO. */
bool sc_link_c6_send_raw(const uint8_t *frame, size_t len);

#ifdef __cplusplus
}
#endif
