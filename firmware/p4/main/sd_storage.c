#include "sd_storage.h"

#include <dirent.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "board_pins.h"
#include "driver/gpio.h"
#include "driver/sdmmc_host.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "link_sdio_host.h"
#include "sd_pwr_ctrl_by_on_chip_ldo.h"
#include "sdmmc_cmd.h"

static const char *TAG = "sc_sd";
static const char *MOUNT_PT = "/sdcard";
static const char *FM1_DIR  = "/sdcard/fm1";

static _Atomic bool   s_mounted = false;
static sdmmc_card_t  *s_card = NULL;
static sd_pwr_ctrl_handle_t s_pwr_ctrl = NULL;
static FILE          *s_active_file = NULL;
static FILE          *s_read_file = NULL;

void sc_sd_init(void) {
    /* Enable MicroSD VDD switch if wired */
    gpio_config_t pwr_cfg = {
        .pin_bit_mask = (1ULL << SC_PIN_TF_PWR),
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    gpio_config(&pwr_cfg);
    gpio_set_level(SC_PIN_TF_PWR, 0);

    esp_vfs_fat_sdmmc_mount_config_t mount_cfg = {
        .format_if_mount_failed = false,
        .max_files              = 4,
        .allocation_unit_size   = 16 * 1024,
    };

    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.slot         = SDMMC_HOST_SLOT_0;
    host.max_freq_khz = SDMMC_FREQ_HIGHSPEED;
    host.flags       |= SDMMC_HOST_FLAG_ALLOC_ALIGNED_BUF;

    /* Waveshare ESP32-P4-WIFI6-DEV-KIT powers SDMMC Slot 0 IO via internal LDO_VO4 */
    sd_pwr_ctrl_ldo_config_t ldo_cfg = { .ldo_chan_id = 4 };
    if (sd_pwr_ctrl_new_on_chip_ldo(&ldo_cfg, &s_pwr_ctrl) == ESP_OK) {
        host.pwr_ctrl_handle = s_pwr_ctrl;
    }

    sdmmc_slot_config_t slot_cfg = SDMMC_SLOT_CONFIG_DEFAULT();
    slot_cfg.width = 4;
    slot_cfg.clk   = SC_PIN_TF_CLK;
    slot_cfg.cmd   = SC_PIN_TF_CMD;
    slot_cfg.d0    = SC_PIN_TF_D0;
    slot_cfg.d1    = SC_PIN_TF_D1;
    slot_cfg.d2    = SC_PIN_TF_D2;
    slot_cfg.d3    = SC_PIN_TF_D3;

    /* Silence noisy SDMMC/VFS error logs when probing an optional/empty TF slot */
    static const char *quiet_tags[] = {
        "sdmmc_common", "sdmmc_cmd", "sdmmc_sd", "sdmmc_io",
        "sdmmc_req", "vfs_fat_sdmmc", "sdmmc_periph"
    };
    const size_t n_tags = sizeof(quiet_tags) / sizeof(quiet_tags[0]);
    esp_log_level_t prev_levels[sizeof(quiet_tags) / sizeof(quiet_tags[0])];
    for (size_t i = 0; i < n_tags; ++i) {
        prev_levels[i] = esp_log_level_get(quiet_tags[i]);
        esp_log_level_set(quiet_tags[i], ESP_LOG_NONE);
    }

    esp_err_t err = esp_vfs_fat_sdmmc_mount(MOUNT_PT, &host, &slot_cfg, &mount_cfg, &s_card);

    for (size_t i = 0; i < n_tags; ++i) {
        esp_log_level_set(quiet_tags[i], prev_levels[i]);
    }

    if (err != ESP_OK) {
        ESP_LOGD(TAG, "No MicroSD card detected (%s)", esp_err_to_name(err));
        atomic_store_explicit(&s_mounted, false, memory_order_release);
        return;
    }

    mkdir(FM1_DIR, 0775);
    atomic_store_explicit(&s_mounted, true, memory_order_release);
    ESP_LOGI(TAG, "MicroSD card mounted at %s (%llu MB) — /sdcard/fm1 ready",
             MOUNT_PT,
             ((unsigned long long)s_card->csd.capacity) * s_card->csd.sector_size / (1024ULL * 1024ULL));
}

bool sc_sd_is_mounted(void) {
    return atomic_load_explicit(&s_mounted, memory_order_acquire);
}

static void close_active_file(void) {
    if (s_active_file) {
        fflush(s_active_file);
        fclose(s_active_file);
        s_active_file = NULL;
    }
}

static void close_read_file(void) {
    if (s_read_file) {
        fclose(s_read_file);
        s_read_file = NULL;
    }
}

static size_t sanitize_basename(const uint8_t *payload, uint16_t len, char *out, size_t out_cap) {
    size_t n = len < out_cap - 1 ? len : out_cap - 1;
    size_t out_i = 0;
    for (size_t i = 0; i < n && payload[i] != '\0'; ++i) {
        char c = (char)payload[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_') {
            out[out_i++] = c;
        }
    }
    out[out_i] = '\0';
    return out_i;
}

static void send_next_read_chunk(void) {
    uint8_t buf[960];
    if (!s_read_file) {
        sc_link_p4_send(SC_MSG_SD_READ_DATA, NULL, 0u);
        return;
    }
    size_t n = fread(buf, 1, sizeof(buf), s_read_file);
    if (n == 0u) {
        close_read_file();
    }
    sc_link_p4_send(SC_MSG_SD_READ_DATA, n > 0u ? buf : NULL, (uint16_t)n);
}

bool sc_sd_handle_frame(const sc_frame_header_t *hdr, const uint8_t *payload) {
    if (!hdr) return false;
    switch ((sc_msg_type_t)hdr->type) {
        case SC_MSG_SD_WRITE_BEGIN: {
            close_active_file();
            if (!sc_sd_is_mounted() || !payload || hdr->payload_len == 0) {
                ESP_LOGD(TAG, "Ignored SD write: no MicroSD card present");
                return true;
            }
            char name[96];
            if (sanitize_basename(payload, hdr->payload_len, name, sizeof(name)) == 0) return true;
            char path[140];
            snprintf(path, sizeof(path), "%s/%s", FM1_DIR, name);
            s_active_file = fopen(path, "wb");
            if (s_active_file) {
                ESP_LOGI(TAG, "Saving FM-1 firmware to SD: %s", path);
            } else {
                ESP_LOGE(TAG, "Failed to open %s for writing", path);
            }
            return true;
        }

        case SC_MSG_SD_WRITE_CHUNK: {
            if (s_active_file && payload && hdr->payload_len > 0) {
                fwrite(payload, 1, hdr->payload_len, s_active_file);
            }
            return true;
        }

        case SC_MSG_SD_WRITE_END: {
            close_active_file();
            ESP_LOGI(TAG, "Closed FM-1 firmware file on SD");
            return true;
        }

        case SC_MSG_SD_LIST_REQ: {
            char list_buf[SC_PROTO_MAX_PAYLOAD];
            size_t used = 0;
            if (sc_sd_is_mounted()) {
                DIR *d = opendir(FM1_DIR);
                if (d) {
                    struct dirent *ent;
                    while ((ent = readdir(d)) != NULL) {
                        size_t len = strlen(ent->d_name);
                        bool is_fwsc = (len > 5 && strcmp(ent->d_name + len - 5, ".fwsc") == 0);
                        bool is_bin  = (len > 4 && strcmp(ent->d_name + len - 4, ".bin") == 0);
                        if (is_fwsc || is_bin) {
                            if (used + len + 1 < sizeof(list_buf)) {
                                memcpy(list_buf + used, ent->d_name, len);
                                used += len;
                                list_buf[used++] = '\n';
                            }
                        }
                    }
                    closedir(d);
                }
            }
            sc_link_p4_send(SC_MSG_SD_LIST_RESP, list_buf, (uint16_t)used);
            return true;
        }

        case SC_MSG_SD_READ_REQ: {
            close_read_file();
            if (!sc_sd_is_mounted() || !payload || hdr->payload_len == 0) {
                sc_link_p4_send(SC_MSG_SD_READ_DATA, NULL, 0u);
                return true;
            }
            char name[96];
            if (sanitize_basename(payload, hdr->payload_len, name, sizeof(name)) == 0) {
                sc_link_p4_send(SC_MSG_SD_READ_DATA, NULL, 0u);
                return true;
            }
            char path[140];
            snprintf(path, sizeof(path), "%s/%s", FM1_DIR, name);
            s_read_file = fopen(path, "rb");
            if (s_read_file) {
                ESP_LOGI(TAG, "Streaming FM-1 file from SD: %s", path);
            } else {
                ESP_LOGW(TAG, "Could not open %s for reading", path);
            }
            send_next_read_chunk();
            return true;
        }

        case SC_MSG_SD_READ_NEXT: {
            send_next_read_chunk();
            return true;
        }

        default:
            return false;
    }
}
