#include "board_pins.h"
#include "link_sdio_host.h"
#include "ota_receiver.h"
#include "project_store.h"
#include "sc_ringbuf.h"
#include "sc_version.h"
#include "seq_engine.h"
#include "usb_midi_host.h"

#include "esp_log.h"
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "synthctrl_p4";
static sc_midi_ring_t s_midi_tx_ring;
static sc_midi_ring_t s_midi_rx_ring;

static void on_c6_frame(const sc_frame_header_t *hdr, const uint8_t *payload) {
    if (sc_p4_ota_handle_frame(hdr, payload)) {
        return;
    }
    sc_seq_dispatch_frame(hdr, payload);
}

void app_main(void) {
    ESP_LOGI(TAG, "SynthCtrl ESP32-P4 Firmware v%s (%s)", SC_FW_VERSION_STR, SC_BOARD_NAME);
    esp_ota_mark_app_valid_cancel_rollback();

    /* Initialize lock-free SPSC MIDI ring buffers (Core 1 <-> Core 0) */
    sc_midi_ring_init(&s_midi_tx_ring);
    sc_midi_ring_init(&s_midi_rx_ring);

    /* Core 1: 480 PPQN 8-track real-time sequencer engine */
    sc_seq_init(&s_midi_tx_ring, &s_midi_rx_ring);

    /* Core 0: Load saved 8-slot MIDI presets from P4 NVS */
    sc_store_init(sc_seq_get_engine()->presets);

    /* Core 0: Class-compliant USB Host MIDI driver */
    sc_usb_midi_host_init(&s_midi_tx_ring, &s_midi_rx_ring);

    /* Core 0: 4-bit SDIO Host link to ESP32-C6 */
    sc_link_p4_init(on_c6_frame);

    ESP_LOGI(TAG, "SynthCtrl P4 online (8 tracks, 8 MIDI preset slots, 480 PPQN)");

    /* Stream playhead & USB status snapshots to ESP32-C6 at ~30 Hz when SDIO is ready */
    for (;;) {
        if (sc_link_p4_is_ready()) {
            sc_playhead_status_t st = sc_seq_get_status(sc_usb_midi_host_is_connected());
            sc_link_p4_send(SC_MSG_PLAYHEAD_TICK, &st, (uint16_t)sizeof(st));
        }
        vTaskDelay(pdMS_TO_TICKS(33));
    }
}
