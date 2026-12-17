---
id: intro
title: Introduction
sidebar_position: 1
---

# Welcome to SynthCtrl

**SynthCtrl** is an open-source, standalone, low-cost **USB MIDI hardware sequencer** built on the [Waveshare ESP32-P4-WIFI6-DEV-KIT](https://docs.waveshare.com/ESP32-P4-WIFI6-DEV-KIT).

It pairs two specialized RISC-V microcontrollers so you get **rock-solid hardware MIDI timing** and a **modern browser-based Piano Roll + 8×8 Pad UI** with **zero desktop software required**:

- **ESP32-P4** runs the dedicated real-time 8-track sequencer at **480 PPQN** (with CC automation & 2 MIDI LFOs per track) and drives **any class-compliant USB-MIDI synth** directly over its **USB Host OTG** port—no BLE-MIDI latency.
- **ESP32-C6FH8** connects to your saved Wi-Fi in **STA mode** on boot (falling back automatically to SoftAP + **Captive Portal** if connection fails) and hosts the embedded JavaScript Web UI, WebSocket live control, and GitHub Releases OTA.

## Primary Use Case

Plug your **M-VAVE FM-1** (running **Sloop**, **Jiant**, or stock firmware) — or any class-compliant 8-track USB MIDI synthesizer — straight into the ESP32-P4 USB Host port. Connect your phone, tablet, or laptop to the `SynthCtrl` Wi-Fi network, open `http://synthctrl.local`, and start sequencing immediately.

## Key Capabilities

- **8 Independent Tracks**: Each track maps to its own configurable MIDI channel (defaulting to Channels 1–8, remappable 1–16) with its own independent sequencer.
- **Piano Roll ↔ 8×8 Pad Matrix**: Switch any track seamlessly between a full polyphonic Piano Roll (chords, ties, microtiming, velocity & CC automation) and an 8×8 (64-pad) drum/sample/chord matrix.
- **8-Slot MIDI Preset System**: Slot 1 for **M-VAVE FM-1 (Sloop)**, Slot 2 for **M-VAVE FM-1 (Jiant)**, plus **6 customizable user preset slots** (Slots 3–8).
- **Dual-USB Flashing + In-UI GitHub OTA**: Flash P4 and C6 independently via USB, then update both chips straight from GitHub Releases inside the Web UI.
