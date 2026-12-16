#include "board_pins.h"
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

void app_main(void) {
    ESP_LOGI(TAG, "SynthCtrl ESP32-P4 Firmware v%s (%s)", SC_FW_VERSION_STR, SC_BOARD_NAME);
    ESP_LOGI(TAG, "SDIO Link Pins: CLK=%d CMD=%d D0=%d D1=%d D2=%d D3=%d C6_RST=%d",
             SC_PIN_SDIO_CLK, SC_PIN_SDIO_CMD,
             SC_PIN_SDIO_D0, SC_PIN_SDIO_D1, SC_PIN_SDIO_D2, SC_PIN_SDIO_D3,
             SC_PIN_C6_RESET);

    /* Confirm OTA image is healthy to prevent automatic rollback */
    esp_ota_mark_app_valid_cancel_rollback();

    /* Initialize lock-free SPSC MIDI ring buffer (Core 1 -> Core 0) */
    sc_midi_ring_init(&s_midi_tx_ring);

    /* Core 0: USB Host MIDI stack */
    sc_usb_midi_host_init(&s_midi_tx_ring);

    /* Core 1: 480 PPQN 8-track real-time sequencer engine */
    sc_seq_init(&s_midi_tx_ring);

    ESP_LOGI(TAG, "SynthCtrl P4 ready (8 tracks, 8 MIDI preset slots, 480 PPQN)");
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}
