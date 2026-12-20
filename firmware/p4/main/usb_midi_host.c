#include "usb_midi_host.h"

#include <stdatomic.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hal/usb_dwc_ll.h"
#include "soc/soc_caps.h"
#include "usb/usb_helpers.h"
#include "usb/usb_host.h"

static const char *TAG = "sc_usb_midi";

#define USB_CLASS_AUDIO_ID         0x01u
#define USB_SUBCLASS_MIDISTREAMING 0x03u
#define SC_USB_MIDI_MAX_PKT_BYTES  64u

typedef struct {
    usb_host_client_handle_t client_hdl;
    usb_device_handle_t      dev_hdl;
    uint8_t                  dev_addr;
    uint8_t                  iface_num;
    uint8_t                  ep_out;
    uint8_t                  ep_in;
    uint16_t                 ep_out_mps;
    uint16_t                 ep_in_mps;
    usb_transfer_t          *tx_xfer;
    usb_transfer_t          *rx_xfer;
    SemaphoreHandle_t        tx_done_sem;
    _Atomic bool             connected;
    _Atomic bool             new_dev_pending;
    _Atomic bool             gone_dev_pending;
} sc_usb_midi_ctx_t;

static sc_usb_midi_ctx_t s_ctx;
static sc_midi_ring_t   *s_tx_ring = NULL;
static sc_midi_ring_t   *s_rx_ring = NULL;

static void tx_transfer_cb(usb_transfer_t *xfer) {
    if (xfer && xfer->status != USB_TRANSFER_STATUS_COMPLETED) {
        ESP_LOGW(TAG, "USB MIDI TX status=%d actual=%d", (int)xfer->status, xfer->actual_num_bytes);
    }
    if (s_ctx.tx_done_sem) {
        xSemaphoreGive(s_ctx.tx_done_sem);
    }
}

static void rx_transfer_cb(usb_transfer_t *xfer) {
    if (!xfer) return;
    if (xfer->status == USB_TRANSFER_STATUS_COMPLETED && xfer->actual_num_bytes >= 4 && s_rx_ring) {
        int count = xfer->actual_num_bytes / 4;
        for (int i = 0; i < count; ++i) {
            sc_usb_midi_pkt_t pkt;
            memcpy(&pkt, xfer->data_buffer + (i * 4), 4);
            if (pkt.cin_cable != 0u) {
                sc_midi_ring_push(s_rx_ring, pkt);
            }
        }
    }
    if (atomic_load_explicit(&s_ctx.connected, memory_order_acquire) && s_ctx.rx_xfer) {
        usb_host_transfer_submit(s_ctx.rx_xfer);
    }
}

static void client_event_cb(const usb_host_client_event_msg_t *event_msg, void *arg) {
    (void)arg;
    switch (event_msg->event) {
        case USB_HOST_CLIENT_EVENT_NEW_DEV:
            s_ctx.dev_addr = event_msg->new_dev.address;
            atomic_store_explicit(&s_ctx.new_dev_pending, true, memory_order_release);
            break;
        case USB_HOST_CLIENT_EVENT_DEV_GONE:
            atomic_store_explicit(&s_ctx.gone_dev_pending, true, memory_order_release);
            break;
        default:
            break;
    }
}

static bool parse_midi_endpoints(const usb_config_desc_t *cfg_desc) {
    int offset = 0;
    const usb_standard_desc_t *desc = (const usb_standard_desc_t *)cfg_desc;
    bool in_midi_iface = false;

    s_ctx.ep_out = 0;
    s_ctx.ep_in  = 0;

    while ((desc = usb_parse_next_descriptor(desc, cfg_desc->wTotalLength, &offset)) != NULL) {
        if (desc->bDescriptorType == USB_B_DESCRIPTOR_TYPE_INTERFACE) {
            const usb_intf_desc_t *intf = (const usb_intf_desc_t *)desc;
            if (intf->bInterfaceClass == USB_CLASS_AUDIO_ID &&
                intf->bInterfaceSubClass == USB_SUBCLASS_MIDISTREAMING) {
                in_midi_iface   = true;
                s_ctx.iface_num = intf->bInterfaceNumber;
            } else {
                in_midi_iface = false;
            }
        } else if (desc->bDescriptorType == USB_B_DESCRIPTOR_TYPE_ENDPOINT) {
            const usb_ep_desc_t *ep = (const usb_ep_desc_t *)desc;
            if (in_midi_iface &&
                (ep->bmAttributes & USB_BM_ATTRIBUTES_XFERTYPE_MASK) == USB_BM_ATTRIBUTES_XFER_BULK) {
                if (USB_EP_DESC_GET_EP_DIR(ep)) {
                    s_ctx.ep_in     = ep->bEndpointAddress;
                    s_ctx.ep_in_mps = ep->wMaxPacketSize;
                } else {
                    s_ctx.ep_out     = ep->bEndpointAddress;
                    s_ctx.ep_out_mps = ep->wMaxPacketSize;
                }
            }
        }
    }
    return (s_ctx.ep_out != 0);
}

