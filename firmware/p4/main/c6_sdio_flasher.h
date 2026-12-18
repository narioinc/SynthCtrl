#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Check if a staged ESP32-C6 firmware bundle ("SCC6") exists at offset 0x5E0000
 * inside the P4 `storage` partition (flash address 0xE00000).
 *
 * If present and valid, initializes SDIO Host Slot 1, prompts the user over serial
 * to briefly bridge P2 Pin 3 (GND) + Pin 4 (C6_IO9), flashes the ESP32-C6 over
 * SDIO with MD5 verification, erases the staging header on success, and deinitializes
 * the SDIO host so normal SynthCtrl startup can proceed.
 *
 * Must be called BEFORE sc_sd_init() and sc_link_p4_init().
 * Returns true if the C6 was successfully flashed on this boot.
 */
bool sc_c6_flash_check_and_run(void);

#ifdef __cplusplus
}
#endif
