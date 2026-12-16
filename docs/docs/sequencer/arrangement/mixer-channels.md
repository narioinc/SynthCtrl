---
id: mixer-channels
title: 8-Track Mixer & MIDI Channel Routing
sidebar_position: 2
---

# 8-Track Mixer & MIDI Channel Routing

Open the **Mixer & Song** tab to configure all 8 tracks side by side.

![SynthCtrl 8-Track Mixer and Song Mode Arranger](/img/screenshots/ui-mixer-song.png)

## Per-Track Channel Strip Controls

Each of the 8 channel strips gives immediate access to:
- **MIDI Channel (`Ch 1`–`Ch 16`)**: Defaults to 1-to-1 mapping (`Track 1 → Ch 1` through `Track 8 → Ch 8`), and can be freely reassigned (for example, pointing Track 4 to `Ch 10` for GM drums or routing multiple tracks to the same channel for layered sequencing).
- **Track Step Length (`4`–`64` steps)**: Configure independent polymetric lengths per track.
- **Per-Track Swing (`50%`–`75%`)**: Add groove independently to drums vs. straight synth arpeggios.
- **Mute (`M`) & Solo (`S`)**: Instant performance mutes synced directly to ESP32-P4 via `SC_MSG_MUTE_SOLO`.
- **View Toggle (`KEYS` / `8×8`)**: Quickly toggle each track's default editor between Piano Roll and 8×8 Pad Matrix.
