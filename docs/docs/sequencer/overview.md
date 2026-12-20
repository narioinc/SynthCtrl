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

## Dark & Light Themes + 60/120 Hz Smooth Playhead

Click the **`☀ Light` / `☾ Dark`** button in the top bar to switch between the studio Dark theme and a high-contrast Light theme (automatically saved in your browser's `localStorage` and applied to the Piano Roll canvas, 8×8 pads, and FM-1 Hub).

![SynthCtrl Light Theme — Piano Roll and CC Lanes](/img/screenshots/ui-piano-roll-light.png)

To keep the UI silky-smooth without disturbing hardware MIDI timing:
- **Monotonic Frequency-Locked Playhead**: A 480-PPQN PLL gently disciplines playback speed (±4%) against ESP32-P4's 30 Hz `PLAYHEAD_TICK` stream so Wi-Fi packet jitter never causes backward jumps or stutters.
- **60/120 Hz GPU-Composited Overlays**: The yellow playhead in the Piano Roll, Velocity Lane, all 4 CC Lanes, and the Drum Step + Euclidean bar animates via `requestAnimationFrame` + `translate3d()` with `overflow: hidden` and `contain: layout paint` — **zero canvas redraws and zero Preact re-renders during playback**.
- **Zero-Lag Wi-Fi Pads**: ESP32-C6 runs with `WIFI_PS_NONE` (no 100–300 ms DTIM modem sleep) and `TCP_NODELAY = 1`, while 8×8 pad taps send MIDI first and flash via direct DOM class toggle.

Explore the child pages in the sidebar for deep dives into every Piano Roll, 8×8 Pad, Timing, Mixer, and Song Mode feature.
