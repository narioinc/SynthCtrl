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

## How It Works

Unlike browser-only flashers that depend on Chrome's Web MIDI API, SynthCtrl tunnels the M-VAVE / JieLi AC791N SysEx update protocol straight through its dual-MCU link:

```text
Browser / Phone UI  <── WebSocket (SC frames) ──>  ESP32-C6FH8 (Wi-Fi + Web UI)
(thefirmwarehub.com)                                      │
                                                  4-bit SDIO (20 MHz)
                                                          ▼
MicroSD Card (.fwsc / .bin)  <── FATFS ──>  ESP32-P4 (USB Host + Sequencer)
       /sdcard/fm1/                                       │
                                            USB-MIDI SysEx (4-byte packets)
                                                          ▼
                                             M-VAVE FM-1 (JieLi AC791N)
```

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

### 4. Download & Flash, Upload Local `.fwsc`, or Re-Flash Offline from MicroSD
- **From The Firmware Hub:** Use the search box, category dropdown, and sort menu (*Most Installed*, *Most Stars*, *Newest*), then click **Download & Flash** on any firmware card.
- **From a local file:** Click **Save & Flash Local `.fwsc`** and pick a `.fwsc` package from your device.
- **Offline from MicroSD (no internet needed):** Click any saved cyan **`⚡ *.fwsc`** button in the **Saved on SD (`/sdcard/fm1/`)** bar. SynthCtrl reads the file straight off the ESP32-P4 MicroSD card (`SC_MSG_SD_READ_*`), re-validates its `AC791N` header, and flashes it directly without re-downloading or rewriting to SD. *(You can also copy `.fwsc` files directly into `/sdcard/fm1/` using a PC card reader.)*

### 5. What Happens During Flashing
Playback is automatically stopped, and SynthCtrl runs these checks before touching the FM-1:
1. **SHA-256 verification** (for Firmware Hub downloads) to catch corrupted transfers.
2. **`.fwsc` header validation** — strips the 20-byte product markers, LFSR-decodes the 64-byte header, checks CRC-16/XMODEM, image length, and confirms the target chip is `AC791N`.
3. **MicroSD archive** — streams the verified file to `/sdcard/fm1/<filename>`.
4. **USB-MIDI SysEx transfer** — kicks the FM-1 (`F0 22 24 35 7F F7`) and serves its `CMD 0x30` read requests until the FM-1 completes and reboots.

:::warning Do Not Unplug Power
Keep both SynthCtrl and the FM-1 powered and connected until the progress bar reaches **100%** and the **FM-1's own screen finishes rebooting**.
:::

## Attribution & License

The online firmware catalog is sourced from [The Firmware Hub](https://thefirmwarehub.com) under **CC-BY-4.0**. Each firmware card links directly to its respective creator and source repository, and SynthCtrl caches `catalog.json` for 24 hours so it is fetched at most once per day unless you explicitly click **Refresh Catalog**.
