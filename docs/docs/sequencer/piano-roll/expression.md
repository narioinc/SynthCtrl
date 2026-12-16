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
