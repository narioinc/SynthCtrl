/*
 * Native ESP32-P4 M-VAVE FM-1 (JieLi AC791N / m-bootloader) USB-MIDI Flasher.
 *
 * Loads the .fwsc package directly from /sdcard/fm1/<filename> into 32 MB PSRAM
 * and serves FM1_CMD_READ requests directly over USB Host MIDI (< 1 ms/chunk),
 * eliminating all Wi-Fi / ESP32-C6 / SDIO / Browser round-trips during flashing.
 */

#include "fm1_flasher.h"

#include <ctype.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "link_sdio_host.h"
#include "sd_storage.h"
#include "usb_midi_host.h"

static const char *TAG = "sc_fm1_flash";

#define FM1_CMD_IDENTITY    17u
#define FM1_CMD_MBOOT_INFO  0x12u
#define FM1_CMD_READ        48u

#define FINISH_STAGE1       0xE0000000u
#define FINISH_STAGE2       0xF0000000u

#define FWSC_ROWS           20u
#define FWSC_ROW_DATA       47u
#define FWSC_ROW_SIZE       48u
#define FWSC_HEAD_IMAGE     (FWSC_ROWS * FWSC_ROW_DATA) /* 940 */
#define FWSC_HEAD_FILE      (FWSC_ROWS * FWSC_ROW_SIZE) /* 960 */

static const uint8_t FM1_KICK[6] = { 0xF0, 0x22, 0x24, 0x35, 0x7F, 0xF7 };
static const uint8_t SUCCESS_BYTES[8] = { 's', 'u', 'c', 'c', 'e', 's', 's', 0x00 };

static sc_midi_ring_t *s_tx_ring = NULL;
static sc_midi_ring_t *s_sysex_rx_ring = NULL;
static _Atomic bool    s_active = false;
static char            s_target_path[128];

static void send_status(uint8_t state, uint8_t pct, const char *msg) {
    sc_fm1_flash_status_t st;
    memset(&st, 0, sizeof(st));
    st.state = state;
    st.pct   = pct > 100u ? 100u : pct;
    if (msg) {
        snprintf(st.msg, sizeof(st.msg), "%s", msg);
    }
    sc_link_p4_send(SC_MSG_FM1_FLASH_STATUS, &st, (uint16_t)sizeof(st));
}

