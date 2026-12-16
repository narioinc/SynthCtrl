---
id: presets
title: M-VAVE FM-1 & 8-Slot Presets
sidebar_position: 5
---

# 8-Slot MIDI Mapping Presets

SynthCtrl includes **8 persistent MIDI mapping preset slots** stored in ESP32-P4 flash. Slots 1 and 2 ship with factory defaults for the **M-VAVE FM-1** community firmwares, while Slots 3–8 are freely customizable for any other synth.

| Slot | Default Name | Factory Default Configuration |
|---|---|---|
| **Slot 1** | **M-VAVE FM-1 Sloop** | 4-track groovebox channels (Ch 1–3 Synths, Ch 4 Drums; Ch 5–8 extra), Bank Select (`CC 0`), Mod (`CC 1`), Vol (`CC 7`), Pan (`CC 10`), Expr (`CC 11`), Filter (`CC 74`), Reverb (`CC 91`), **Drum Delay (`CC 94`)**, plus pre-labeled drum pad map. |
| **Slot 2** | **M-VAVE FM-1 Jiant** | Dedicated 8-knob macro layout mapped to **`CC 16–23`** (`EDIT 1A–1D` & `EDIT 2A–2D`), Mod (`CC 1`), Vol (`CC 7`), and standard Ch 10 drum map. |
| **Slot 3** | **User Preset 1** | Editable user slot (custom CC labels, ranges, channels, and 64 pad mappings). |
| **Slot 4** | **User Preset 2** | Editable user slot. |
| **Slot 5** | **User Preset 3** | Editable user slot. |
| **Slot 6** | **User Preset 4** | Editable user slot. |
| **Slot 7** | **User Preset 5** | Editable user slot. |
| **Slot 8** | **User Preset 6** | Editable user slot. |

## Customizing Slots 3–8

Each preset slot lets you configure:
- **Slot Name** and **Default MIDI Channels** for all 8 tracks.
- **Up to 16 Named CC Knobs**: CC number (0–127), min/max bounds, default value, and bipolar flag.
- **64-Pad (8×8) Map**: Custom MIDI note, optional per-pad channel override, pad label, and color.
- **Clone, Reset & JSON Export/Import**: Duplicate Sloop or Jiant into a user slot as a starting point, or share `.json` preset files.
