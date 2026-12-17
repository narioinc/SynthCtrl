---
id: expression
title: Velocity, Probability, Ratchets & Microtiming
sidebar_position: 2
---

# Per-Note Expression: Velocity, Probability, Ratchets & Microtiming

Hold **Shift + Click** on any note in the Piano Roll to open the **Note Inspector** bar at the bottom of the grid. Every individual note event in SynthCtrl stores full modern hardware-sequencer modifiers.

## Supported Per-Note Modifiers

- **Velocity (`1`–`127`)**: Controls MIDI note dynamics; visualized as an inline bar along the bottom edge of every note block in the Piano Roll.
- **Probability (`0%`–`100%`)**: Evaluated in real time on ESP32-P4 Core 1 using a deterministic lock-free `xorshift32` PRNG—ideal for generative hi-hat ghost notes and evolving melodic variations.
- **Ratchets / Retrigs (`1×`–`8×`)**: Subdivides a single step into 2 to 8 rapid retriggers automatically scheduled at 480 PPQN resolution. Ratcheted notes highlight in **magenta** (`×2`, `×4`, etc.) on the Piano Roll.
- **Microtiming (`-60` to `+60` ticks)**: Shifts an individual note ahead of or behind the quantized grid (at 120 ticks per 16th step, ±60 ticks covers ±50% of a step) for human feel and laid-back pocket grooves.
- **Conditional Triggers**: `ALWAYS`, `1:2`, `2:2`, `1:4`–`4:4`, `FIRST`, `FILL`, and `!FILL` (triggered live using the top-bar **FILL** button).

![Piano Roll with Velocity Lane, 2 simultaneous CC Automation lanes, and generative tools](/img/screenshots/ui-piano-roll-lanes.png)

## Velocity Bar Lane

Click **Vel Lane** in the Piano Roll toolbar to open a draggable **Velocity Bar Lane** spanning all steps (`1–64`) of the active track. Click and drag vertically on any step containing notes to sculpt dynamics and accents in real time (synced immediately to the ESP32-P4).

## Multi-Lane CC Automation & Parameter Locks (Up to 4 Lanes)

Click **CC Lanes** to reveal simultaneous **CC Automation / Parameter Lock** lanes directly below the grid (up to **4 independent lanes per track**, color-coded cyan, violet, pink, and green, matching `SC_MAX_CC_LANES` on the ESP32-P4):

- **Add / Remove Lanes**: Click **+ Add CC Lane (N/4)** to stack up to four simultaneous CC lanes (e.g., Filter Cutoff + Resonance + Mod Wheel + FM Macro); click `×` on a lane header to remove it.
- **Target Any CC**: Pick a named parameter from the active preset dropdown (e.g., `CC 74 · Filter`, `CC 16 · Macro 1`) or enter any raw MIDI `CC#` (`0–127`).
- **Full Track Length**: Each lane scrolls smoothly across all `1–64` steps of the track.
- **Paint & Clear**: Click and drag across bars to paint values; **double-click** a step to clear its lock, or click **Clear** to wipe the lane.
- **Smooth Ramp vs. Stepped P-Lock**: Toggle **Smooth Ramp** for linear tick-by-tick interpolation between points on the ESP32-P4, or **Stepped P-Lock** for crisp per-step parameter jumps.

## Generative Tools

- **Rnd Scale**: Generates a new melodic phrase snapped to the top bar's active **Key & Scale** (2-octave range, varied velocities, musically weighted toward downbeats).
- **Mutate**: Subtly evolves your existing pattern — roughly 30% of notes are nudged by ±1 scale degree, shifted by ±1 step, or varied in velocity, preserving the original groove while introducing fresh variations.
- **Shift / Double / Transpose**: Use `<<`, `>>`, `×2`, `+Oct`, `-Oct`, and **UNDO** (up to 20 steps) to rearrange ideas non-destructively.
