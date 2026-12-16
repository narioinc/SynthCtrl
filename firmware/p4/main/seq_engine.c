#include "seq_engine.h"

#include <stdatomic.h>
#include <string.h>

#include "driver/gptimer.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "sc_seq";

/* Active note-off tracker (zero heap allocation, fixed pool) */
#define SC_MAX_ACTIVE_VOICES 64u

typedef struct {
    uint32_t off_tick;
    uint8_t  channel;
    uint8_t  pitch;
    uint8_t  active;
} sc_active_voice_t;

static sc_midi_ring_t    *s_tx_ring = NULL;
static TaskHandle_t       s_rt_task = NULL;
static gptimer_handle_t   s_gptimer = NULL;

static sc_track_t         s_tracks[SC_MAX_TRACKS];
static sc_midi_preset_t   s_presets[SC_PRESET_SLOTS];
static sc_active_voice_t  s_voices[SC_MAX_ACTIVE_VOICES];

static _Atomic uint32_t   s_tick = 0u;
static _Atomic uint16_t   s_bpm_x10 = 1200u; /* 120.0 BPM */
static _Atomic uint8_t    s_playing = 0u;
static _Atomic uint8_t    s_recording = 0u;
static _Atomic uint8_t    s_pattern_idx = 0u;
static _Atomic uint8_t    s_active_preset = 0u; /* Slot 0: M-VAVE FM-1 Sloop */

/* 1 MHz timer -> ticks per PPQN = 60,000,000 / (bpm * 480) = 600,000,000 / (bpm_x10 * 480) */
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

static inline void schedule_voice_off(uint8_t ch, uint8_t pitch, uint32_t off_tick) {
    for (uint32_t i = 0; i < SC_MAX_ACTIVE_VOICES; ++i) {
        if (!s_voices[i].active) {
            s_voices[i].channel  = ch;
            s_voices[i].pitch    = pitch;
            s_voices[i].off_tick = off_tick;
            s_voices[i].active   = 1u;
            return;
        }
    }
}

static inline void flush_all_notes_off(void) {
    if (!s_tx_ring) return;
    for (uint32_t i = 0; i < SC_MAX_ACTIVE_VOICES; ++i) {
        if (s_voices[i].active) {
            uint8_t status = (uint8_t)(0x80u | (s_voices[i].channel & 0x0Fu));
            sc_midi_ring_push(s_tx_ring, sc_midi_make_3b(0, status, s_voices[i].pitch, 0u));
            s_voices[i].active = 0u;
        }
    }
}

static void process_tick(uint32_t tick) {
    if (!s_tx_ring) return;

    /* 1. Emit due Note-Offs first to avoid voice stealing on FM-1 */
    for (uint32_t i = 0; i < SC_MAX_ACTIVE_VOICES; ++i) {
        if (s_voices[i].active && tick >= s_voices[i].off_tick) {
            uint8_t status = (uint8_t)(0x80u | (s_voices[i].channel & 0x0Fu));
            sc_midi_ring_push(s_tx_ring, sc_midi_make_3b(0, status, s_voices[i].pitch, 0u));
            s_voices[i].active = 0u;
        }
    }

    /* 2. Emit 24 PPQN MIDI Clock (0xF8) every 20 ticks (480 / 24 = 20) */
    if ((tick % 20u) == 0u) {
        sc_usb_midi_pkt_t clk = { .cin_cable = 0x0Fu, .midi = { 0xF8u, 0u, 0u } };
        sc_midi_ring_push(s_tx_ring, clk);
    }

    /* 3. Evaluate all 8 independent tracks (zero allocations) */
    for (uint8_t t = 0; t < SC_MAX_TRACKS; ++t) {
        const sc_track_t *trk = &s_tracks[t];
        if (trk->muted || trk->length_steps == 0u) continue;

        uint32_t track_len_ticks = (uint32_t)trk->length_steps * SC_TICKS_PER_16TH;
        uint32_t local_tick = tick % track_len_ticks;

        for (uint16_t n = 0; n < trk->note_count; ++n) {
            const sc_note_event_t *ev = &trk->notes[n];
            if (!ev->active) continue;

            int32_t target = (int32_t)ev->start_tick + (int32_t)ev->micro_offset;
            if (target < 0) target += (int32_t)track_len_ticks;
            uint32_t fire_tick = (uint32_t)target % track_len_ticks;

            if (fire_tick == local_tick) {
                uint8_t status = (uint8_t)(0x90u | (trk->midi_channel & 0x0Fu));
                sc_midi_ring_push(s_tx_ring, sc_midi_make_3b(0, status, ev->pitch, ev->velocity));
                schedule_voice_off(trk->midi_channel, ev->pitch, tick + ev->gate_ticks);
            }
        }
    }
}

