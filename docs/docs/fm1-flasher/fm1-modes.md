---
id: fm1-modes
title: Preparing the FM-1 (m-bootloader)
sidebar_position: 2
---

# Preparing the M-VAVE FM-1

How you put the FM-1 into update mode depends on whether it is running **M-VAVE's stock bootloader** or the community open-source **[`m-bootloader`](https://github.com/jvitkauskas/m-bootloader)**.

## Quick Mode Comparison

| Mode | How to Enter on FM-1 | USB Identity | Works with SynthCtrl? | Preserves `m-bootloader`? |
|---|---|---|---|---|
| **`m-bootloader` MIDI mode** *(Recommended)* | Hold **PLAY** while powering on → select **MIDI mode** *(or auto-opens on bad firmware)* | `ota-FM-1_900` (`FM-1 Update`, `1209:0002`) | **Yes** — 1-stage, two-pass verified + full flash backup | **Yes** (boot area `0x0000–0x3FFF` is never written) |
| **Normal booted firmware** (stock / OTA-capable CFW) | Power on normally | `FM-1_V16` *(varies)* | **Yes** — 2-stage automatic via SysEx `F0 22 24 35 7F F7` | **No** if flashing an official M-VAVE update (may restore stock bootloader) |
| **Raw Download mode** (JieLi ROM loader) | Hold **REC** while powering on *(or SysEx `F0 22 24 35 7D F7`)* | Not USB-MIDI (raw ROM USB) | **No** — use **`M-Flasher`** on a PC | Managed by `M-Flasher` |

## Method A: Using `m-bootloader` MIDI Mode (Recommended)

If you have `m-bootloader` installed on your FM-1, **MIDI mode** is the safest and most reliable way to flash with SynthCtrl — it works even when your currently installed custom firmware does not implement an OTA updater, or after a bad/interrupted flash.

1. Turn the FM-1 **off**.
2. **Hold the `PLAY` button** and switch the FM-1 **on**. Keep holding until the `m-bootloader` recovery menu appears.
   - *(Tip: If the previous firmware failed its checksum or is missing, `m-bootloader` automatically opens straight into MIDI mode — no key press needed.)*
3. Scroll to **`MIDI MODE`** and select it.
4. Connect the FM-1 to SynthCtrl's **USB-A Host** port and open **`⚡ FM-1 Hub`**.
5. Confirm you see both:
   - `FM-1: ota-FM-1_900`
   - `m-bootloader <version> · 1024 KB` (violet badge — hover it to see your chip key, JEDEC ID, and unique flash ID).

### Understanding Two-Pass Flashing (`m-bootloader`)
When flashing inside `m-bootloader` MIDI mode, the FM-1 reads the firmware package **twice** over USB-MIDI for safety:

1. **Pass 1/2 (`0–49%`) — Verify:** *`Verifying package on FM-1 (pass 1/2 — nothing erased yet)...`*
   - `m-bootloader` checks the header, verifies the package matches your chip's key, and calculates CRCs for the entire `flash.bin` image. **Nothing in flash is erased during Pass 1.**
2. **Pass 2/2 (`50–99%`) — Write & Verify:** *`Writing & verifying flash on FM-1 (pass 2/2)...`*
   - Erases `0x4000`, writes and verifies each changed sector (skipping sectors that already match), and writes `0x4000` last so a partial write can never boot as a broken firmware.
3. **Finish (`100%`):** Sends the completion read (`0xF0000000`), resets the FM-1, and boots your new firmware.

:::tip Why `m-bootloader` stays safe
MIDI mode only ever writes inside `[0x4000, size)`. Both the bootloader region (`0x0000–0x3FFF`) and the factory key area (`0xFF000+`) are completely untouched.
:::

## Method B: Flashing from a Running Firmware (No Buttons)

If your FM-1 is running **stock M-VAVE firmware** (or a custom firmware that retains M-VAVE's SysEx OTA service):

1. Power on the FM-1 normally and plug it into SynthCtrl's **USB-A Host** port.
2. Open **`⚡ FM-1 Hub`** and pick a firmware.
3. SynthCtrl runs the **two-stage** stock update automatically:
   - **Stage 1 (`Staging OTA loader`):** Sends `F0 22 24 35 7F F7`, serves the `.fwsc` image until `0xE0000000`, and waits for the FM-1 to restart into its temporary `ota-FM-1_*` RAM loader.
   - **Stage 2 (`Writing firmware to FM-1`):** Kicks `F0 22 24 35 7F F7` again, serves the image until `0xF0000000`, and waits for the FM-1 to reboot.

:::caution Special Firmware Exceptions
- **Keeping `m-bootloader`:** Running an official M-VAVE updater through a *normal booted* stock firmware can overwrite `m-bootloader` back to M-VAVE's stock bootloader. Prefer **MIDI mode** (Method A) when switching firmwares.
- **Firmwares that reject `ota-FM-1_900`:** A small number of installers (such as **Baud Girl**, per the `m-bootloader` docs) explicitly require M-VAVE's stock updater and refuse `ota-FM-1_900`. For those, install from M-VAVE's stock firmware first and then reinstall `m-bootloader` via `M-Flasher`.
:::

## Why Raw Download Mode (`REC`) Doesn't Work Here

Holding **`REC`** while powering on the FM-1 (or sending SysEx `F0 22 24 35 7D F7`) puts the JieLi AC791N directly into its **mask-ROM USB download mode**. In that mode, the FM-1 is **not** a USB-MIDI device — it expects `M-Flasher`'s proprietary low-level USB loader protocol. Use **MIDI mode (`PLAY`)** for SynthCtrl, and reserve **Download mode (`REC`)** for a computer running `M-Flasher`.
