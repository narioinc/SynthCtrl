#include "usb_midi_host.h"

#include <stdatomic.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "usb/usb_host.h"

static const char *TAG = "sc_usb_midi";

static sc_midi_ring_t  *s_tx_ring = NULL;
static _Atomic bool     s_connected = false;

static void usb_host_lib_task(void *arg) {
    (void)arg;
    usb_host_config_t host_cfg = {
        .skip_phy_setup = false,
        .intr_flags     = ESP_INTR_FLAG_LEVEL1,
    };
    esp_err_t err = usb_host_install(&host_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "usb_host_install failed: %s", esp_err_to_name(err));
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "USB Host library installed on Core %d (ready for M-VAVE FM-1 / class-compliant MIDI)",
             xPortGetCoreID());

    for (;;) {
        uint32_t event_flags = 0;
        usb_host_lib_handle_events(portMAX_DELAY, &event_flags);
        if (event_flags & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS) {
            usb_host_device_free_all();
        }
    }
}

static void usb_midi_tx_task(void *arg) {
    (void)arg;
    sc_usb_midi_pkt_t pkt;
    for (;;) {
        while (s_tx_ring && sc_midi_ring_pop(s_tx_ring, &pkt)) {
            /* Phase 1: Bulk OUT transfer dispatch hook (populated with active MIDI endpoint handle) */
            (void)pkt;
        }
        vTaskDelay(1);
    }
}

void sc_usb_midi_host_init(sc_midi_ring_t *tx_ring) {
    s_tx_ring = tx_ring;
    xTaskCreatePinnedToCore(usb_host_lib_task, "usb_host_lib", 4096, NULL, 19, NULL, 0);
    xTaskCreatePinnedToCore(usb_midi_tx_task,  "usb_midi_tx",  4096, NULL, 18, NULL, 0);
}

bool sc_usb_midi_host_is_connected(void) {
    return atomic_load_explicit(&s_connected, memory_order_relaxed);
}
