---
id: basics
title: Polyphonic Entry, Chords & Gate
sidebar_position: 1
---

# Piano Roll: Polyphonic Entry, Chords & Gate Lengths

The **Piano Roll** unlocks full polyphonic authoring for synth tracks—letting you stack multi-note chords, hold legato pads across bars, and craft intricate lead phrases that step-pad grids cannot easily express.

![SynthCtrl Polyphonic Piano Roll](/img/screenshots/ui-piano-roll.png)

## Core Controls

| Control | Behavior |
|---|---|
| **Left Piano Keyboard** | Click or tap any key (`C2`–`C6`) to immediately audition that pitch live on the connected USB MIDI synth. |
| **Click Grid Cell** | Places a note (or full chord when Stamp mode is active) at the clicked pitch and step. Clicking an existing note removes it. |
| **Gate Selector** | Sets the duration of newly placed notes: `1/32` (`0.5` step), `1/16` (`1` step), `1/8` (`2` steps), `1/4` (`4` steps), or `1/2` (`8` steps) for sustained chords and ties. |
| **Chord Stamp Mode** | Choose `Single`, `Major`, `Minor`, `Maj7`, `Min7`, or `Sus4` to stamp full polyphonic voicings in a single click or tap. |
| **Clear** | Clears all notes on the active track without affecting the other 7 tracks. |

## Voice-Stealing Protection on Compact FM Synths

On the ESP32-P4 engine, due **Note-Off** messages are always emitted *before* **Note-On** messages on the same 480 PPQN tick, preventing voice stealing when consecutive chords touch edge-to-edge on polyphony-limited synths like the M-VAVE FM-1.
