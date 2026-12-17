#include "seq_engine.h"

#include <stdlib.h>
#include <string.h>

#include "driver/gptimer.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "freertos/task.h"
#include "project_store.h"

#define SC_LIVE_PATTERNS 8u

typedef struct {
    sc_track_t    tracks[SC_MAX_TRACKS];
    sc_midi_lfo_t lfos[SC_MAX_TRACKS][SC_LFOS_PER_TRACK];
    uint8_t       initialized;
} sc_pattern_slot_t;

static const char *TAG = "sc_seq";

static sc_midi_ring_t    *s_tx_ring = NULL;
static sc_midi_ring_t    *s_rx_ring = NULL;
static sc_midi_ring_t    *s_sysex_rx_ring = NULL;
static TaskHandle_t       s_rt_task = NULL;
static gptimer_handle_t   s_gptimer = NULL;
static sc_sequencer_t     s_seq;
static sc_pattern_slot_t *s_pat_bank = NULL;
static uint8_t            s_bank_loaded_idx = 0u;
static portMUX_TYPE       s_seq_mux = portMUX_INITIALIZER_UNLOCKED;

static void sync_pattern_bank_locked(void) {
    if (!s_pat_bank || !s_seq.pattern_change_pending) return;
    s_seq.pattern_change_pending = 0u;
    uint8_t next_idx = s_seq.active_pattern % SC_LIVE_PATTERNS;
    if (next_idx == s_bank_loaded_idx) return;

    /* Save outgoing active pattern */
    memcpy(s_pat_bank[s_bank_loaded_idx].tracks, s_seq.tracks, sizeof(s_seq.tracks));
    memcpy(s_pat_bank[s_bank_loaded_idx].lfos, s_seq.lfos, sizeof(s_seq.lfos));
    s_pat_bank[s_bank_loaded_idx].initialized = 1u;

    /* Load incoming pattern (or start blank keeping channel routing if never used) */
    if (s_pat_bank[next_idx].initialized) {
        memcpy(s_seq.tracks, s_pat_bank[next_idx].tracks, sizeof(s_seq.tracks));
        memcpy(s_seq.lfos, s_pat_bank[next_idx].lfos, sizeof(s_seq.lfos));
    } else {
        for (uint8_t t = 0; t < SC_MAX_TRACKS; ++t) {
            sc_sequencer_clear_track(&s_seq, t);
        }
    }
    memset(s_seq.last_cc_val, 0xFF, sizeof(s_seq.last_cc_val));
    s_bank_loaded_idx = next_idx;
}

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
        uint8_t cin = pkt.cin_cable & 0x0Fu;
        /* Forward USB-MIDI SysEx packets (CIN 4, 5, 6, 7) to Core 0 SDIO bridge for FM-1 Hub */
        if (cin >= 0x04u && cin <= 0x07u) {
            if (s_sysex_rx_ring) {
                sc_midi_ring_push(s_sysex_rx_ring, pkt);
            }
            continue;
        }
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
        sync_pattern_bank_locked();
        portEXIT_CRITICAL(&s_seq_mux);
    }
}

