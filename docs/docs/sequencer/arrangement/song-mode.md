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
- Set the **Pattern** number (`1`–`64`) and **Repeats** count (`1`–`32` bars) for each row.
- Each song row also carries an 8-bit **Mute Mask** so you can drop drums or synth parts in and out across verses, choruses, and breakdowns without duplicating patterns.
- On the ESP32-P4, song advancement triggers cleanly on the exact master bar wrap tick so transitions never drift or drop a beat.
