#include "c6_sdio_flasher.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "board_pins.h"
#include "driver/gpio.h"
#include "driver/sdmmc_host.h"
#include "esp32_sdio_port.h"
#include "esp_loader.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sc_protocol.h"

#define SC_C6_STAGE_MAGIC       0x36434353u /* "SCC6" little-endian */
#define SC_C6_STAGE_VERSION     1u
#define SC_C6_STAGE_PART_OFFSET 0x5E0000u   /* storage (0x820000) + 0x5E0000 = 0xE00000 */
#define SC_C6_STAGE_MAX_SEGS    4u
#define SC_C6_STAGE_BLOCK_SIZE  1024u

typedef struct __attribute__((packed)) {
    uint32_t target_addr;
    uint32_t data_offset;
    uint32_t data_size;
    uint32_t crc16;
} sc_c6_stage_seg_t;

typedef struct __attribute__((packed)) {
    uint32_t          magic;
    uint16_t          version;
    uint16_t          seg_count;
    sc_c6_stage_seg_t segs[SC_C6_STAGE_MAX_SEGS];
    uint16_t          header_crc16;
    uint16_t          reserved;
} sc_c6_stage_hdr_t;

static const char *TAG = "c6_flasher";

/*
 * On the Waveshare ESP32-P4-WIFI6-DEV-KIT, C6_IO9 (BOOT) is NOT wired to a P4 GPIO
 * (it is broken out on P2 Pin 4 next to GND on P2 Pin 3). Override enter_bootloader
 * to pulse C6_RST (GPIO54) without toggling an invalid boot_pin.
 */
static esp_loader_error_t c6_sdio_init_no_bootpin(esp_loader_port_t *port) {
    esp32_sdio_port_t *p = container_of(port, esp32_sdio_port_t, port);

    p->_card_config = (sdmmc_host_t)SDMMC_HOST_DEFAULT();
    p->_card_config.flags = SDMMC_HOST_FLAG_4BIT | SDMMC_HOST_FLAG_ALLOC_ALIGNED_BUF;
    p->_card_config.max_freq_khz = p->max_freq_khz;
    p->_card_config.slot = p->slot;

    if (sdmmc_host_init() != ESP_OK) {
        return ESP_LOADER_ERROR_FAIL;
    }

    sdmmc_slot_config_t slot_cfg = SDMMC_SLOT_CONFIG_DEFAULT();
    slot_cfg.flags = SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
    slot_cfg.width = 4;
    slot_cfg.clk   = p->sdio_clk_pin;
    slot_cfg.cmd   = p->sdio_cmd_pin;
    slot_cfg.d0    = p->sdio_d0_pin;
    slot_cfg.d1    = p->sdio_d1_pin;
    slot_cfg.d2    = p->sdio_d2_pin;
    slot_cfg.d3    = p->sdio_d3_pin;

    if (sdmmc_host_init_slot(p->slot, &slot_cfg) != ESP_OK) {
        sdmmc_host_deinit();
        return ESP_LOADER_ERROR_FAIL;
    }
    p->_host_driver_needs_deinit = true;

    gpio_reset_pin(p->reset_pin);
    gpio_set_pull_mode(p->reset_pin, GPIO_PULLUP_ONLY);
    gpio_set_direction(p->reset_pin, GPIO_MODE_OUTPUT);
    gpio_set_level(p->reset_pin, 1);
    return ESP_LOADER_SUCCESS;
}

static void c6_sdio_deinit_no_bootpin(esp_loader_port_t *port) {
    esp32_sdio_port_t *p = container_of(port, esp32_sdio_port_t, port);
    free(p->_card.host.dma_aligned_buffer);
    p->_card.host.dma_aligned_buffer = NULL;
    if (p->_host_driver_needs_deinit) {
        sdmmc_host_deinit();
        p->_host_driver_needs_deinit = false;
    }
    gpio_reset_pin(p->reset_pin);
}

static void c6_manual_enter_bootloader(esp_loader_port_t *port) {
    esp32_sdio_port_t *p = container_of(port, esp32_sdio_port_t, port);
    /* User holds P2 Pin 3 (GND) + Pin 4 (C6_IO9) while we pulse C6_RST */
    gpio_set_level(p->reset_pin, 0);
    usleep(100 * 1000);
    gpio_set_level(p->reset_pin, 1);
    usleep(50 * 1000);
}

