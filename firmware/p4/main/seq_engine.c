#include "seq_engine.h"

#include <string.h>

#include "driver/gptimer.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "freertos/task.h"

static const char *TAG = "sc_seq";

static sc_midi_ring_t   *s_tx_ring = NULL;
static sc_midi_ring_t   *s_rx_ring = NULL;
static TaskHandle_t      s_rt_task = NULL;
static gptimer_handle_t  s_gptimer = NULL;
static sc_sequencer_t    s_seq;
static portMUX_TYPE      s_seq_mux = portMUX_INITIALIZER_UNLOCKED;

static uint64_t calc_alarm_us(uint16_t bpm_x10) {
    if (bpm_x10 < 200u) bpm_x10 = 200u;
    if (bpm_x10 > 3000u) bpm_x10 = 3000u;
    return (uint64_t)600000000ULL / ((uint64_t)bpm_x10 * (uint64_t)SC_PPQN);
}

static bool IRAM_ATTR seq_timer_isr(gptimer_handle_t timer,
                                    const gptimer_alarm_event_data_t *edata,
                                    void *user_ctx) {
    (void)timer;
    (void)edata;
    (void)user_ctx;
    BaseType_t hp_woken = pdFALSE;
    if (s_rt_task != NULL) {
        vTaskNotifyGiveFromISR(s_rt_task, &hp_woken);
    }
    return hp_woken == pdTRUE;
}

static void drain_usb_midi_rx(void) {
    if (!s_rx_ring) return;
    sc_usb_midi_pkt_t pkt;
    while (sc_midi_ring_pop(s_rx_ring, &pkt)) {
        uint8_t status = pkt.midi[0];
        if (status == 0xFAu && s_seq.clock_source != SC_CLOCK_INTERNAL) {
            sc_sequencer_play(&s_seq, s_tx_ring);
        } else if (status == 0xFCu && s_seq.clock_source != SC_CLOCK_INTERNAL) {
            sc_sequencer_stop(&s_seq, s_tx_ring);
        } else if ((status & 0xF0u) == 0x90u && pkt.midi[2] > 0u) {
            uint8_t ch = status & 0x0Fu;
            uint8_t target_trk = (ch < SC_MAX_TRACKS) ? ch : 0u;
            sc_sequencer_handle_live_note_on(&s_seq, target_trk, pkt.midi[1], pkt.midi[2], s_tx_ring);
        }
    }
}

static void seq_rt_task(void *arg) {
    (void)arg;
    ESP_LOGI(TAG, "Core %d real-time 8-track sequencer loop active (480 PPQN)", xPortGetCoreID());

    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        portENTER_CRITICAL(&s_seq_mux);
        drain_usb_midi_rx();
        sc_sequencer_tick(&s_seq, s_tx_ring);
        portEXIT_CRITICAL(&s_seq_mux);
    }
}

void sc_seq_init(sc_midi_ring_t *tx_ring, sc_midi_ring_t *rx_ring) {
    s_tx_ring = tx_ring;
    s_rx_ring = rx_ring;
    sc_sequencer_init(&s_seq);

    /* Pin real-time sequencer loop exclusively to Core 1 at priority 22 */
    xTaskCreatePinnedToCore(seq_rt_task, "seq_rt", 6144, NULL, 22, &s_rt_task, 1);

    gptimer_config_t tcfg = {
        .clk_src       = GPTIMER_CLK_SRC_DEFAULT,
        .direction     = GPTIMER_COUNT_UP,
        .resolution_hz = 1000000, /* 1 us resolution */
    };
    ESP_ERROR_CHECK(gptimer_new_timer(&tcfg, &s_gptimer));

    gptimer_event_callbacks_t cbs = {
        .on_alarm = seq_timer_isr,
    };
    ESP_ERROR_CHECK(gptimer_register_event_callbacks(s_gptimer, &cbs, NULL));
    ESP_ERROR_CHECK(gptimer_enable(s_gptimer));

    gptimer_alarm_config_t acfg = {
        .alarm_count                = calc_alarm_us(s_seq.bpm_x10),
        .reload_count               = 0,
        .flags.auto_reload_on_alarm = true,
    };
    ESP_ERROR_CHECK(gptimer_set_alarm_action(s_gptimer, &acfg));
    ESP_ERROR_CHECK(gptimer_start(s_gptimer));
}

void sc_seq_play(void) {
    portENTER_CRITICAL(&s_seq_mux);
    sc_sequencer_play(&s_seq, s_tx_ring);
    portEXIT_CRITICAL(&s_seq_mux);
}

void sc_seq_stop(void) {
    portENTER_CRITICAL(&s_seq_mux);
    sc_sequencer_stop(&s_seq, s_tx_ring);
    portEXIT_CRITICAL(&s_seq_mux);
}

