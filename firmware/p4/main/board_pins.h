#pragma once

/*
 * Waveshare ESP32-P4-WIFI6-DEV-KIT Hardware Pin Mapping
 * Onboard 4-bit SDIO interconnect between ESP32-P4 (Host) and ESP32-C6 (Slave)
 */
#define SC_BOARD_NAME         "Waveshare ESP32-P4-WIFI6-DEV-KIT"

#define SC_PIN_SDIO_CLK       18
#define SC_PIN_SDIO_CMD       19
#define SC_PIN_SDIO_D0        14
#define SC_PIN_SDIO_D1        15
#define SC_PIN_SDIO_D2        16
#define SC_PIN_SDIO_D3        17
#define SC_PIN_C6_RESET       54 /* Active-low enable/reset to ESP32-C6 */

/* Onboard TF / MicroSD Card Slot (SDMMC Slot 0 on Waveshare ESP32-P4-WIFI6-DEV-KIT) */
#define SC_PIN_TF_CLK         43
#define SC_PIN_TF_CMD         44
#define SC_PIN_TF_D0          39
#define SC_PIN_TF_D1          40
#define SC_PIN_TF_D2          41
#define SC_PIN_TF_D3          42
#define SC_PIN_TF_PWR         45