static bool try_attach_addr(uint8_t addr) {
    if (s_ctx.dev_hdl != NULL || addr == 0) return false;

    usb_device_handle_t hdl = NULL;
    if (usb_host_device_open(s_ctx.client_hdl, addr, &hdl) != ESP_OK) {
        ESP_LOGW(TAG, "Failed to open USB device addr=%u", addr);
        return false;
    }

    const usb_device_desc_t *dev_desc = NULL;
    if (usb_host_get_device_descriptor(hdl, &dev_desc) == ESP_OK && dev_desc) {
        ESP_LOGI(TAG, "USB dev addr=%u VID=0x%04x PID=0x%04x class=0x%02x sub=0x%02x proto=0x%02x",
                 addr, dev_desc->idVendor, dev_desc->idProduct,
                 dev_desc->bDeviceClass, dev_desc->bDeviceSubClass, dev_desc->bDeviceProtocol);
    }

    const usb_config_desc_t *cfg_desc = NULL;
    if (usb_host_get_active_config_descriptor(hdl, &cfg_desc) != ESP_OK || !parse_midi_endpoints(cfg_desc)) {
        usb_host_device_close(s_ctx.client_hdl, hdl);
        return false;
    }

    s_ctx.dev_hdl  = hdl;
    s_ctx.dev_addr = addr;

    if (usb_host_interface_claim(s_ctx.client_hdl, s_ctx.dev_hdl, s_ctx.iface_num, 0) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to claim MIDIStreaming interface %u", s_ctx.iface_num);
        usb_host_device_close(s_ctx.client_hdl, s_ctx.dev_hdl);
        s_ctx.dev_hdl = NULL;
        return false;
    }

    size_t out_sz = (s_ctx.ep_out_mps > 0 && s_ctx.ep_out_mps <= SC_USB_MIDI_MAX_PKT_BYTES)
                        ? s_ctx.ep_out_mps
                        : SC_USB_MIDI_MAX_PKT_BYTES;
    ESP_ERROR_CHECK(usb_host_transfer_alloc(out_sz, 0, &s_ctx.tx_xfer));
    s_ctx.tx_xfer->device_handle    = s_ctx.dev_hdl;
    s_ctx.tx_xfer->bEndpointAddress = s_ctx.ep_out;
    s_ctx.tx_xfer->callback         = tx_transfer_cb;

    if (s_ctx.ep_in != 0) {
        size_t in_sz = (s_ctx.ep_in_mps > 0 && s_ctx.ep_in_mps <= SC_USB_MIDI_MAX_PKT_BYTES)
                           ? s_ctx.ep_in_mps
                           : SC_USB_MIDI_MAX_PKT_BYTES;
        ESP_ERROR_CHECK(usb_host_transfer_alloc(in_sz, 0, &s_ctx.rx_xfer));
        s_ctx.rx_xfer->device_handle    = s_ctx.dev_hdl;
        s_ctx.rx_xfer->bEndpointAddress = s_ctx.ep_in;
        s_ctx.rx_xfer->num_bytes        = in_sz;
        s_ctx.rx_xfer->callback         = rx_transfer_cb;
    }

    atomic_store_explicit(&s_ctx.connected, true, memory_order_release);
    ESP_LOGI(TAG, "USB MIDI synth connected (addr=%u iface=%u EP_OUT=0x%02x mps=%u EP_IN=0x%02x)",
             addr, s_ctx.iface_num, s_ctx.ep_out, s_ctx.ep_out_mps, s_ctx.ep_in);

    if (s_ctx.rx_xfer) {
        usb_host_transfer_submit(s_ctx.rx_xfer);
    }
    return true;
}

static void scan_all_usb_devices(void) {
    if (s_ctx.dev_hdl != NULL) return;
    uint8_t addrs[8] = { 0 };
    int num = 0;
    if (usb_host_device_addr_list_fill(8, addrs, &num) == ESP_OK) {
        for (int i = 0; i < num; ++i) {
            if (try_attach_addr(addrs[i])) {
                break;
            }
        }
    }
}

static void detach_midi_device(void) {
    atomic_store_explicit(&s_ctx.connected, false, memory_order_release);
    if (s_ctx.tx_xfer) {
        usb_host_transfer_free(s_ctx.tx_xfer);
        s_ctx.tx_xfer = NULL;
    }
    if (s_ctx.rx_xfer) {
        usb_host_transfer_free(s_ctx.rx_xfer);
        s_ctx.rx_xfer = NULL;
    }
    if (s_ctx.dev_hdl) {
        usb_host_interface_release(s_ctx.client_hdl, s_ctx.dev_hdl, s_ctx.iface_num);
        usb_host_device_close(s_ctx.client_hdl, s_ctx.dev_hdl);
        s_ctx.dev_hdl = NULL;
    }
    ESP_LOGI(TAG, "USB MIDI synth disconnected");
}

