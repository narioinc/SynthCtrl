---
id: drum-pads
title: 64 Velocity-Sensitive Drum & Sample Pads
sidebar_position: 1
---

# 8×8 Pad Matrix: Drum & Sample Pad Mode

Switch any track to **8×8 Pad Matrix** mode to play drums, percussion, and one-shot samples on a **64-pad grid** modeled after modern hardware pad controllers.

![SynthCtrl 8x8 Drum and Sample Pads](/img/screenshots/ui-pads-drums.png)

## Key Features

- **Preset-Driven Labels & Colors**: Every pad automatically displays its label (e.g., `Kick`, `Rim`, `Snare`, `Clap`, `CHat`, `OHat`, `Perc1`) and MIDI note number (`N36`–`N99`) from the currently active **Preset Slot (1–8)**.
- **Touch Velocity Sensitivity**: On touchscreens and mouse clicks, vertical tap position across a pad dynamically scales output velocity from **45 (bottom edge)** up to **127 (top edge)** for expressive finger drumming.
- **Per-Pad Channel Routing**: Each pad in a preset slot can either inherit the track's MIDI channel or route to a dedicated channel override (e.g., M-VAVE FM-1 Sloop Drum Channel 4 or standard GM Channel 10).
- **Zero-Latency Live Audition**: Tapping a pad sends a `SC_MSG_LIVE_MIDI` 4-byte USB-MIDI packet straight over WebSocket → ESP32-C6 → 4-bit SDIO → ESP32-P4 USB Host Bulk OUT.