void sc_seq_init(sc_midi_ring_t *tx_ring, sc_midi_ring_t *rx_ring, sc_midi_ring_t *sysex_rx_ring) {
    s_tx_ring = tx_ring;
    s_rx_ring = rx_ring;
    s_sysex_rx_ring = sysex_rx_ring;
    sc_sequencer_init(&s_seq);
    s_pat_bank = (sc_pattern_slot_t *)heap_caps_calloc(SC_LIVE_PATTERNS, sizeof(sc_pattern_slot_t),
                                                       MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_pat_bank) {
        s_pat_bank = (sc_pattern_slot_t *)calloc(SC_LIVE_PATTERNS, sizeof(sc_pattern_slot_t));
    }
    if (s_pat_bank) {
        memcpy(s_pat_bank[0].tracks, s_seq.tracks, sizeof(s_seq.tracks));
        memcpy(s_pat_bank[0].lfos, s_seq.lfos, sizeof(s_seq.lfos));
        s_pat_bank[0].initialized = 1u;
    }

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
            if (payload && hdr->payload_len >= 4u && s_tx_ring) {
                uint16_t count = hdr->payload_len / 4u;
                for (uint16_t i = 0; i < count; ++i) {
                    sc_usb_midi_pkt_t pkt;
                    memcpy(&pkt, payload + (i * 4u), 4u);
                    sc_midi_ring_push(s_tx_ring, pkt);
                }
            }
            break;

        case SC_MSG_MIDI_PANIC:
            portENTER_CRITICAL(&s_seq_mux);
            sc_sequencer_panic(&s_seq, s_tx_ring);
            portEXIT_CRITICAL(&s_seq_mux);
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

        case SC_MSG_LFO_CONFIG:
            if (payload && hdr->payload_len >= 9u && payload[0] < SC_MAX_TRACKS && payload[1] < SC_LFOS_PER_TRACK) {
                uint16_t period = 1920u;
                memcpy(&period, payload + 7u, 2u);
                sc_midi_lfo_t cfg = {
                    .enabled      = payload[2] ? 1u : 0u,
                    .wave         = payload[3],
                    .cc_num       = payload[4] & 0x7Fu,
                    .depth        = payload[5] > 63u ? 63u : payload[5],
                    .offset       = payload[6] & 0x7Fu,
                    .period_ticks = period,
                };
                portENTER_CRITICAL(&s_seq_mux);
                sc_sequencer_set_lfo(&s_seq, payload[0], payload[1], &cfg);
                portEXIT_CRITICAL(&s_seq_mux);
            }
            break;

        case SC_MSG_TRACK_CONFIG:
            if (payload && hdr->payload_len >= 5u && payload[0] < SC_MAX_TRACKS) {
                portENTER_CRITICAL(&s_seq_mux);
                sc_track_t *trk = &s_seq.tracks[payload[0]];
                trk->midi_channel = payload[1] & 0x0Fu;
                trk->length_steps = (payload[2] >= 1u && payload[2] <= SC_MAX_STEPS) ? payload[2] : 16u;
                trk->swing_pct    = (payload[3] >= 50u && payload[3] <= 75u) ? payload[3] : 50u;
                trk->clk_div      = payload[4];
                if (hdr->payload_len >= 7u && payload[5] != 0xFFu && s_tx_ring) {
                    /* Send Bank Select (CC 0) + Program Change immediately if specified */
                    trk->bank_msb    = payload[5] & 0x7Fu;
                    trk->program_num = payload[6] & 0x7Fu;
                    uint8_t ch = trk->midi_channel;
                    sc_midi_ring_push(s_tx_ring, sc_midi_make_3b(0, (uint8_t)(0xB0u | ch), 0u, trk->bank_msb));
                    sc_usb_midi_pkt_t pc = { .cin_cable = 0x0Cu, .midi = { (uint8_t)(0xC0u | ch), trk->program_num, 0u } };
                    sc_midi_ring_push(s_tx_ring, pc);
                }
                portEXIT_CRITICAL(&s_seq_mux);
            }
            break;

        case SC_MSG_NOTE_UPSERT:
            if (payload && hdr->payload_len >= 13u && payload[0] < SC_MAX_TRACKS) {
                uint32_t start_tick = 0;
                uint16_t gate_ticks = 120u;
                memcpy(&start_tick, payload + 1u, 4u);
                memcpy(&gate_ticks, payload + 5u, 2u);
                sc_note_event_t ev = {
                    .start_tick   = start_tick,
                    .gate_ticks   = gate_ticks,
                    .micro_offset = (int8_t)payload[7],
                    .pitch        = payload[8] & 0x7Fu,
                    .velocity     = payload[9] & 0x7Fu,
                    .probability  = payload[10] > 100u ? 100u : payload[10],
                    .ratchet      = (payload[11] >= 1u && payload[11] <= 8u) ? payload[11] : 1u,
                    .condition    = payload[12],
                    .active       = 1u,
                };
                portENTER_CRITICAL(&s_seq_mux);
                sc_sequencer_add_note(&s_seq, payload[0], &ev);
                portEXIT_CRITICAL(&s_seq_mux);
            }
            break;

        case SC_MSG_CC_POINT_SET:
            if (payload && hdr->payload_len >= 9u && payload[0] < SC_MAX_TRACKS) {
                uint32_t tick = 0;
                memcpy(&tick, payload + 3u, 4u);
                portENTER_CRITICAL(&s_seq_mux);
                sc_sequencer_set_cc_point(&s_seq, payload[0], payload[1], payload[2],
                                          tick, payload[7], payload[8] != 0u);
                portEXIT_CRITICAL(&s_seq_mux);
            }
            break;

        case SC_MSG_PATTERN_SELECT:
            if (payload && hdr->payload_len >= 1u) {
                bool immediate = (hdr->payload_len >= 2u && payload[1] != 0u);
                portENTER_CRITICAL(&s_seq_mux);
                sc_sequencer_queue_pattern(&s_seq, payload[0], immediate);
                sync_pattern_bank_locked();
                portEXIT_CRITICAL(&s_seq_mux);
            }
            break;

        case SC_MSG_SONG_CONFIG:
            if (payload && hdr->payload_len >= 2u) {
                uint8_t mode = payload[0] ? 1u : 0u;
                uint8_t len  = payload[1];
                if (len > SC_MAX_SONG_STEPS) len = SC_MAX_SONG_STEPS;
                if (hdr->payload_len >= (uint16_t)(2u + (uint16_t)len * 3u)) {
                    portENTER_CRITICAL(&s_seq_mux);
                    s_seq.song_mode        = mode;
                    s_seq.song_len         = len;
                    s_seq.song_pos         = 0u;
                    s_seq.song_rep_counter = 0u;
                    for (uint8_t i = 0; i < len; ++i) {
                        s_seq.song[i].pattern_idx = payload[2u + i * 3u];
                        s_seq.song[i].repeats     = payload[3u + i * 3u];
                        s_seq.song[i].mute_mask   = payload[4u + i * 3u];
                    }
                    if (mode && len > 0u) {
                        s_seq.queued_pattern = 0xFFu;
                        if (s_seq.song[0].pattern_idx != s_seq.active_pattern) {
                            s_seq.active_pattern         = s_seq.song[0].pattern_idx;
                            s_seq.pattern_change_pending = 1u;
                            sync_pattern_bank_locked();
                        }
                    }
                    portEXIT_CRITICAL(&s_seq_mux);
                }
            }
            break;

        case SC_MSG_PROJECT_SAVE:
            if (payload && hdr->payload_len >= 1u) {
                uint8_t slot = payload[0];
                sc_sequencer_t *snap = (sc_sequencer_t *)heap_caps_malloc(sizeof(sc_sequencer_t),
                                                                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                if (!snap) snap = (sc_sequencer_t *)malloc(sizeof(sc_sequencer_t));
                if (snap) {
                    portENTER_CRITICAL(&s_seq_mux);
                    memcpy(snap, &s_seq, sizeof(sc_sequencer_t));
                    portEXIT_CRITICAL(&s_seq_mux);
                    sc_store_save_project(slot, snap);
                    free(snap);
                }
            }
            break;

        case SC_MSG_PROJECT_LOAD:
            if (payload && hdr->payload_len >= 1u) {
                uint8_t slot = payload[0];
                sc_sequencer_t *tmp = (sc_sequencer_t *)heap_caps_calloc(1, sizeof(sc_sequencer_t),
                                                                         MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                if (!tmp) tmp = (sc_sequencer_t *)calloc(1, sizeof(sc_sequencer_t));
                if (tmp && sc_store_load_project(slot, tmp)) {
                    uint16_t new_bpm = tmp->bpm_x10;
                    portENTER_CRITICAL(&s_seq_mux);
                    s_seq.bpm_x10            = tmp->bpm_x10;
                    s_seq.active_preset_slot = tmp->active_preset_slot;
                    s_seq.song_len           = tmp->song_len;
                    memcpy(s_seq.song, tmp->song, sizeof(s_seq.song));
                    memcpy(s_seq.lfos, tmp->lfos, sizeof(s_seq.lfos));
                    memcpy(s_seq.tracks, tmp->tracks, sizeof(s_seq.tracks));
                    memset(s_seq.last_cc_val, 0xFF, sizeof(s_seq.last_cc_val));
                    portEXIT_CRITICAL(&s_seq_mux);
                    sc_seq_set_bpm_x10(new_bpm);
                }
                free(tmp);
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
