#include "project_store.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "esp_log.h"
#include "esp_partition.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sc_protocol.h"
#include "sd_storage.h"

#define SC_PROJ_MAGIC     0x53435052u /* "SCPR" */
#define SC_PROJ_VERSION   1u
#define SC_PROJ_SLOT_STRIDE (128u * 1024u) /* 128 KB per slot in P4 storage partition */

typedef struct {
    uint32_t      magic;
    uint16_t      version;
    uint16_t      crc16;
    uint32_t      body_size;
    uint16_t      bpm_x10;
    uint8_t       active_preset_slot;
    uint8_t       song_len;
    sc_song_row_t song[SC_MAX_SONG_STEPS];
    sc_midi_lfo_t lfos[SC_MAX_TRACKS][SC_LFOS_PER_TRACK];
    sc_track_t    tracks[SC_MAX_TRACKS];
} sc_project_blob_t;

static const char *TAG = "sc_store";
static const char *NVS_NS = "sc_presets";

void sc_store_init(sc_midi_preset_t presets[SC_PRESET_SLOTS]) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    nvs_handle_t hdl;
    if (nvs_open(NVS_NS, NVS_READONLY, &hdl) != ESP_OK) {
        ESP_LOGI(TAG, "No saved presets yet; using factory defaults (Sloop, Jiant + 6 user slots)");
        return;
    }

    for (uint8_t i = 0; i < SC_PRESET_SLOTS; ++i) {
        char key[16];
        snprintf(key, sizeof(key), "slot_%u", (unsigned)i);
        size_t sz = sizeof(sc_midi_preset_t);
        if (nvs_get_blob(hdl, key, &presets[i], &sz) == ESP_OK && sz == sizeof(sc_midi_preset_t)) {
            ESP_LOGI(TAG, "Loaded preset slot %u: %s", (unsigned)(i + 1u), presets[i].name);
        }
    }
    nvs_close(hdl);
}

bool sc_store_save_preset(uint8_t slot_id, const sc_midi_preset_t *preset) {
    if (slot_id >= SC_PRESET_SLOTS || !preset) return false;
    nvs_handle_t hdl;
    if (nvs_open(NVS_NS, NVS_READWRITE, &hdl) != ESP_OK) return false;

    char key[16];
    snprintf(key, sizeof(key), "slot_%u", (unsigned)slot_id);
    esp_err_t err = nvs_set_blob(hdl, key, preset, sizeof(sc_midi_preset_t));
    if (err == ESP_OK) {
        err = nvs_commit(hdl);
    }
    nvs_close(hdl);
    return err == ESP_OK;
}

static const esp_partition_t *find_storage_part(void) {
    return esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                    ESP_PARTITION_SUBTYPE_ANY,
                                    "storage");
}

bool sc_store_save_project(uint8_t slot_id, const sc_sequencer_t *seq) {
    if (slot_id >= SC_PROJECT_SLOTS || !seq) return false;
    sc_project_blob_t *blob = (sc_project_blob_t *)calloc(1, sizeof(*blob));
    if (!blob) return false;

    blob->magic              = SC_PROJ_MAGIC;
    blob->version            = SC_PROJ_VERSION;
    blob->body_size          = (uint32_t)(sizeof(*blob) - offsetof(sc_project_blob_t, bpm_x10));
    blob->bpm_x10            = seq->bpm_x10;
    blob->active_preset_slot = seq->active_preset_slot;
    blob->song_len           = seq->song_len;
    memcpy(blob->song, seq->song, sizeof(blob->song));
    memcpy(blob->lfos, seq->lfos, sizeof(blob->lfos));
    memcpy(blob->tracks, seq->tracks, sizeof(blob->tracks));
    blob->crc16 = sc_crc16((const uint8_t *)&blob->bpm_x10, blob->body_size);

    bool ok = false;
    if (sc_sd_is_mounted()) {
        mkdir("/sdcard/projects", 0775);
        char path[64];
        snprintf(path, sizeof(path), "/sdcard/projects/proj_%u.scprj", (unsigned)slot_id);
        FILE *f = fopen(path, "wb");
        if (f) {
            ok = (fwrite(blob, 1, sizeof(*blob), f) == sizeof(*blob));
            fflush(f);
            fclose(f);
            ESP_LOGI(TAG, "Saved project slot %u to MicroSD (%s)", (unsigned)(slot_id + 1u), ok ? "ok" : "err");
        }
    }
    if (!ok) {
        const esp_partition_t *part = find_storage_part();
        size_t off = (size_t)slot_id * SC_PROJ_SLOT_STRIDE;
        size_t erase_sz = (sizeof(*blob) + 4095u) & ~4095u;
        if (part && (off + erase_sz) <= part->size) {
            if (esp_partition_erase_range(part, off, erase_sz) == ESP_OK &&
                esp_partition_write(part, off, blob, sizeof(*blob)) == ESP_OK) {
                ok = true;
                ESP_LOGI(TAG, "Saved project slot %u to P4 storage flash (%u B)",
                         (unsigned)(slot_id + 1u), (unsigned)sizeof(*blob));
            }
        }
    }
    free(blob);
    return ok;
}

bool sc_store_load_project(uint8_t slot_id, sc_sequencer_t *seq) {
    if (slot_id >= SC_PROJECT_SLOTS || !seq) return false;
    sc_project_blob_t *blob = (sc_project_blob_t *)calloc(1, sizeof(*blob));
    if (!blob) return false;

    bool read_ok = false;
    if (sc_sd_is_mounted()) {
        char path[64];
        snprintf(path, sizeof(path), "/sdcard/projects/proj_%u.scprj", (unsigned)slot_id);
        FILE *f = fopen(path, "rb");
        if (f) {
            read_ok = (fread(blob, 1, sizeof(*blob), f) == sizeof(*blob));
            fclose(f);
        }
    }
    if (!read_ok) {
        const esp_partition_t *part = find_storage_part();
        size_t off = (size_t)slot_id * SC_PROJ_SLOT_STRIDE;
        if (part && (off + sizeof(*blob)) <= part->size) {
            read_ok = (esp_partition_read(part, off, blob, sizeof(*blob)) == ESP_OK);
        }
    }

    bool ok = false;
    if (read_ok && blob->magic == SC_PROJ_MAGIC && blob->version == SC_PROJ_VERSION) {
        uint16_t expected = sc_crc16((const uint8_t *)&blob->bpm_x10,
                                     sizeof(*blob) - offsetof(sc_project_blob_t, bpm_x10));
        if (expected == blob->crc16) {
            seq->bpm_x10            = blob->bpm_x10;
            seq->active_preset_slot = blob->active_preset_slot < SC_PRESET_SLOTS ? blob->active_preset_slot : 0u;
            seq->song_len           = blob->song_len <= SC_MAX_SONG_STEPS ? blob->song_len : 0u;
            memcpy(seq->song, blob->song, sizeof(seq->song));
            memcpy(seq->lfos, blob->lfos, sizeof(seq->lfos));
            memcpy(seq->tracks, blob->tracks, sizeof(seq->tracks));
            memset(seq->last_cc_val, 0xFF, sizeof(seq->last_cc_val));
            ok = true;
            ESP_LOGI(TAG, "Loaded project slot %u (%u BPM x10)", (unsigned)(slot_id + 1u), (unsigned)seq->bpm_x10);
        }
    }
    free(blob);
    return ok;
}
