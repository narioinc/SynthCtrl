#include "board_pins.h"
#include "c6_sdio_flasher.h"
#include "fm1_flasher.h"
#include "link_sdio_host.h"
#include "ota_receiver.h"
#include "project_store.h"
#include "sc_ringbuf.h"
#include "sc_version.h"
#include "sd_storage.h"
#include "seq_engine.h"
#include "usb_midi_host.h"

#include "esp_log.h"
#include "esp_ota_ops.h"
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "synthctrl_p4";
static sc_midi_ring_t s_midi_tx_ring;
static sc_midi_ring_t s_midi_rx_ring;
static sc_midi_ring_t s_sysex_rx_ring;

static uint32_t       s_c6_rx_frames = 0;
static char           s_c6_wifi_summary[64] = "unknown";

static void on_c6_frame(const sc_frame_header_t *hdr, const uint8_t *payload) {
    s_c6_rx_frames++;
    if (hdr->type == SC_MSG_WIFI_STATUS && payload && hdr->payload_len >= sizeof(sc_wifi_status_t)) {
        sc_wifi_status_t wst;
        memcpy(&wst, payload, sizeof(wst));
        wst.ssid[sizeof(wst.ssid) - 1] = '\0';
        wst.ip[sizeof(wst.ip) - 1] = '\0';
        char next[64];
        snprintf(next, sizeof(next), "%s(%s)", wst.is_ap ? "AP" : "STA", wst.ip);
        if (strcmp(next, s_c6_wifi_summary) != 0) {
            snprintf(s_c6_wifi_summary, sizeof(s_c6_wifi_summary), "%s", next);
            ESP_LOGI(TAG, "================================================");
            ESP_LOGI(TAG, "C6 Wi-Fi %s: SSID=\"%s\"  URL=http://%s (http://synthctrl.local)",
                     wst.is_ap ? "AP (Setup)" : "CONNECTED (STA)", wst.ssid, wst.ip);
            ESP_LOGI(TAG, "================================================");
        }
        return;
    }
    if (s_c6_rx_frames <= 10u ||
        hdr->type == SC_MSG_TRANSPORT_PLAY ||
        hdr->type == SC_MSG_TRANSPORT_STOP ||
        hdr->type == SC_MSG_MIDI_PANIC ||
        hdr->type == SC_MSG_PATTERN_SELECT ||
        hdr->type == SC_MSG_SONG_CONFIG ||
        hdr->type == SC_MSG_PROJECT_SAVE ||
        hdr->type == SC_MSG_PROJECT_LOAD ||
        hdr->type == SC_MSG_TRACK_CONFIG) {
        ESP_LOGI(TAG, "RX from C6: type=0x%02X len=%u (total=%lu)",
                 (unsigned)hdr->type, (unsigned)hdr->payload_len, (unsigned long)s_c6_rx_frames);
    }
    if (sc_p4_ota_handle_frame(hdr, payload)) {
        return;
    }
    if (sc_sd_handle_frame(hdr, payload)) {
        return;
    }
    if (sc_fm1_flasher_handle_frame(hdr, payload)) {
        return;
    }
    sc_seq_dispatch_frame(hdr, payload);
}

void app_main(void) {
    ESP_LOGI(TAG, "SynthCtrl ESP32-P4 Firmware v%s (%s)", SC_FW_VERSION_STR, SC_BOARD_NAME);
    esp_ota_mark_app_valid_cancel_rollback();

    /* If a staged ESP32-C6 firmware bundle is present (0xE00000), flash C6 over SDIO first */
    sc_c6_flash_check_and_run();

    /* Initialize lock-free SPSC MIDI ring buffers (Core 1 <-> Core 0) */
    sc_midi_ring_init(&s_midi_tx_ring);
    sc_midi_ring_init(&s_midi_rx_ring);
    sc_midi_ring_init(&s_sysex_rx_ring);

    /* Core 1: 480 PPQN 8-track real-time sequencer engine */
    sc_seq_init(&s_midi_tx_ring, &s_midi_rx_ring, &s_sysex_rx_ring);

    /* Core 0: Load saved 8-slot MIDI presets from P4 NVS */
    sc_store_init(sc_seq_get_engine()->presets);

    /* Core 0: Mount optional MicroSD (TF) card at /sdcard (required for FM-1 firmware storage) */
    sc_sd_init();

    /* Core 0: Class-compliant USB Host MIDI driver + native PSRAM FM-1 flasher */
    sc_usb_midi_host_init(&s_midi_tx_ring, &s_midi_rx_ring);
    sc_fm1_flasher_init(&s_midi_tx_ring, &s_sysex_rx_ring);

    /* Core 0: 4-bit SDIO Host link to ESP32-C6 */
    sc_link_p4_init(on_c6_frame);

    ESP_LOGI(TAG, "SynthCtrl P4 online (8 tracks, 8 MIDI preset slots, 480 PPQN)");

    /* Stream SysEx RX (1 kHz low-latency drain during FM-1 flashing) & playhead snapshots (~33 Hz) */
    uint8_t sysex_batch[SC_PROTO_MAX_PAYLOAD];
    uint32_t loop_cnt = 0;
    uint32_t sysex_quiet_ticks = 1000u;
    for (;;) {
        if (sc_link_p4_is_ready()) {
            /* Drain any incoming USB-MIDI SysEx packets from connected synth (unless native P4 FM-1 flasher owns it) */
            if (!sc_fm1_flasher_is_active()) {
                uint16_t off = 0;
                sc_usb_midi_pkt_t pkt;
                while ((off + 4u) <= sizeof(sysex_batch) && sc_midi_ring_pop(&s_sysex_rx_ring, &pkt)) {
                    sysex_batch[off++] = pkt.cin_cable;
                    sysex_batch[off++] = pkt.midi[0];
                    sysex_batch[off++] = pkt.midi[1];
                    sysex_batch[off++] = pkt.midi[2];
                }
                if (off > 0u) {
                    sc_link_p4_send(SC_MSG_SYSEX_RX, sysex_batch, off);
                    sysex_quiet_ticks = 0u;
                } else if (sysex_quiet_ticks < 1000u) {
                    sysex_quiet_ticks++;
                }
            }
            /* Normal ~33 Hz playhead; throttle to ~5 Hz during active SysEx flashing to keep SDIO/WS clear */
            uint32_t ph_div = (sc_fm1_flasher_is_active() || sysex_quiet_ticks < 200u) ? 200u : 30u;
            if ((loop_cnt % ph_div) == 0u) {
                sc_playhead_status_t st = sc_seq_get_status(sc_usb_midi_host_is_connected());
                st.sd_present = sc_sd_is_mounted() ? 1u : 0u;
                sc_link_p4_send(SC_MSG_PLAYHEAD_TICK, &st, (uint16_t)sizeof(st));
            }
        }
        if ((loop_cnt % 5000u) == 0u) {
            sc_playhead_status_t st = sc_seq_get_status(sc_usb_midi_host_is_connected());
            ESP_LOGI(TAG, "Status: sdio=%s wifi=%s usb_midi=%s sd=%s play=%u tick=%lu c6_rx=%lu",
                     sc_link_p4_is_ready() ? "UP" : "DOWN",
                     s_c6_wifi_summary,
                     st.usb_connected ? "YES" : "NO",
                     sc_sd_is_mounted() ? "YES" : "NO",
                     (unsigned)st.playing,
                     (unsigned long)st.tick,
                     (unsigned long)s_c6_rx_frames);
        }
        loop_cnt++;
        vTaskDelay(1);
    }
}