static bool flash_segment(esp_loader_t *loader,
                          const esp_partition_t *part,
                          const sc_c6_stage_seg_t *seg,
                          uint8_t idx,
                          uint8_t total) {
    static uint8_t buf[SC_C6_STAGE_BLOCK_SIZE];
    if (seg->data_size == 0u || (seg->data_size & 3u) != 0u) {
        ESP_LOGE(TAG, "Segment %u invalid size (%lu)", (unsigned)(idx + 1u), (unsigned long)seg->data_size);
        return false;
    }

    ESP_LOGI(TAG, "[%u/%u] Flashing %lu bytes -> 0x%06lX (erasing...)",
             (unsigned)(idx + 1u), (unsigned)total,
             (unsigned long)seg->data_size, (unsigned long)seg->target_addr);

    esp_loader_flash_cfg_t cfg = {
        .offset      = seg->target_addr,
        .image_size  = seg->data_size,
        .block_size  = SC_C6_STAGE_BLOCK_SIZE,
        .skip_verify = false,
        .encrypt     = false,
    };

    esp_loader_error_t err = esp_loader_flash_start(loader, &cfg);
    if (err != ESP_LOADER_SUCCESS) {
        ESP_LOGE(TAG, "esp_loader_flash_start failed (err=%d)", (int)err);
        return false;
    }

    uint32_t remaining = seg->data_size;
    uint32_t written = 0u;
    int last_pct = -1;
    size_t src_base = (size_t)SC_C6_STAGE_PART_OFFSET + (size_t)seg->data_offset;

    while (remaining > 0u) {
        uint32_t chunk = remaining > SC_C6_STAGE_BLOCK_SIZE ? SC_C6_STAGE_BLOCK_SIZE : remaining;
        if (esp_partition_read(part, src_base + written, buf, chunk) != ESP_OK) {
            ESP_LOGE(TAG, "Failed to read staging partition at 0x%X", (unsigned)(src_base + written));
            return false;
        }
        err = esp_loader_flash_write(loader, &cfg, buf, chunk);
        if (err != ESP_LOADER_SUCCESS) {
            ESP_LOGE(TAG, "esp_loader_flash_write failed at +%lu (err=%d)", (unsigned long)written, (int)err);
            return false;
        }
        written += chunk;
        remaining -= chunk;

        int pct = (int)((written * 100u) / seg->data_size);
        if (pct >= last_pct + 10 || pct == 100) {
            ESP_LOGI(TAG, "  -> 0x%06lX: %d%%", (unsigned long)seg->target_addr, pct);
            last_pct = pct;
        }
    }

    err = esp_loader_flash_finish(loader, &cfg);
    if (err != ESP_LOADER_SUCCESS) {
        ESP_LOGE(TAG, "esp_loader_flash_finish / MD5 verify failed (err=%d)", (int)err);
        return false;
    }
    ESP_LOGI(TAG, "[%u/%u] OK (MD5 verified)", (unsigned)(idx + 1u), (unsigned)total);
    return true;
}