static void seq_rt_task(void *arg) {
    (void)arg;
    ESP_LOGI(TAG, "Real-time 8-track sequencer task started on Core %d", xPortGetCoreID());

    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (atomic_load_explicit(&s_playing, memory_order_relaxed)) {
            uint32_t tick = atomic_fetch_add_explicit(&s_tick, 1u, memory_order_relaxed);
            process_tick(tick);
        }
    }
}

void sc_seq_init(sc_midi_ring_t *tx_ring) {
    s_tx_ring = tx_ring;
    memset(s_tracks, 0, sizeof(s_tracks));
    memset(s_voices, 0, sizeof(s_voices));
    sc_presets_init_defaults(s_presets);

    /* Initialize 8 tracks with 1-to-1 MIDI channels 1..8 */
    for (uint8_t t = 0; t < SC_MAX_TRACKS; ++t) {
        s_tracks[t].track_id     = t;
        s_tracks[t].midi_channel = t;
        s_tracks[t].default_view = (t == 3u) ? SC_VIEW_PAD_8X8 : SC_VIEW_PIANO_ROLL;
        s_tracks[t].preset_slot  = 0u; /* M-VAVE FM-1 Sloop */
        s_tracks[t].length_steps = 16u;
        s_tracks[t].clk_div      = SC_CLK_DIV_1_16;
        s_tracks[t].swing_pct    = 50u;
        s_tracks[t].program_num  = 0xFFu;
        s_tracks[t].bank_msb     = 0xFFu;
        s_tracks[t].bank_lsb     = 0xFFu;
    }

    /* Pin real-time sequencer loop exclusively to Core 1 at high priority */
    xTaskCreatePinnedToCore(seq_rt_task, "seq_rt", 4096, NULL, 22, &s_rt_task, 1);

    /* Configure 1 MHz hardware gptimer for deterministic 480 PPQN ticks */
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
        .alarm_count                = calc_alarm_us(atomic_load(&s_bpm_x10)),
        .reload_count               = 0,
        .flags.auto_reload_on_alarm = true,
    };
    ESP_ERROR_CHECK(gptimer_set_alarm_action(s_gptimer, &acfg));
    ESP_ERROR_CHECK(gptimer_start(s_gptimer));
}

void sc_seq_play(void) {
    atomic_store_explicit(&s_tick, 0u, memory_order_relaxed);
    if (s_tx_ring) {
        sc_usb_midi_pkt_t start_msg = { .cin_cable = 0x0Fu, .midi = { 0xFAu, 0u, 0u } };
        sc_midi_ring_push(s_tx_ring, start_msg);
    }
    atomic_store_explicit(&s_playing, 1u, memory_order_release);
}

void sc_seq_stop(void) {
    atomic_store_explicit(&s_playing, 0u, memory_order_release);
    flush_all_notes_off();
    if (s_tx_ring) {
        sc_usb_midi_pkt_t stop_msg = { .cin_cable = 0x0Fu, .midi = { 0xFCu, 0u, 0u } };
        sc_midi_ring_push(s_tx_ring, stop_msg);
    }
}

void sc_seq_set_bpm_x10(uint16_t bpm_x10) {
    if (bpm_x10 < 200u) bpm_x10 = 200u;
    if (bpm_x10 > 3000u) bpm_x10 = 3000u;
    atomic_store_explicit(&s_bpm_x10, bpm_x10, memory_order_relaxed);
    if (s_gptimer) {
        gptimer_alarm_config_t acfg = {
            .alarm_count                = calc_alarm_us(bpm_x10),
            .reload_count               = 0,
            .flags.auto_reload_on_alarm = true,
        };
        gptimer_set_alarm_action(s_gptimer, &acfg);
    }
}

sc_playhead_status_t sc_seq_get_status(void) {
    sc_playhead_status_t st = {
        .tick               = atomic_load_explicit(&s_tick, memory_order_relaxed),
        .bpm_x10            = atomic_load_explicit(&s_bpm_x10, memory_order_relaxed),
        .pattern_idx        = atomic_load_explicit(&s_pattern_idx, memory_order_relaxed),
        .playing            = atomic_load_explicit(&s_playing, memory_order_relaxed),
        .recording          = atomic_load_explicit(&s_recording, memory_order_relaxed),
        .usb_connected      = 0u,
        .active_preset_slot = atomic_load_explicit(&s_active_preset, memory_order_relaxed),
        .reserved           = 0u,
    };
    return st;
}

sc_midi_preset_t *sc_seq_get_presets(void) {
    return s_presets;
}