static uint16_t crc16_xmodem(const uint8_t *data, size_t len) {
    uint16_t crc = 0u;
    for (size_t i = 0; i < len; ++i) {
        crc ^= (uint16_t)((uint16_t)data[i] << 8);
        for (int b = 0; b < 8; ++b) {
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

static void lfsr_decode(const uint8_t *src, uint8_t *dst, size_t len) {
    uint16_t k = 0xFFFFu;
    for (size_t i = 0; i < len; ++i) {
        dst[i] = (uint8_t)(src[i] ^ (k & 0xFFu));
        k = (uint16_t)((k << 1) ^ ((k & 0x8000u) ? 0x1021u : 0u));
    }
}

static void push_usb_pkt(sc_usb_midi_pkt_t pkt) {
    if (!s_tx_ring) return;
    /* Back-pressure wait if USB TX ring is momentarily full (max 50 ms) */
    int spins = 0;
    while (!sc_midi_ring_push(s_tx_ring, pkt) && spins < 50) {
        vTaskDelay(1);
        spins++;
    }
}

static void send_sysex_usb(const uint8_t *sysex, size_t n) {
    if (n < 2u || !s_tx_ring) return;
    size_t body = ((n - 1u) / 3u) * 3u;
    for (size_t i = 0; i < body; i += 3u) {
        sc_usb_midi_pkt_t pkt = {
            .cin_cable = 0x04u,
            .midi = { sysex[i], sysex[i + 1u], sysex[i + 2u] },
        };
        push_usb_pkt(pkt);
    }
    size_t left = n - body;
    sc_usb_midi_pkt_t tail = { .cin_cable = (uint8_t)(0x04u + left), .midi = { 0, 0, 0 } };
    for (size_t k = 0; k < left; ++k) {
        tail.midi[k] = sysex[body + k];
    }
    push_usb_pkt(tail);
}

static void send_fm1_frame(uint8_t cmd, const uint8_t *payload, size_t n,
                           uint8_t *raw_scratch, uint8_t *sysex_scratch) {
    raw_scratch[0] = 0x00u;
    raw_scratch[1] = 0x59u;
    raw_scratch[2] = cmd;
    raw_scratch[3] = (uint8_t)(n & 0xFFu);
    raw_scratch[4] = (uint8_t)((n >> 8) & 0xFFu);
    raw_scratch[5] = 0x00u;
    if (n > 0u && payload) {
        memcpy(raw_scratch + 6, payload, n);
    }
    uint32_t sum = 0u;
    for (size_t i = 0; i < n; ++i) sum += payload[i];
    raw_scratch[6 + n] = (uint8_t)((~sum) & 0xFFu);

    size_t raw_len = 7u + n;
    size_t o = 0u;
    sysex_scratch[o++] = 0xF0u;
    uint32_t bits = 0u;
    uint32_t val = 0u;
    for (size_t i = 0; i < raw_len; ++i) {
        val |= ((uint32_t)raw_scratch[i]) << bits;
        bits += 8u;
        while (bits >= 7u) {
            sysex_scratch[o++] = (uint8_t)(val & 0x7Fu);
            val >>= 7;
            bits -= 7u;
        }
    }
    if (bits > 0u) {
        sysex_scratch[o++] = (uint8_t)(val & 0x7Fu);
    }
    sysex_scratch[o++] = 0xF7u;
    send_sysex_usb(sysex_scratch, o);
}

static void drain_sysex_rx(void) {
    if (!s_sysex_rx_ring) return;
    sc_usb_midi_pkt_t pkt;
    while (sc_midi_ring_pop(s_sysex_rx_ring, &pkt)) {
        /* discard */
    }
}

/* Wait for one complete F0..F7 SysEx message from s_sysex_rx_ring. */
static size_t recv_sysex_usb(uint8_t *out, size_t max_len, uint32_t timeout_ms) {
    int64_t deadline = esp_timer_get_time() + ((int64_t)timeout_ms * 1000LL);
    size_t pos = 0u;
    bool in_msg = false;

    while (esp_timer_get_time() < deadline) {
        sc_usb_midi_pkt_t pkt;
        bool got_any = false;
        while (sc_midi_ring_pop(s_sysex_rx_ring, &pkt)) {
            got_any = true;
            uint8_t cin = pkt.cin_cable & 0x0Fu;
            if (cin == 0x04u) {
                if (pkt.midi[0] == 0xF0u) {
                    pos = 0u;
                    in_msg = true;
                }
                if (in_msg && (pos + 3u) <= max_len) {
                    out[pos++] = pkt.midi[0];
                    out[pos++] = pkt.midi[1];
                    out[pos++] = pkt.midi[2];
                } else {
                    in_msg = false;
                    pos = 0u;
                }
            } else if ((cin == 0x05u || cin == 0x06u || cin == 0x07u) && in_msg) {
                size_t cnt = (size_t)(cin - 0x04u);
                if ((pos + cnt) <= max_len) {
                    for (size_t k = 0; k < cnt; ++k) {
                        out[pos++] = pkt.midi[k];
                    }
                    if (pos > 0u && out[pos - 1u] == 0xF7u) {
                        return pos;
                    }
                }
                in_msg = false;
                pos = 0u;
            }
        }
        if (!got_any) {
            vTaskDelay(1);
        }
    }
    return 0u;
}

static bool parse_fm1_frame(const uint8_t *sysex, size_t n, uint8_t *out_cmd,
                            uint8_t *out_data, size_t max_data, size_t *out_len) {
    if (n < 10u || sysex[0] != 0xF0u || sysex[n - 1u] != 0xF7u) return false;
    uint8_t raw[128];
    size_t rlen = 0u;
    uint32_t bits = 0u;
    uint32_t val = 0u;

    for (size_t i = 1u; i < n - 1u; ++i) {
        uint8_t b = sysex[i];
        if (b > 0x7Fu) return false;
        val |= ((uint32_t)b) << bits;
        bits += 7u;
        while (bits >= 8u) {
            if (rlen >= sizeof(raw)) return false;
            raw[rlen++] = (uint8_t)(val & 0xFFu);
            val >>= 8;
            bits -= 8u;
        }
    }
    if (bits >= 7u || val != 0u || rlen < 7u) return false;
    if (raw[0] != 0x00u || raw[1] != 0x59u) return false;
    uint32_t plen = (uint32_t)raw[3] | ((uint32_t)raw[4] << 8) | ((uint32_t)raw[5] << 16);
    if (plen != (uint32_t)(rlen - 7u) || plen > max_data) return false;

    uint32_t sum = 0u;
    for (size_t i = 6u; i < rlen; ++i) sum += raw[i];
    if ((sum & 0xFFu) != 0xFFu) return false;

    *out_cmd = raw[2];
    if (plen > 0u) memcpy(out_data, raw + 6, plen);
    *out_len = plen;
    return true;
}

static bool is_fm1_id(const char *id) {
    char up[32];
    size_t i = 0u;
    for (; i < sizeof(up) - 1u && id[i]; ++i) up[i] = (char)toupper((unsigned char)id[i]);
    up[i] = '\0';
    return (strncmp(up, "FM-1_", 5) == 0 || strncmp(up, "FM1_", 4) == 0 ||
            strncmp(up, "OTA-FM-1_", 9) == 0 || strncmp(up, "OTA-FM1", 7) == 0);
}

static bool probe_identity(char *out_id, size_t out_sz, uint32_t timeout_ms, int retries,
                           uint8_t *raw_s, uint8_t *sys_s) {
    uint8_t rx_sys[160];
    uint8_t rx_body[64];
    for (int a = 0; a < retries; ++a) {
        drain_sysex_rx();
        send_fm1_frame(FM1_CMD_IDENTITY, NULL, 0u, raw_s, sys_s);
        size_t n = recv_sysex_usb(rx_sys, sizeof(rx_sys), timeout_ms);
        if (n > 0u) {
            uint8_t cmd = 0u;
            size_t blen = 0u;
            if (parse_fm1_frame(rx_sys, n, &cmd, rx_body, sizeof(rx_body), &blen) && blen == 27u) {
                char id[28];
                size_t k = 0u;
                for (; k < 27u && rx_body[k] != 0u; ++k) {
                    if (rx_body[k] < 0x20u || rx_body[k] > 0x7Eu) { k = 0u; break; }
                    id[k] = (char)rx_body[k];
                }
                id[k] = '\0';
                if (k > 0u && is_fm1_id(id)) {
                    snprintf(out_id, out_sz, "%s", id);
                    return true;
                }
            }
        }
        if (a + 1 < retries) vTaskDelay(pdMS_TO_TICKS(150));
    }
    return false;
}

static bool probe_mboot(uint8_t *raw_s, uint8_t *sys_s) {
    uint8_t rx_sys[160];
    uint8_t rx_body[64];
    drain_sysex_rx();
    send_fm1_frame(FM1_CMD_MBOOT_INFO, NULL, 0u, raw_s, sys_s);
    size_t n = recv_sysex_usb(rx_sys, sizeof(rx_sys), 500u);
    if (n == 0u) return false;
    uint8_t cmd = 0u;
    size_t blen = 0u;
    if (!parse_fm1_frame(rx_sys, n, &cmd, rx_body, sizeof(rx_body), &blen)) return false;
    return (cmd == FM1_CMD_MBOOT_INFO && blen >= 29u && memcmp(rx_body, "MBOOT", 5) == 0);
}

static bool serve_stage(const uint8_t *image, size_t image_len, uint32_t finish_addr,
                        const char *phase_label, bool two_pass,
                        uint8_t *raw_s, uint8_t *sys_s, uint8_t *rep_s) {
    uint8_t rx_sys[160];
    uint8_t rx_body[32];
    uint32_t idle_ms = (finish_addr == FINISH_STAGE1) ? 10000u : 20000u;
    size_t max_addr = 0u;
    int pass = 1;
    size_t pass2_bytes = 0u;
    int last_pct = -1;
    uint32_t req_cnt = 0u;

    for (;;) {
        size_t n = recv_sysex_usb(rx_sys, sizeof(rx_sys), (req_cnt == 0u) ? 2500u : idle_ms);
        if (n == 0u && req_cnt == 0u) {
            /* Some FM-1 firmwares ignore the first kick right after identity query — retry kick once */
            ESP_LOGW(TAG, "No FM1_CMD_READ yet during '%s' — resending FM1_KICK", phase_label);
            send_sysex_usb(FM1_KICK, sizeof(FM1_KICK));
            n = recv_sysex_usb(rx_sys, sizeof(rx_sys), idle_ms);
        }
        if (n == 0u) {
            ESP_LOGE(TAG, "Timed out waiting for FM-1 during '%s' (after %lu reqs, max_addr=0x%x)",
                     phase_label, (unsigned long)req_cnt, (unsigned)max_addr);
            char emsg[62];
            snprintf(emsg, sizeof(emsg), "Timeout in %s (reqs=%lu)", phase_label, (unsigned long)req_cnt);
            send_status(3u, 0u, emsg);
            return false;
        }
        uint8_t cmd = 0u;
        size_t blen = 0u;
        if (!parse_fm1_frame(rx_sys, n, &cmd, rx_body, sizeof(rx_body), &blen)) continue;
        if (cmd != FM1_CMD_READ || blen != 8u) continue;

        uint32_t addr = (uint32_t)rx_body[1] | ((uint32_t)rx_body[2] << 8) |
                        ((uint32_t)rx_body[3] << 16) | ((uint32_t)rx_body[4] << 24);
        uint32_t nbytes = (uint32_t)rx_body[5] | ((uint32_t)rx_body[6] << 8) |
                          ((uint32_t)rx_body[7] << 16);
        req_cnt++;
        if (req_cnt <= 3u || addr == finish_addr) {
            ESP_LOGI(TAG, "[%s] req #%lu addr=0x%08lx n=%lu",
                     phase_label, (unsigned long)req_cnt, (unsigned long)addr, (unsigned long)nbytes);
        }

        if (addr == finish_addr) {
            memcpy(rep_s, rx_body, 8u);
            memcpy(rep_s + 8u, SUCCESS_BYTES, sizeof(SUCCESS_BYTES));
            send_fm1_frame(FM1_CMD_READ, rep_s, 16u, raw_s, sys_s);
            send_status(1u, 100u, phase_label);
            return true;
        }

        if (addr + nbytes > image_len || nbytes > 2048u) {
            ESP_LOGE(TAG, "FM-1 requested out-of-range offset 0x%lx+%lu", (unsigned long)addr, (unsigned long)nbytes);
            send_status(3u, 0u, "FM-1 requested invalid offset");
            return false;
        }

        memcpy(rep_s, rx_body, 8u);
        memcpy(rep_s + 8u, image + addr, nbytes);
        send_fm1_frame(FM1_CMD_READ, rep_s, 8u + nbytes, raw_s, sys_s);

        int pct = 0;
        const char *label = phase_label;
        if (two_pass) {
            if (pass == 1 && max_addr > 0x10000u && (addr + 0x8000u) < max_addr) {
                pass = 2;
            }
            if (pass == 1) {
                if (addr + nbytes > max_addr) max_addr = addr + nbytes;
                pct = (int)((max_addr * 50ULL) / image_len);
                if (pct > 49) pct = 49;
                label = "Verifying on FM-1 (pass 1/2)...";
            } else {
                pass2_bytes += nbytes;
                pct = 50 + (int)((pass2_bytes * 50ULL) / image_len);
                if (pct > 99) pct = 99;
                label = "Writing flash on FM-1 (pass 2/2)...";
            }
        } else {
            if (addr + nbytes > max_addr) max_addr = addr + nbytes;
            pct = (int)((max_addr * 100ULL) / image_len);
            if (pct > 99) pct = 99;
        }

        if (pct >= last_pct + 2 || (two_pass && pass == 2 && last_pct < 50)) {
            last_pct = pct;
            send_status(1u, (uint8_t)pct, label);
        }
    }
}

static void fm1_flash_task(void *arg) {
    (void)arg;
    uint8_t *file_buf = NULL;
    uint8_t *image = NULL;
    uint8_t *raw_s = NULL;
    uint8_t *sys_s = NULL;
    uint8_t *rep_s = NULL;

    int64_t t_start = esp_timer_get_time();
    ESP_LOGI(TAG, "Starting native P4 FM-1 flash from %s", s_target_path);
    send_status(1u, 0u, "Loading .fwsc from MicroSD into PSRAM...");

    if (!sc_usb_midi_host_is_connected()) {
        send_status(3u, 0u, "No USB MIDI synth connected to P4");
        goto cleanup;
    }

    FILE *f = fopen(s_target_path, "rb");
    if (!f) {
        send_status(3u, 0u, "Could not open .fwsc file on MicroSD");
        goto cleanup;
    }
    fseek(f, 0, SEEK_END);
    long fsize = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsize < (long)(FWSC_HEAD_FILE + 64u) || fsize > (2L * 1024L * 1024L)) {
        fclose(f);
        send_status(3u, 0u, "Invalid .fwsc file size");
        goto cleanup;
    }

    file_buf = (uint8_t *)heap_caps_malloc((size_t)fsize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    size_t image_len = (size_t)fsize - FWSC_ROWS;
    image    = (uint8_t *)heap_caps_malloc(image_len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    raw_s    = (uint8_t *)malloc(2200u);
    sys_s    = (uint8_t *)malloc(2600u);
    rep_s    = (uint8_t *)malloc(2100u);
    if (!file_buf || !image || !raw_s || !sys_s || !rep_s) {
        fclose(f);
        send_status(3u, 0u, "Out of PSRAM/RAM for FM-1 flasher");
        goto cleanup;
    }

    size_t rd = fread(file_buf, 1, (size_t)fsize, f);
    fclose(f);
    if (rd != (size_t)fsize) {
        send_status(3u, 0u, "Failed reading .fwsc from MicroSD");
        goto cleanup;
    }

    /* Strip 20-byte product header markers and decode package product ID (e.g. FM-1_900 / FM-1_901) */
    char pkg_product[24] = { 0 };
    size_t prod_len = 0u;
    bool prod_ended = false;
    for (size_t i = 0; i < FWSC_ROWS; ++i) {
        memcpy(image + (i * FWSC_ROW_DATA), file_buf + (i * FWSC_ROW_SIZE), FWSC_ROW_DATA);
        uint8_t marker = file_buf[(i * FWSC_ROW_SIZE) + FWSC_ROW_DATA];
        if (marker == 125u) {
            prod_ended = true;
        } else if (!prod_ended && prod_len < sizeof(pkg_product) - 1u) {
            uint8_t ch = (uint8_t)((marker - (uint8_t)i - 1u) & 0xFFu);
            if (ch >= 32u && ch <= 126u) {
                pkg_product[prod_len++] = (char)ch;
            }
        }
    }
    pkg_product[prod_len] = '\0';
    memcpy(image + FWSC_HEAD_IMAGE, file_buf + FWSC_HEAD_FILE, (size_t)fsize - FWSC_HEAD_FILE);
    free(file_buf);
    file_buf = NULL;

    /* Validate 64-byte LFSR-decoded AC791N header */
    uint8_t hdr[64];
    lfsr_decode(image, hdr, 64u);
    uint16_t hdr_crc = (uint16_t)hdr[0] | ((uint16_t)hdr[1] << 8);
    uint32_t hdr_len = (uint32_t)hdr[4] | ((uint32_t)hdr[5] << 8) |
                       ((uint32_t)hdr[6] << 16) | ((uint32_t)hdr[7] << 24);
    if (hdr_crc != crc16_xmodem(hdr + 2, 62u) || hdr_len != (uint32_t)image_len ||
        memcmp(hdr + 16, "AC791N", 6) != 0) {
        send_status(3u, 0u, "Invalid .fwsc header CRC or chip (expected AC791N)");
        goto cleanup;
    }

    send_status(1u, 0u, "Checking FM-1 identity over USB Host...");
    char cur_id[32] = { 0 };
    if (!probe_identity(cur_id, sizeof(cur_id), 900u, 3, raw_s, sys_s)) {
        send_status(3u, 0u, "M-VAVE FM-1 did not answer identity query");
        goto cleanup;
    }
    ESP_LOGI(TAG, "FM-1 identity: %s (image=%u bytes)", cur_id, (unsigned)image_len);

    bool already_loader = (strncasecmp(cur_id, "ota-", 4) == 0);
    bool is_mboot = already_loader ? probe_mboot(raw_s, sys_s) : false;

    if (!already_loader && pkg_product[0] != '\0' && strcasecmp(cur_id, pkg_product) != 0) {
        char emsg[62];
        snprintf(emsg, sizeof(emsg), "ID %s != %s — use m-bootloader MIDI mode", cur_id, pkg_product);
        ESP_LOGW(TAG, "Product ID mismatch: FM-1 is '%s', .fwsc is '%s' — enter m-bootloader -> PLAY (MIDI mode)",
                 cur_id, pkg_product);
        send_status(3u, 0u, emsg);
        goto cleanup;
    }

    if (!already_loader) {
        send_status(1u, 0u, "Staging OTA loader (native P4 USB)...");
        drain_sysex_rx();
        send_sysex_usb(FM1_KICK, sizeof(FM1_KICK));
        if (!serve_stage(image, image_len, FINISH_STAGE1, "Staging OTA loader", false, raw_s, sys_s, rep_s)) {
            goto cleanup;
        }

        send_status(1u, 0u, "Waiting for FM-1 OTA loader...");
        bool loader_ok = false;
        for (int i = 0; i < 20; ++i) {
            vTaskDelay(pdMS_TO_TICKS(300));
            char lid[32] = { 0 };
            if (probe_identity(lid, sizeof(lid), 500u, 1, raw_s, sys_s) &&
                strncasecmp(lid, "ota-", 4) == 0) {
                loader_ok = true;
                is_mboot = probe_mboot(raw_s, sys_s);
                ESP_LOGI(TAG, "FM-1 OTA loader online: %s (mboot=%d)", lid, (int)is_mboot);
                break;
            }
        }
        if (!loader_ok) {
            send_status(3u, 0u, "FM-1 OTA loader did not respond after Stage 1");
            goto cleanup;
        }
    }

    send_status(1u, 0u, is_mboot ? "Verifying on FM-1 (pass 1/2)..." : "Writing firmware to FM-1 (native P4 USB)...");
    drain_sysex_rx();
    send_sysex_usb(FM1_KICK, sizeof(FM1_KICK));
    if (!serve_stage(image, image_len, FINISH_STAGE2, "Writing firmware to FM-1", is_mboot, raw_s, sys_s, rep_s)) {
        goto cleanup;
    }

    send_status(1u, 100u, "Rebooting FM-1...");
    char new_id[32] = { 0 };
    for (int i = 0; i < 15; ++i) {
        vTaskDelay(pdMS_TO_TICKS(400));
        if (probe_identity(new_id, sizeof(new_id), 500u, 1, raw_s, sys_s) &&
            strncasecmp(new_id, "ota-", 4) != 0) {
            break;
        }
    }

    int elapsed_s = (int)((esp_timer_get_time() - t_start) / 1000000LL);
    char done_msg[62];
    if (new_id[0]) {
        snprintf(done_msg, sizeof(done_msg), "Flashed in %ds! FM-1 online (%s)", elapsed_s, new_id);
    } else {
        snprintf(done_msg, sizeof(done_msg), "Flashed in %ds! FM-1 rebooted", elapsed_s);
    }
    ESP_LOGI(TAG, "%s", done_msg);
    send_status(2u, 100u, done_msg);

cleanup:
    free(file_buf);
    free(image);
    free(raw_s);
    free(sys_s);
    free(rep_s);
    atomic_store_explicit(&s_active, false, memory_order_release);
    vTaskDelete(NULL);
}

void sc_fm1_flasher_init(sc_midi_ring_t *tx_ring, sc_midi_ring_t *sysex_rx_ring) {
    s_tx_ring = tx_ring;
    s_sysex_rx_ring = sysex_rx_ring;
}

bool sc_fm1_flasher_is_active(void) {
    return atomic_load_explicit(&s_active, memory_order_acquire);
}

bool sc_fm1_flasher_handle_frame(const sc_frame_header_t *hdr, const uint8_t *payload) {
    if (!hdr || hdr->type != SC_MSG_FM1_FLASH_START) return false;
    if (!sc_sd_is_mounted()) {
        send_status(3u, 0u, "MicroSD card not mounted");
        return true;
    }
    if (atomic_exchange_explicit(&s_active, true, memory_order_acq_rel)) {
        send_status(3u, 0u, "FM-1 flash already in progress");
        return true;
    }
    if (!payload || hdr->payload_len < 2u) {
        atomic_store_explicit(&s_active, false, memory_order_release);
        send_status(3u, 0u, "Missing .fwsc filename");
        return true;
    }

    char safe[96];
    size_t n = hdr->payload_len < sizeof(safe) - 1u ? hdr->payload_len : sizeof(safe) - 1u;
    memcpy(safe, payload, n);
    safe[n] = '\0';
    for (size_t i = 0; safe[i]; ++i) {
        if (safe[i] == '/' || safe[i] == '\\' || safe[i] == '\r' || safe[i] == '\n') {
            safe[i] = '_';
        }
    }
    snprintf(s_target_path, sizeof(s_target_path), "/sdcard/fm1/%s", safe);

    if (xTaskCreatePinnedToCore(fm1_flash_task, "fm1_flash", 8192, NULL, 17, NULL, 0) != pdPASS) {
        atomic_store_explicit(&s_active, false, memory_order_release);
        send_status(3u, 0u, "Failed to start P4 flash task");
    }
    return true;
}