static void usb_host_lib_task(void *arg) {
    (void)arg;
    unsigned pmap = (1U << SOC_USB_OTG_PERIPH_NUM) - 1U;
    usb_host_config_t host_cfg = {
        .skip_phy_setup = false,
        .intr_flags     = ESP_INTR_FLAG_LEVEL1,
        .peripheral_map = pmap,
    };
    esp_err_t err = usb_host_install(&host_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "usb_host_install failed: %s", esp_err_to_name(err));
        vTaskDelete(NULL);
        return;
    }

    /* Force ESP32-P4 HS OTG (port 0) to Full-Speed/Low-Speed only so the onboard
     * CH334F USB 2.0 hub negotiates at FS (12 Mbps) instead of HS (480 Mbps).
     * ESP-IDF's hub driver does not yet implement HS Transaction Translators (TT),
     * so without fslssupp=1 any FS USB-MIDI synth (like the M-VAVE FM-1) behind
     * the CH334F hub is rejected with "transaction translator (TT) is not supported". */
    usb_dwc_ll_hcfg_set_fsls_supp_only(USB_DWC_LL_GET_HW(0));

    usb_host_client_config_t cli_cfg = {
        .is_synchronous    = false,
        .max_num_event_msg = 8,
        .async = {
            .client_event_callback = client_event_cb,
            .callback_arg          = NULL,
        },
    };
    ESP_ERROR_CHECK(usb_host_client_register(&cli_cfg, &s_ctx.client_hdl));
    ESP_LOGI(TAG, "USB Host MIDI driver ready on Core %d (ports=0x%x, HS->FS hub mode)",
             xPortGetCoreID(), pmap);

    for (;;) {
        uint32_t event_flags = 0;
        usb_host_lib_handle_events(pdMS_TO_TICKS(5), &event_flags);
        usb_host_client_handle_events(s_ctx.client_hdl, pdMS_TO_TICKS(1));

        if (atomic_exchange_explicit(&s_ctx.new_dev_pending, false, memory_order_acq_rel)) {
            scan_all_usb_devices();
        }
        if (atomic_exchange_explicit(&s_ctx.gone_dev_pending, false, memory_order_acq_rel)) {
            detach_midi_device();
        }
    }
}

static void usb_midi_tx_task(void *arg) {
    (void)arg;
    for (;;) {
        if (!atomic_load_explicit(&s_ctx.connected, memory_order_acquire) || !s_ctx.tx_xfer || !s_tx_ring) {
            vTaskDelay(pdMS_TO_TICKS(2));
            continue;
        }

        /* Batch up to 16 USB-MIDI packets (64 bytes) per Bulk OUT transfer for sub-ms latency */
        size_t max_bytes = (s_ctx.ep_out_mps > 0 && s_ctx.ep_out_mps <= SC_USB_MIDI_MAX_PKT_BYTES)
                               ? s_ctx.ep_out_mps
                               : SC_USB_MIDI_MAX_PKT_BYTES;
        size_t offset = 0;
        sc_usb_midi_pkt_t pkt;

        while ((offset + 4u) <= max_bytes && sc_midi_ring_pop(s_tx_ring, &pkt)) {
            memcpy(s_ctx.tx_xfer->data_buffer + offset, &pkt, 4u);
            offset += 4u;
        }

        if (offset > 0u) {
            s_ctx.tx_xfer->num_bytes = offset;
            if (usb_host_transfer_submit(s_ctx.tx_xfer) == ESP_OK) {
                xSemaphoreTake(s_ctx.tx_done_sem, pdMS_TO_TICKS(10));
            }
        } else {
            vTaskDelay(1);
        }
    }
}

void sc_usb_midi_host_init(sc_midi_ring_t *tx_ring, sc_midi_ring_t *rx_ring) {
    memset(&s_ctx, 0, sizeof(s_ctx));
    s_tx_ring        = tx_ring;
    s_rx_ring        = rx_ring;
    s_ctx.tx_done_sem = xSemaphoreCreateBinary();

    xTaskCreatePinnedToCore(usb_host_lib_task, "usb_host_lib", 4096, NULL, 19, NULL, 0);
    xTaskCreatePinnedToCore(usb_midi_tx_task,  "usb_midi_tx",  4096, NULL, 18, NULL, 0);
}

bool sc_usb_midi_host_is_connected(void) {
    return atomic_load_explicit(&s_ctx.connected, memory_order_acquire);
}
