---
id: timing-engine
title: 480 PPQN Timing Engine, Swing & MIDI Clock
sidebar_position: 1
---

# 480 PPQN Core 1 Timing Engine, Swing & MIDI Clock

Tight, jitter-free timing is the core reason SynthCtrl splits its workload across two microcontrollers.

## ESP32-P4 Core 1 Real-Time Pipeline

1. **Hardware `gptimer` ISR (`IRAM_ATTR`)**: Configured at 1 MHz (1 µs resolution) to fire at **480 PPQN** (120 ticks per 16th note) across `20.0`–`300.0 BPM` (`0.1 BPM` precision + Tap Tempo).
2. **Zero Heap Allocations**: All 8 tracks, 64 active voice-off slots, 64 ratchet slots, and CC automation lanes live in fixed pre-allocated memory pools—no `malloc`/`free` ever runs inside the tick loop.
3. **Lock-Free SPSC Ring Buffer**: Core 1 pushes 4-byte USB-MIDI Event Packets into `sc_midi_ring_t` using C11 atomics (`memory_order_release`/`acquire`). Core 0 batches up to 16 packets per USB Bulk OUT frame directly to your synth.

## Swing & External Clock Sync

- **Per-Track Swing (`50%`–`75%`)**: Delays odd 16th-note subdivisions smoothly in 480 PPQN ticks.
- **MIDI Clock Out (`0xF8`)**: Emits standard 24 PPQN MIDI Clock (every 20 internal ticks) plus `Start (0xFA)`, `Continue (0xFB)`, and `Stop (0xFC)` so external synths, delays, and LFOs lock tightly to SynthCtrl.
- **External MIDI Clock Slave**: Incoming USB MIDI `0xFA`/`0xFC` and live notes are drained on every tick for hardware sync and quantized live recording.
