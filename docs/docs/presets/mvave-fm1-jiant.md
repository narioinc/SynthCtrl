---
id: mvave-fm1-jiant
title: "Slot 2: M-VAVE FM-1 Jiant"
sidebar_position: 3
---

# Slot 2: M-VAVE FM-1 (Jiant Custom Firmware)

**Slot 2** ships pre-configured for the **Jiant (Jiant FM)** bio-synthetic / generative custom firmware on the M-VAVE FM-1.

![M-VAVE FM-1 Jiant CC 16-23 Macro Knobs and Slot Editor](/img/screenshots/ui-presets-jiant.png)

## Built-In Jiant `EDIT 1` & `EDIT 2` Macro Knobs (`CC 16–23`)

Jiant exposes its real-time sound-shaping engine parameters on **MIDI CC 16 through CC 23**. Selecting Slot 2 automatically populates 8 dedicated rotary knobs plus Mod Wheel and Volume:

| Knob | MIDI CC | Engine Target |
|---|---|---|
| **Edit 1A–1D** | `CC 16`–`CC 19` | Jiant `EDIT 1` active sound-shaping macros |
| **Edit 2A–2D** | `CC 20`–`CC 23` | Jiant `EDIT 2` active sound-shaping macros |
| **Mod Wheel** | `CC 1` | Global modulation depth |
| **Volume** | `CC 7` | Output level |

Turning any knob in the Web UI streams immediate `SC_MSG_LIVE_MIDI` CC packets to the FM-1 over USB Host, and these CCs can also be automated with stepped parameter locks or smooth linear ramps on ESP32-P4.
