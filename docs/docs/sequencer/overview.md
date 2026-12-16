---
id: overview
title: 8-Track Sequencer Overview
sidebar_position: 1
---

# 8-Track Sequencer Overview

SynthCtrl runs **8 independent sequencer tracks** (`Track 1`–`Track 8`) simultaneously on the ESP32-P4's dedicated Core 1 real-time engine. Each track maps to its own configurable **MIDI Channel (1–16)**, defaulting to Channels 1–8 so you can drive multi-track synths like the **M-VAVE FM-1 (Sloop / Jiant)** or any 8-part multitimbral USB MIDI setup right out of the box.

![SynthCtrl Piano Roll and 8-Track Strip](/img/screenshots/ui-piano-roll.png)

## Instant View Switching Per Track

Every track can switch at any moment between two complementary interfaces without losing notes:

- **🎹 Piano Roll (Keys & Chords)**: Designed for polyphonic chords, basslines, pads, ties/legato, and complex melodic phrasing.
- **🎛 8×8 Pad Matrix (Drums & Samples)**: Designed for finger drumming, 64-pad sample kits, step sequencing with Euclidean rhythms, isomorphic scale playing, and live scene launching.

## Per-Track Independence (Polymeter & Groove)

Each of the 8 tracks maintains its own:
- **MIDI Channel** (`Ch 1`–`Ch 16`)
- **Pattern Length** (`4` to `64` steps, supporting polymetric loops like 12-step leads over 16-step drums)
- **Clock Division** (`1/4`, `1/8`, `1/8T`, `1/16`, `1/16T`, `1/32`, `2x`)
- **Per-Track Swing** (`50%` straight up to `75%` heavy shuffle)
- **Mute & Solo** state + Program Change & Bank Select

Explore the child pages in the sidebar for deep dives into every Piano Roll, 8×8 Pad, Timing, Mixer, and Song Mode feature.
