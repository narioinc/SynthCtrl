/**
 * Phase-locked 480-PPQN playhead clock for silky 60/120 Hz GPU animation.
 *
 * The ESP32-P4 is the authoritative master clock (streaming PLAYHEAD_TICK at
 * ~30 Hz over SDIO -> WebSocket). Wi-Fi packet arrival naturally jitters by
 * 10–40 ms; this tiny PLL absorbs that jitter while keeping the visual playhead
 * locked to the P4 hardware clock without triggering React/Preact re-renders.
 */
export class PlayheadClock {
  tick = 0;
  syncTimeMs = 0;
  bpm = 120;
  playing = false;

  /** Current interpolated 480-PPQN tick at `nowMs` (defaults to performance.now()). */
  nowTick(nowMs: number = performance.now()): number {
    if (!this.playing) return this.tick;
    const elapsedMs = Math.max(0, nowMs - this.syncTimeMs);
    const ticksPerMs = (this.bpm * 480) / 60000;
    return this.tick + elapsedMs * ticksPerMs;
  }

  /**
   * Anchor or gently phase-lock to an incoming hardware tick from ESP32-P4.
   * - Snaps immediately on start/stop, BPM jump, or seek/loop jump (> 1 step).
   * - Gently nudges (25% PLL gain) during steady playback to eliminate Wi-Fi jitter.
   */
  sync(hwTick: number, bpm: number, playing: boolean, nowMs: number = performance.now()): void {
    const wasPlaying = this.playing;
    const prevBpm = this.bpm;
    this.bpm = bpm > 0 ? bpm : 120;
    this.playing = playing;

    if (!playing || !wasPlaying || Math.abs(this.bpm - prevBpm) > 0.05) {
      this.tick = hwTick;
      this.syncTimeMs = nowMs;
      return;
    }

    const predicted = this.nowTick(nowMs);
    const err = hwTick - predicted;
    if (Math.abs(err) > 120) {
      // Loop wrap, seek, or reconnect jump -> snap immediately
      this.tick = hwTick;
    } else if (err < 0 && err > -18) {
      // Late Wi-Fi packet slightly behind our monotonic prediction: hold steady so marker never jitters backward
      this.tick = predicted;
    } else {
      // Gentle phase-lock: smoothly absorb Wi-Fi packet arrival jitter while staying locked to P4
      this.tick = predicted + err * 0.15;
    }
    this.syncTimeMs = nowMs;
  }

  /** Update local state immediately on user Play/Stop or BPM change before P4 echoes back. */
  setLocalTransport(playing: boolean, bpm: number, resetTick = false): void {
    const now = performance.now();
    this.tick = resetTick ? 0 : this.nowTick(now);
    this.bpm = bpm > 0 ? bpm : 120;
    this.playing = playing;
    this.syncTimeMs = now;
  }
}
