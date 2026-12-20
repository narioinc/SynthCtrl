---
id: flashing
title: Dual-USB Flashing & OTA
sidebar_position: 3
---

# Dual-USB Flashing & GitHub Releases OTA

SynthCtrl runs **two independent firmwares** — `firmware/p4` (ESP32-P4) and `firmware/c6` (ESP32-C6).

## Initial Flashing (ESP-IDF v6.1+)

### Option A: Single USB-C Cable via ESP32-P4 *(Recommended)*

You do **not** need a second USB-to-UART adapter. On the Waveshare `ESP32-P4-WIFI6-DEV-KIT`, the ESP32-P4 can flash the ESP32-C6 directly over the onboard **4-bit SDIO** bus (`espressif/esp-serial-flasher`).

1. Connect the board's **Type-C UART (CH343P)** port to your computer.
2. Run the single-command flasher (builds Web UI + C6 + P4, flashes P4, and stages the 4 C6 binaries at `0xE00000` inside P4's `storage` partition):

```bash
./tools/flash_all_via_p4.sh /dev/ttyACM0
```

*(Pass `--skip-build` to reuse already-built binaries, or `--c6-only` if P4 is already flashed with SynthCtrl.)*

3. When the serial monitor prints **`STAGED ESP32-C6 FIRMWARE FOUND`**, hold tweezers across **`P2` Pin 3 (`GND`) and Pin 4 (`C6_IO9`)** — the two adjacent pads on the unpopulated 4-pad **`P2`** header (labeled **④** in Waveshare's board diagram, between ESP32-C6, ESP32-P4, and the 16 MB flash):

| `P2` Pad | Location *(Ethernet / USB-A at top)* | Signal |
|---|---|---|
| **Pin 1** *(chamfered)* | Leftmost (closest to 40-pin header / ESP32-C6) | `C6_U0TXD` |
| **Pin 2** | 2nd from left | `C6_U0RXD` |
| **Pin 3** | 3rd from left | `GND` |
| **Pin 4** | Rightmost (closest to `ESP32-P4-WIFI6` text / `4R7` inductor) | **`C6_IO9`** *(C6 BOOT)* |

4. Keep holding while the P4 pulses `C6_RST` (`GPIO54`), flashes the bootloader, 8 MB partition table, `ota_data`, and `synthctrl_c6.bin`, and verifies MD5.
5. Once the log prints **`SUCCESS! ESP32-C6 firmware flashed & MD5-verified over SDIO!`**, remove the tweezers. The P4 automatically erases the staging header and boots SynthCtrl normally after 5 seconds.

### Option B: Manual Dual-USB Flashing (External USB-to-TTL)

#### 1. Flash ESP32-P4 (USB Connection #1)
Connect the board's **Type-C UART (CH343P)** port to your computer:

```bash
./tools/flash_p4.sh /dev/ttyACM0
```

#### 2. Flash ESP32-C6 (USB Connection #2)
Connect a 3.3V USB-to-UART adapter to the **`P2`** pads above (`TXD` → Pin 2 `C6_U0RXD`, `RXD` → Pin 1 `C6_U0TXD`, `GND` → Pin 3 `GND`), hold Pin 4 (`C6_IO9`) to `GND` (and hold P4's `BOOT` button so P4 doesn't toggle `C6_RST`), then run:

```bash
./tools/flash_c6.sh /dev/ttyUSB0
```

## Wi-Fi Discovery & Updating Directly from the Web UI (GitHub Releases OTA)

![SynthCtrl Wi-Fi Settings and GitHub Releases OTA View](/img/screenshots/ui-firmware-ota.png)

### Finding SynthCtrl on Your Network
- **mDNS:** Open **`http://synthctrl.local`** from any phone, tablet, or computer on the same Wi-Fi network.
- **UDP Discovery (Port `5006`):** Broadcast `"SYNTHCTRL_DISCOVER"` to UDP port `5006` and ESP32-C6 replies with a JSON payload containing its `ip`, `hostname`, `mode` (`STA`/`AP`), and firmware `version`.
- **First-Time Wi-Fi Setup:** If no Wi-Fi network is saved (or connection fails), connect to the **`SynthCtrl`** hotspot (password: `synthctrl`), open the **`Wi-Fi & OTA`** tab, enter your Wi-Fi SSID & password, and click **Save & Connect**. ESP32-C6 saves the credentials to NVS and automatically restarts into STA mode.

### Over-the-Air Updates
Once both chips are running SynthCtrl, you do not need USB cables for routine updates:

1. Open the **`Wi-Fi & OTA`** tab in the SynthCtrl Web UI.
2. Click **Check for Updates** — ESP32-C6 queries `https://api.github.com/repos/narioinc/SynthCtrl/releases/latest` and downloads `manifest.json`.
3. Click **Update Both (P4 + C6)** (or upload individual `.bin` files):
   - **Step 1 (P4 First)**: C6 verifies the SHA-256 checksum and streams `synthctrl-p4-app.bin` over SDIO into P4's inactive OTA slot. P4 reboots and confirms healthy boot.
   - **Step 2 (C6 Next)**: C6 flashes `synthctrl-c6-app.bin` (which bundles the gzipped Web UI) into its inactive OTA slot and reboots; **ESP32-P4 automatically detects the C6 reboot and re-establishes the 4-bit SDIO link** within ~1 second.
   - Both chips enable `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y` so a bad image automatically reverts to the previous working slot.
4. **Offline / SoftAP Mode**: If SynthCtrl is not connected to home Wi-Fi, download the release binaries from [GitHub Releases](https://github.com/narioinc/SynthCtrl/releases) and upload them directly in the Web UI.

:::tip Flashing an M-VAVE FM-1 Synth?
To flash community firmwares (like SLOOP, JIANT, or Felucca) onto a connected **M-VAVE FM-1** directly from SynthCtrl, see the **[M-VAVE FM-1 Firmware Flasher](/docs/fm1-flasher/overview)** guide.
:::