void sc_seq_set_bpm_x10(uint16_t bpm_x10) {
    if (bpm_x10 < 200u) bpm_x10 = 200u;
    if (bpm_x10 > 3000u) bpm_x10 = 3000u;
    portENTER_CRITICAL(&s_seq_mux);
    s_seq.bpm_x10 = bpm_x10;
    portEXIT_CRITICAL(&s_seq_mux);
    if (s_gptimer) {
        gptimer_alarm_config_t acfg = {
            .alarm_count                = calc_alarm_us(bpm_x10),
            .reload_count               = 0,
            .flags.auto_reload_on_alarm = true,
        };
        gptimer_set_alarm_action(s_gptimer, &acfg);
    }
}

void sc_seq_dispatch_frame(const sc_frame_header_t *hdr, const uint8_t *payload) {
    if (!hdr) return;

    switch ((sc_msg_type_t)hdr->type) {
        case SC_MSG_LIVE_MIDI:
        case SC_MSG_BLE_MIDI_RX:
            if (payload && hdr->payload_len >= 4u && s_tx_ring) {
                uint16_t count = hdr->payload_len / 4u;
                for (uint16_t i = 0; i < count; ++i) {
                    sc_usb_midi_pkt_t pkt;
                    memcpy(&pkt, payload + (i * 4u), 4u);
                    sc_midi_ring_push(s_tx_ring, pkt);
                }
            }
            break;

        case SC_MSG_TRANSPORT_PLAY:
            sc_seq_play();
            break;

        case SC_MSG_TRANSPORT_STOP:
            sc_seq_stop();
            break;

        case SC_MSG_TRANSPORT_CONT:
            portENTER_CRITICAL(&s_seq_mux);
            sc_sequencer_continue(&s_seq, s_tx_ring);
            portEXIT_CRITICAL(&s_seq_mux);
            break;

        case SC_MSG_RECORD_ARM:
            if (payload && hdr->payload_len >= 1u) {
                portENTER_CRITICAL(&s_seq_mux);
                s_seq.recording = payload[0] ? 1u : 0u;
                portEXIT_CRITICAL(&s_seq_mux);
            }
            break;

        case SC_MSG_SET_BPM:
            if (payload && hdr->payload_len >= 2u) {
                uint16_t bpm_x10;
                memcpy(&bpm_x10, payload, 2u);
                sc_seq_set_bpm_x10(bpm_x10);
            }
            break;

        case SC_MSG_MUTE_SOLO:
            if (payload && hdr->payload_len >= 3u && payload[0] < SC_MAX_TRACKS) {
                portENTER_CRITICAL(&s_seq_mux);
                s_seq.tracks[payload[0]].muted = payload[1] ? 1u : 0u;
                s_seq.tracks[payload[0]].solo  = payload[2] ? 1u : 0u;
                portEXIT_CRITICAL(&s_seq_mux);
            }
            break;

        case SC_MSG_PATTERN_CLEAR:
            if (payload && hdr->payload_len >= 1u && payload[0] < SC_MAX_TRACKS) {
                portENTER_CRITICAL(&s_seq_mux);
                sc_sequencer_clear_track(&s_seq, payload[0]);
                portEXIT_CRITICAL(&s_seq_mux);
            }
            break;

        case SC_MSG_EUCLIDEAN_GEN:
            if (payload && hdr->payload_len >= 6u && payload[0] < SC_MAX_TRACKS) {
                portENTER_CRITICAL(&s_seq_mux);
                sc_sequencer_clear_track(&s_seq, payload[0]);
                sc_sequencer_generate_euclidean(&s_seq, payload[0], payload[1],
                                                payload[2], payload[3], payload[4],
                                                payload[5], SC_TICKS_PER_16TH / 2u);
                portEXIT_CRITICAL(&s_seq_mux);
            }
            break;

        case SC_MSG_PRESET_RESET:
            if (payload && hdr->payload_len >= 1u && payload[0] < SC_PRESET_SLOTS) {
                portENTER_CRITICAL(&s_seq_mux);
                sc_preset_reset_slot(&s_seq.presets[payload[0]], payload[0]);
                sc_sequencer_apply_preset_slot(&s_seq, payload[0]);
                portEXIT_CRITICAL(&s_seq_mux);
            }
            break;

        default:
            break;
    }
}

sc_playhead_status_t sc_seq_get_status(bool usb_connected) {
    portENTER_CRITICAL(&s_seq_mux);
    sc_playhead_status_t st = sc_sequencer_get_status(&s_seq, usb_connected);
    portEXIT_CRITICAL(&s_seq_mux);
    return st;
}

sc_sequencer_t *sc_seq_get_engine(void) {
    return &s_seq;
}
