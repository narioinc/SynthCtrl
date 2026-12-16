---
id: step-euclidean
title: Drum Step Sequencer & Euclidean Generator
sidebar_position: 2
---

# Drum Step Sequencer & Euclidean Rhythm Generator

Select **Drum Step + Euclidean** inside the 8×8 Pad Matrix to program tight percussion patterns and instant polyrhythms.

![SynthCtrl Drum Step Sequencer and Euclidean Generator](/img/screenshots/ui-pads-step-euclidean.png)

## Step Programming Workflow

1. Tap any of the **64 pads** below to select the target drum voice (e.g., `Kick (N36)`, `Snare (N38)`, `CHat (N41)`).
2. Click or tap steps **1–16** in the step bar above to toggle hits on or off.
3. The live amber **playhead** highlights the active step in real time as the ESP32-P4 clock runs.

## Built-In Euclidean Rhythm Generator `E(k, n, rot)`

SynthCtrl implements the exact Bjorklund / Euclidean distribution both in the UI and directly on the ESP32-P4 (`SC_MSG_EUCLIDEAN_GEN`):

- **Pulses (`k`)**: Number of evenly distributed hits to generate (e.g., `5` for Cuban cinquillo, `3` for tresillo).
- **Steps (`n`)**: Uses the active track's step length (e.g., `16`, `12`, `8`).
- **Rotation (`rot`)**: Shifts the generated pattern clockwise around the bar to place accents on off-beats.

Click **Generate Euclidean** to immediately populate the selected drum voice's pattern and sync it to P4.
