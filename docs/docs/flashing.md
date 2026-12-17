---
id: flashing
title: Dual-USB Flashing & OTA
sidebar_position: 3
---

# Dual-USB Flashing & GitHub Releases OTA

SynthCtrl runs **two independent firmwares** — `firmware/p4` (ESP32-P4) and `firmware/c6` (ESP32-C6).

## Initial Dual-USB Flashing (ESP-IDF v5.4+)

### 1. Flash ESP32-P4 (USB Connection #1)
Connect the board's **Type-C UART (CH343P)** port to your computer:

```bash
./tools/flash_p4.sh /dev/ttyACM0
```

### 2. Flash ESP32-C6 (USB Connection #2)
Connect a USB-to-UART adapter to the Waveshare board's **ESP32-C6 UART pads** (`U0TXD`, `U0RXD`, `GND`), hold C6 `BOOT` while pulsing `EN` to enter download mode, then run:

```bash
./tools/flash_c6.sh /dev/ttyUSB0
```

## Updating Directly from the Web UI (GitHub Releases OTA)

![SynthCtrl Firmware and GitHub Releases OTA View](/img/screenshots/ui-firmware-ota.png)

Once both chips are running SynthCtrl, you do not need USB cables for routine updates:

1. Open the **Firmware** tab in the SynthCtrl Web UI.
2. Click **Check for Updates** — ESP32-C6 queries `https://api.github.com/repos/narioinc/SynthCtrl/releases/latest` and downloads `manifest.json`.
3. Click **Update Both (P4 + C6)**:
   - **Step 1 (P4 First)**: C6 verifies the SHA-256 checksum and streams `synthctrl-p4-app.bin` over SDIO into P4's inactive OTA slot. P4 reboots and confirms healthy boot.
   - **Step 2 (C6 Next)**: C6 flashes the updated LittleFS Web UI and `synthctrl-c6-app.bin` into its inactive OTA slot, then reboots.
   - Both chips enable `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y` so a bad image automatically reverts to the previous working slot.
4. **Offline / SoftAP Mode**: If SynthCtrl is not connected to home Wi-Fi, download the release binaries from [GitHub Releases](https://github.com/narioinc/SynthCtrl/releases) and upload them directly in the Web UI.

:::tip Flashing an M-VAVE FM-1 Synth?
To flash community firmwares (like SLOOP, JIANT, or Felucca) onto a connected **M-VAVE FM-1** directly from SynthCtrl, see the **[M-VAVE FM-1 Firmware Flasher](/docs/fm1-flasher/overview)** guide.
:::