bool sc_c6_flash_check_and_run(void) {
    const esp_partition_t *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                                           ESP_PARTITION_SUBTYPE_ANY,
                                                           "storage");
    if (!part || (SC_C6_STAGE_PART_OFFSET + sizeof(sc_c6_stage_hdr_t)) > part->size) {
        return false;
    }

    sc_c6_stage_hdr_t hdr;
    if (esp_partition_read(part, SC_C6_STAGE_PART_OFFSET, &hdr, sizeof(hdr)) != ESP_OK) {
        return false;
    }
    if (hdr.magic != SC_C6_STAGE_MAGIC || hdr.version != SC_C6_STAGE_VERSION ||
        hdr.seg_count == 0u || hdr.seg_count > SC_C6_STAGE_MAX_SEGS) {
        return false;
    }

    uint16_t expected_crc = sc_crc16((const uint8_t *)&hdr, offsetof(sc_c6_stage_hdr_t, header_crc16));
    if (expected_crc != hdr.header_crc16) {
        ESP_LOGW(TAG, "Staged C6 bundle header CRC mismatch (got 0x%04X, expected 0x%04X) — skipping",
                 (unsigned)hdr.header_crc16, (unsigned)expected_crc);
        return false;
    }

    /* Validate bounds before touching SDIO */
    for (uint16_t i = 0; i < hdr.seg_count; ++i) {
        if ((size_t)SC_C6_STAGE_PART_OFFSET + hdr.segs[i].data_offset + hdr.segs[i].data_size > part->size) {
            ESP_LOGE(TAG, "Staged C6 segment %u out of partition bounds — skipping", (unsigned)(i + 1u));
            return false;
        }
    }

    ESP_LOGW(TAG, "==================================================================");
    ESP_LOGW(TAG, "STAGED ESP32-C6 FIRMWARE FOUND (%u segments) — SDIO FLASHER MODE", (unsigned)hdr.seg_count);
    ESP_LOGW(TAG, "Hold tweezers across P2 Pin 3 (GND) + Pin 4 (C6_IO9) now!");
    ESP_LOGW(TAG, "(The 2 adjacent pads closest to the 'ESP32-P4-WIFI6' text.)");
    ESP_LOGW(TAG, "Waiting up to 60 seconds for ESP32-C6 Joint Download Boot...");
    ESP_LOGW(TAG, "==================================================================");

    esp_loader_port_ops_t custom_ops = esp32_sdio_ops;
    custom_ops.init             = c6_sdio_init_no_bootpin;
    custom_ops.deinit           = c6_sdio_deinit_no_bootpin;
    custom_ops.enter_bootloader = c6_manual_enter_bootloader;

    esp32_sdio_port_t sdio_port = {
        .port.ops     = &custom_ops,
        .slot         = SDMMC_HOST_SLOT_1,
        .max_freq_khz = SDMMC_FREQ_DEFAULT,
        .sdio_clk_pin = (gpio_num_t)SC_PIN_SDIO_CLK,
        .sdio_cmd_pin = (gpio_num_t)SC_PIN_SDIO_CMD,
        .sdio_d0_pin  = (gpio_num_t)SC_PIN_SDIO_D0,
        .sdio_d1_pin  = (gpio_num_t)SC_PIN_SDIO_D1,
        .sdio_d2_pin  = (gpio_num_t)SC_PIN_SDIO_D2,
        .sdio_d3_pin  = (gpio_num_t)SC_PIN_SDIO_D3,
        .reset_pin    = (gpio_num_t)SC_PIN_C6_RESET,
        .boot_pin     = GPIO_NUM_NC,
        .bus_width    = SDIO_4BIT,
    };

    esp_loader_t loader;
    if (esp_loader_init_sdio(&loader, &sdio_port.port) != ESP_LOADER_SUCCESS) {
        ESP_LOGE(TAG, "Failed to initialize SDIO flasher port");
        return false;
    }

    bool connected = false;
    for (int attempt = 1; attempt <= 30; ++attempt) {
        esp_loader_connect_args_t conn = {
            .sync_timeout = 100,
            .trials       = 5,
        };
        if (esp_loader_connect(&loader, &conn) == ESP_LOADER_SUCCESS) {
            connected = true;
            break;
        }
        if ((attempt % 3) == 0) {
            ESP_LOGW(TAG, "Still waiting for C6 download mode (%d/30)... bridge P2 Pin 3 + Pin 4", attempt);
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    if (!connected) {
        ESP_LOGE(TAG, "Timed out waiting for ESP32-C6. Staged bundle kept — press RST to retry.");
        esp_loader_deinit(&loader);
        return false;
    }

    target_chip_t chip = esp_loader_get_target(&loader);
    ESP_LOGI(TAG, "Connected to target over SDIO (chip=%d). You may keep holding until done.", (int)chip);

    bool all_ok = true;
    for (uint16_t i = 0; i < hdr.seg_count; ++i) {
        if (!flash_segment(&loader, part, &hdr.segs[i], (uint8_t)i, (uint8_t)hdr.seg_count)) {
            all_ok = false;
            break;
        }
    }

    if (all_ok) {
        /* Clear staging header so future boots skip flashing */
        esp_err_t e = esp_partition_erase_range(part, SC_C6_STAGE_PART_OFFSET, 4096u);
        if (e != ESP_OK) {
            ESP_LOGW(TAG, "Could not clear staging header (%s)", esp_err_to_name(e));
        }
        ESP_LOGI(TAG, "==================================================================");
        ESP_LOGI(TAG, "SUCCESS! ESP32-C6 firmware flashed & MD5-verified over SDIO!");
        ESP_LOGI(TAG, "REMOVE tweezers from P2 Pin 3 + Pin 4 now.");
        ESP_LOGI(TAG, "Starting SynthCtrl normally in 5 seconds...");
        ESP_LOGI(TAG, "==================================================================");
        vTaskDelay(pdMS_TO_TICKS(5000));
        esp_loader_reset_target(&loader);
        vTaskDelay(pdMS_TO_TICKS(300));
    } else {
        ESP_LOGE(TAG, "C6 flashing failed. Staged bundle kept — press RST to retry.");
    }

    esp_loader_deinit(&loader);
    return all_ok;
}
