---
id: sequencer
title: 8-Track Sequencer Guide
sidebar_position: 4
---

# 8-Track Sequencer: Piano Roll & 8×8 Pad Matrix

SynthCtrl provides **8 independent sequencer tracks** (`Track 1` through `Track 8`). Each track corresponds to its own configurable MIDI channel (defaulting to **MIDI Channels 1–8**, remappable to **1–16**).

## Instant View Switching Per Track

Every track can switch at any time between two complementary interfaces:

### 1. Polyphonic Piano Roll
Designed for keys, chords, basslines, pads, and complex melodic phrasing that cannot be authored easily on a step-pad grid:
- Full **polyphonic chord entry** (up to 16 voices per step, 256 note events per track).
- Variable note gate lengths (from staccato ticks to multi-bar ties/legato).
- Per-note **velocity**, **microtiming nudge** (±60 ticks), **probability** (0–100%), **ratchets** (1x–8x), and **conditional triggers** (`1:2`, `2:4`, `FIRST`, `FILL`, `!FILL`).
- Scale-fold mode, ghost notes from other tracks, and docked **CC Automation / Parameter Lock** lanes.

### 2. 8×8 Pad Matrix (64 Pads)
Designed for drums, samples, finger-drumming, and live performance:
- **Drum / Sample Pad Mode**: 64 velocity-sensitive pads labeled and color-coded from the active MIDI preset slot, with Note Repeat (`1/8`, `1/16`, `1/32`) and Mute/Solo modifiers.
- **Drum Step Sequencer Mode**: Classic 16/32/64-step grid per pad with Euclidean rhythm generation.
- **Isomorphic Scale / Chord Mode**: Launchpad/Push-style melodic 8×8 layout with root highlighting.
- **Scene Launcher Mode**: 8 tracks × 8 pattern scenes for live quantized arrangement.

## Real-Time Timing Optimization (ESP32-P4)

To guarantee tight hardware-sequencer timing with near-zero latency:
- **Dedicated Core 1**: Runs the `gptimer` 480 PPQN tick loop at priority 22 with **zero heap allocations** and **zero blocking flash/Wi-Fi I/O**.
- **Lock-Free SPSC Ring Buffer**: Core 1 pushes 4-byte USB-MIDI packets via C11 atomics (`memory_order_release`/`acquire`) directly to Core 0's USB Host Bulk OUT task.
- **Note-Off First Ordering**: Due Note-Off events are emitted before Note-On events on the same tick to prevent voice stealing on compact FM synths like the M-VAVE FM-1.
