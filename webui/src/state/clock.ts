/**
 * Monotonic, rate-disciplined 480-PPQN playhead clock (frequency-locked PLL).
 *
 * The ESP32-P4 is the authoritative master clock (~30 Hz PLAYHEAD_TICK frames).
 * Instead of snapping/jumping position on Wi-Fi or USB-MIDI burst jitter (which
 * causes visible backward/forward stutter), we smoothly nudge the local playback
 * rate by up to +/-4% so the playhead glides monotonically at 60/120 Hz while
 * staying tightly phase-locked to the P4 hardware clock.
 */
export class PlayheadClock {
  private renderTick = 0;
  private lastAdvanceMs = 0;
  private hwTick = 0;
  private hwSyncMs = 0;
  private hasHwSync = false;
  bpm = 120;
  playing = false;

  /** Monotonic interpolated 480-PPQN tick using a single consistent timebase. */
  nowTick(): number {
    const now = performance.now();
    if (!this.playing) return this.renderTick;

    const dtMs = Math.max(0, Math.min(100, now - this.lastAdvanceMs));
    this.lastAdvanceMs = now;

    const baseTicksPerMs = (this.bpm * 480) / 60000;
    let rate = 1.0;

    if (this.hasHwSync) {
      // Predict where the P4 hardware clock is right now
      const expectedHw = this.hwTick + Math.max(0, now - this.hwSyncMs) * baseTicksPerMs;
      const err = expectedHw - this.renderTick;

      if (Math.abs(err) > 240) {
        // Large seek / pattern restart / tab-background recovery (> 2 steps) -> snap cleanly
        this.renderTick = expectedHw;
        return this.renderTick;
      }
      // Smooth frequency-locked loop: gently speed up or slow down (+/-4%) — never step backward!
      rate = Math.max(0.96, Math.min(1.04, 1.0 + err * 0.002));
    }

    this.renderTick += dtMs * baseTicksPerMs * rate;
    return this.renderTick;
  }

  /** Record latest authoritative tick from ESP32-P4 without causing a visual jump. */
  sync(hwTick: number, bpm: number, playing: boolean): void {
    const now = performance.now();
    const wasPlaying = this.playing;
    const prevBpm = this.bpm;

    this.bpm = bpm > 0 ? bpm : 120;
    this.playing = playing;
    this.hwTick = hwTick;
    this.hwSyncMs = now;
    this.hasHwSync = true;

    if (!playing || !wasPlaying || Math.abs(this.bpm - prevBpm) > 0.05) {
      this.renderTick = hwTick;
      this.lastAdvanceMs = now;
    }
  }

  /** Update local state immediately on user Play/Stop or BPM change before P4 echoes back. */
  setLocalTransport(playing: boolean, bpm: number, resetTick = false): void {
    const now = performance.now();
    if (resetTick) {
      this.renderTick = 0;
      this.hwTick = 0;
    } else if (this.playing) {
      this.nowTick();
    }
    this.bpm = bpm > 0 ? bpm : 120;
    this.playing = playing;
    this.lastAdvanceMs = now;
    this.hwSyncMs = now;
    if (!playing) this.hasHwSync = false;
  }
}
