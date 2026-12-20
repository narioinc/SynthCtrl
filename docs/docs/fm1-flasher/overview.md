---
id: overview
title: Overview & Flashing
sidebar_position: 1
---

# M-VAVE FM-1 Firmware Flasher

SynthCtrl includes a built-in **standalone M-VAVE FM-1 firmware flasher** powered by [The Firmware Hub](https://thefirmwarehub.com) (500+ community firmwares such as **SLOOP**, **JIANT FM**, **Skiff**, **Felucca**, and **X0X**). Because flashing runs over SynthCtrl's own **ESP32-P4 USB Host port**, you can browse, download, back up, and flash your FM-1 from **any phone, tablet, or browser** — including iOS Safari and Firefox — with **no computer and no Web MIDI required**.

![SynthCtrl FM-1 Hub connected to an FM-1 in m-bootloader MIDI mode with MicroSD ready](/img/screenshots/ui-fm1-hub-ready.png)

:::note Universal Sequencer
SynthCtrl works with **any** class-compliant USB-MIDI synthesizer for sequencing. The **`⚡ FM-1 Hub`** tab stays completely hidden until an M-VAVE FM-1 actually answers the USB-MIDI SysEx identity probe (`CMD 0x11`).
:::

## How It Works (Native ESP32-P4 PSRAM Flasher)

Once a `.fwsc` package is saved to `/sdcard/fm1/` on the ESP32-P4's MicroSD card, **ESP32-P4 performs the entire USB-MIDI flash natively from its 32 MB PSRAM** (`fm1_flasher.c`) — with **zero Wi-Fi, ESP32-C6, SDIO, or browser round-trips per chunk**:

```text
Browser / Phone UI  <── Progress (SC_MSG_FM1_FLASH_STATUS) ──>  ESP32-C6FH8 (Wi-Fi + Web UI)
(1x download if not cached)                                            │
                                                               4-bit SDIO (20 MHz)
                                                                       ▼
MicroSD Card (/sdcard/fm1/)  ──>  ESP32-P4 (32 MB PSRAM + 1024 B USB Bulk OUT DMA)
                                                                       │
                                                   Direct USB-MIDI SysEx (< 1 ms/chunk)
                                                                       ▼
                                                        M-VAVE FM-1 (JieLi AC791N)
```

Because every `FM1_CMD_READ` chunk is served directly from ESP32-P4 PSRAM over 1024-byte USB Bulk OUT DMA transfers:
- Flashing completes in **~10–15 seconds** (matching desktop Web MIDI speed).
- Flashing continues safely to 100% even if your phone or tablet locks its screen mid-flash.

## Prerequisites

1. **FAT32 MicroSD (TF) card inserted into the ESP32-P4** (required).
   - SynthCtrl strictly saves every downloaded `.fwsc` package and `.bin` flash backup to `/sdcard/fm1/` on the MicroSD card.
   - If no MicroSD card is detected, all download, flash, and backup buttons are **disabled** so firmware images are never written to internal MCU flash.
2. **M-VAVE FM-1 connected via a USB data cable** to one of the ESP32-P4's **USB-A Host** ports.
   - Charge-only cables will power the FM-1 but will not pass USB-MIDI data.
3. **Internet access** (optional):
   - Needed to browse or download from [The Firmware Hub](https://thefirmwarehub.com) (connect SynthCtrl to your Wi-Fi network, or let your phone/laptop browse the catalog while connected — the catalog is cached locally for up to **24 hours** to respect CC-BY-4.0 rate limits).
   - Without internet, you can still upload any `.fwsc` file you already have using **Save & Flash Local `.fwsc`**.

![FM-1 Hub when no MicroSD card is inserted showing the safety gate](/img/screenshots/ui-fm1-hub-nosd.png)

## Step-by-Step: Flashing a Firmware

### 1. Connect & Detect the FM-1
1. Insert a FAT32-formatted MicroSD card into the ESP32-P4 TF slot and power on SynthCtrl.
2. Put your FM-1 in the right mode (see [Preparing the FM-1 (Stock & `m-bootloader`)](./fm1-modes)):
   - **Recommended (`m-bootloader`):** Hold **PLAY** while switching the FM-1 on, then choose **MIDI mode**.
   - **Stock / OTA-enabled firmware:** Simply power the FM-1 on normally.
3. Connect the FM-1 to a SynthCtrl **USB-A Host** port and open the SynthCtrl Web UI.
4. Wait a second — once detected, the green-bordered **`⚡ FM-1 Hub`** tab appears in the top navigation bar. Click it.
   - If it does not appear automatically, unplug/replug the FM-1 or click **Re-Probe FM-1**.

### 2. Verify Status Pills
Check the status bar at the top of the FM-1 Hub:
- **`FM-1: ota-FM-1_900`** (or **`FM-1: FM-1_V16`** for stock) — green dot means USB-MIDI SysEx communication is live.
- **`m-bootloader 3.0-... · 1024 KB`** (violet pill) — confirms `m-bootloader` MIDI mode answered `CMD 0x12`.
- **`SD READY (N saved)`** — confirms `/sdcard/fm1/` is mounted and lists previously saved `.fwsc` and `.bin` files.

### 3. (Recommended) Back Up First
If you are in `m-bootloader` MIDI mode and haven't backed up yet, click **Backup Flash to SD** before flashing. See [Full Flash Backup & Troubleshooting](./backup-troubleshooting).

### 4. Download & Flash, Instant SD Cache Re-Flash, or Upload Local `.fwsc`
- **From The Firmware Hub (with automatic SD cache detection):** Browse 500+ firmwares with full card artwork (`fw.card` and `/img/<id>.png`), search/filter/sort, and click **Download & Flash**.
  - If the exact `<firmware>-<version>.fwsc` is **already saved in `/sdcard/fm1/`**, the card displays a green **`ON SD`** badge and an **`⚡ Flash from SD (Cached)`** button — clicking it **skips downloading and Wi-Fi uploading completely** and flashes straight from ESP32-P4 PSRAM!
- **From a local file:** Click **Save & Flash Local `.fwsc`** and pick a `.fwsc` package from your device.
- **Offline from MicroSD (no internet needed):** Click any saved cyan **`⚡ *.fwsc`** button in the **Saved on SD (`/sdcard/fm1/`)** bar. ESP32-P4 loads the file directly from `/sdcard/fm1/` into PSRAM and flashes it immediately with zero Wi-Fi file transfer. *(You can also copy `.fwsc` files directly into `/sdcard/fm1/` using a PC card reader.)*

### 5. What Happens During Flashing
Playback is automatically stopped, and SynthCtrl runs these checks before touching the FM-1:
1. **SHA-256 verification** (for new Firmware Hub downloads) to catch corrupted transfers.
2. **MicroSD archive** — saves new downloads to `/sdcard/fm1/<firmware>-<version>.fwsc` (skipped automatically when already cached on SD).
3. **Native ESP32-P4 `.fwsc` validation** — ESP32-P4 loads the file into 32 MB PSRAM, strips the 20-byte product markers, LFSR-decodes the 64-byte header, verifies CRC-16/XMODEM, image length, and `AC791N` chip magic.
4. **Native USB-MIDI SysEx transfer** — ESP32-P4 probes FM-1 identity (`CMD 0x11`) and `m-bootloader` (`CMD 0x12`), kicks the FM-1 (`F0 22 24 35 7F F7`), serves Stage 1 + Stage 2 directly from PSRAM over 1024-byte USB Bulk OUT DMA, and streams progress back to the Web UI until the FM-1 reboots.

:::warning Do Not Unplug Power
Keep both SynthCtrl and the FM-1 powered and connected until the progress bar reaches **100%** and the **FM-1's own screen finishes rebooting**.
:::

## Attribution & License

The online firmware catalog is sourced from [The Firmware Hub](https://thefirmwarehub.com) under **CC-BY-4.0**. Each firmware card links directly to its respective creator and source repository, and SynthCtrl caches `catalog.json` for 24 hours so it is fetched at most once per day unless you explicitly click **Refresh Catalog**.
