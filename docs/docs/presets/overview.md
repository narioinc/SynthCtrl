---
id: overview
title: 8-Slot Preset System Overview
sidebar_position: 1
---

# 8-Slot MIDI Mapping Preset System

SynthCtrl provides **8 persistent MIDI mapping preset slots** stored in ESP32-P4 flash (`NVS`) and exposed in the **Presets** tab of the embedded Web UI.

![SynthCtrl 8-Slot Preset Manager](/img/screenshots/ui-presets-sloop.png)

## Built-In + User Slot Architecture

| Slot | Default Name | Type | Description |
|---|---|---|---|
| **Slot 1** | **M-VAVE FM-1 Sloop** | Built-in | 4-track groovebox channels, Bank Select (`CC 0`), Drum Delay (`CC 94`), drum pad map |
| **Slot 2** | **M-VAVE FM-1 Jiant** | Built-in | `EDIT 1` & `EDIT 2` macro knobs (`CC 16–23`), live sound-warping controls |
| **Slots 3–8** | **User Preset 1–6** | Customizable | 6 dedicated slots for other M-VAVE FM-1 builds or any 8-track USB MIDI synth |

Every slot stores its own **name**, **8-track default MIDI channel map**, up to **16 named CC macro knobs**, and a complete **64-pad (8×8) note/label/color map**—and can be **exported or imported as `.json`** or reset to defaults at any time.

![Synth Editor with macro knobs, interactive ADSR envelope visualizer, and 2 MIDI LFOs](/img/screenshots/ui-presets-adsr.png)

## Interactive ADSR Envelope Visualizer

Below the live macro knobs, the **ADSR Envelope** panel displays a real-time SVG curve driven by **Attack**, **Decay**, **Sustain**, and **Release** sliders. Each stage defaults to standard MIDI CC (`73` Attack, `75` Decay, `79` Sustain, `72` Release) and can be remapped to any CC number (`0–127`) to match any M-VAVE FM-1 firmware or USB-MIDI synth.

## Built-In BPM-Synced MIDI LFOs

Each of the 8 tracks includes **2 independent MIDI LFOs** executed directly on ESP32-P4 Core 1 at 480 PPQN (no browser jitter):
- **Waveforms**: Sine, Triangle, Saw, Square, and Sample & Hold.
- **Rates**: `1/4 Note`, `1/2 Note`, `1 Bar`, `2 Bars`, and `4 Bars` (synced to master BPM).
- **Target**: Any MIDI `CC#` (`0–127`) with adjustable **Depth** (`0–63`) and **Center** (`0–127`) plus automatic duplicate-value suppression.
