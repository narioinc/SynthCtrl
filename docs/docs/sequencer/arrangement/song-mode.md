---
id: song-mode
title: Song Mode Pattern Chaining
sidebar_position: 3
---

# Song Mode Arranger

Located directly below the 8-Track Mixer, the **Song Mode Arranger** lets you chain patterns into complete multi-section tracks.

![SynthCtrl Song Mode Arranger](/img/screenshots/ui-mixer-song.png)

## Building an Arrangement

- Click **+ Add Row** to append a new section to the song timeline (up to **64 song rows** supported in the ESP32-P4 engine).
- Set the **Pattern** number (`1`–`8`) and **Repeats** count (`1`–`32` bars) for each row.
- Toggle **Song Mode: ON / OFF** to send the arrangement (`SC_MSG_SONG_CONFIG`) to the ESP32-P4 and begin linear playback.
- Each song row also carries an 8-bit **Mute Mask** so you can drop drums or synth parts in and out across verses, choruses, and breakdowns without duplicating patterns.
- On the ESP32-P4, song advancement triggers cleanly on the exact master bar wrap tick so transitions never drift or drop a beat.

## Live Pattern Queue (`P1–P8`)

For improvised performance, use the **Live Pattern Queue (`P1–P8`)** bar backed by the ESP32-P4's 8-slot PSRAM pattern bank:
- **Click** any pattern (`P1–P8`) to **queue** it — it switches cleanly on the next master bar wrap (indicated by `⏳`).
- **Shift + Click** to switch **immediately**.

## Odd Polyrhythms (`1–64` Steps)

In the **8-Track Mixer** above the arranger, every track's **Steps (1–64)** field accepts any integer from `1` to `64` (including odd lengths like `5`, `7`, `11`, or `13`) so tracks can cycle independently for evolving polyrhythms.

## Project & Patch Snapshots

At the bottom of the **Mixer & Song** tab, **Project & Patch Snapshots** saves and recalls your complete setup (all 8 tracks' notes, CC lanes, LFOs, BPM, active preset slot, and song rows):

- **Save Slot / Load Slot (8 Slots)**: Persists a CRC-16-verified snapshot to **`/sdcard/projects/proj_<slot>.scprj`** on your MicroSD card, or automatically falls back to the ESP32-P4's internal `storage` flash partition when no MicroSD is inserted (copied asynchronously on Core 0 so Core 1 MIDI timing stays tight).
- **Export Project JSON / Import Project JSON**: Download the full 8-pattern project (including presets) as a `.json` file in your browser, or load one back in from any device.
