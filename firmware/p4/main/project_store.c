#include "project_store.h"

#include <stdio.h>
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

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
