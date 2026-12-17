---
id: backup-troubleshooting
title: Flash Backup & Troubleshooting
sidebar_position: 3
---

# Full Flash Backup & Troubleshooting

## Backing Up the Full FM-1 Flash to MicroSD

When your FM-1 is in **`m-bootloader` MIDI mode**, SynthCtrl can read the **entire SPI flash** (typically **1024 KB**, including the boot area, active firmware, user presets, and factory key area) directly onto your MicroSD card — no PC required.

### How to Back Up
1. Ensure a **FAT32 MicroSD card** is inserted in the ESP32-P4 (`SD READY`).
2. Boot the FM-1 into **`m-bootloader` MIDI mode** (hold **`PLAY`** while powering on → **MIDI mode**).
3. In **`⚡ FM-1 Hub`**, confirm the violet **`m-bootloader`** badge is visible.
4. Click **Backup Flash to SD**.
5. SynthCtrl will:
   - Re-verify `m-bootloader` using **`CMD 0x12`** *(for safety, SynthCtrl never sends read commands to stock firmware, because `0x23` differs by only one bit from stock's destructive `0x21` erase command)*.
   - Read the full flash via **`CMD 0x23`** in 512-byte chunks, validating the echoed `(provider, address, count)` header on every chunk with automatic retries.
   - Save the dump to **`/sdcard/fm1/fm1-backup-<uid>.bin`** (using the last 8 hex digits of your flash chip's unique ID).
6. Once finished, the `.bin` file appears in the **Saved on SD (`/sdcard/fm1/`)** bar.

:::tip Restoring a `.bin` Backup
A `.bin` file is a raw full-flash image compatible with **[`M-Flasher`](https://github.com/jvitkauskas/m-flasher)**. To restore it later, copy `/sdcard/fm1/fm1-backup-<uid>.bin` to a PC, put the FM-1 in raw **Download mode** (hold `REC` at power-on), and restore using `M-Flasher`.
:::

## MicroSD Folder Layout

SynthCtrl stores all FM-1 files in a single folder on the ESP32-P4 MicroSD card (SDMMC Slot 0):

```text
/sdcard/
└── fm1/
    ├── sloop-v1.4.fwsc          # Verified firmware packages saved before flashing
    ├── jiant-v1.2.fwsc
    └── fm1-backup-deadbeef.bin  # Full 1 MiB SPI flash backup from m-bootloader
```

## Troubleshooting

| Symptom | Likely Cause | Fix |
|---|---|---|
| **`⚡ FM-1 Hub` tab does not appear** | FM-1 isn't plugged in, charge-only USB cable, or currently running CFW has no OTA identity handler | Use a known-good USB **data** cable on a **USB-A Host** port. If using `m-bootloader`, hold **`PLAY`** at power-on → **MIDI mode**, then wait or reload. |
| **Amber `MicroSD Card Required` banner** | No MicroSD card inserted, or card is not formatted FAT32 | Format a MicroSD card as **FAT32**, insert it into the ESP32-P4 TF slot, and reboot SynthCtrl. |
| **`Backup Flash to SD` is disabled** | Either no MicroSD card is inserted, or the FM-1 is not in `m-bootloader` MIDI mode | Enter `m-bootloader` **MIDI mode** (`PLAY` at power-on) and confirm the violet `m-bootloader` badge appears, with `SD READY`. |
| **Browser tab is slow / timeout during flash** | Mobile/desktop browsers throttle background tabs | Keep the SynthCtrl browser tab **open and in the foreground** until the flash completes. |
| **Progress stops at `49%` briefly** | Transition between `m-bootloader` Pass 1 (verify) and Pass 2 (write) | Normal — `m-bootloader` is erasing the first sector before requesting Pass 2 reads. Wait a few seconds. |
| **`FM-1 OTA loader did not respond after Stage 1`** | Custom firmware did not reboot into `ota-FM-1_*` | If you have `m-bootloader`, boot directly into **MIDI mode** (`PLAY` at power-on) and flash again (skips Stage 1). |
| **FM-1 won't boot after an interrupted flash** | Incomplete firmware image | With `m-bootloader`, power-cycle the FM-1 — it automatically boots into **MIDI mode** so you can re-flash right away from SynthCtrl. Without `m-bootloader`, use a PC with `M-Flasher` or hardware recovery. |
