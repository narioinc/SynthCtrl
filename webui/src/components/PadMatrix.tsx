import { useEffect, useRef, useState } from 'preact/hooks';
import { PlayheadClock } from '../state/clock';
import { MidiPresetSlot } from '../state/presets';
import { NOTE_NAMES, NoteEvent, SCALES, TrackState, nextUid } from '../state/store';

interface PadMatrixProps {
  track: TrackState;
  preset: MidiPresetSlot;
  playheadClock: PlayheadClock;
  playing: boolean;
  scaleRoot: number;
  scaleName: string;
  onUpdateNotes: (notes: NoteEvent[]) => void;
  onLiveNote: (pitch: number, vel: number, on: boolean, chOverride?: number) => void;
  onEuclidean: (pitch: number, steps: number, pulses: number, rot: number) => void;
}

type PadMode = 'drums' | 'step' | 'isomorphic' | 'scenes';

export function PadMatrix({
  track,
  preset,
  playheadClock,
  playing,
  scaleRoot,
  scaleName,
  onUpdateNotes,
  onLiveNote,
  onEuclidean,
}: PadMatrixProps) {
  const [padMode, setPadMode] = useState<PadMode>('drums');
  const [selectedPad, setSelectedPad] = useState(0);
  const [eucPulses, setEucPulses] = useState(5);
  const [eucRot, setEucRot] = useState(0);
  const stepBtnRefs = useRef<(HTMLButtonElement | null)[]>([]);
  const stepBarRef = useRef<HTMLDivElement | null>(null);
  const padBtnRefs = useRef<(HTMLButtonElement | null)[]>([]);
  const padTimersRef = useRef<Record<number, number>>({});

  const scaleIntervals = SCALES[scaleName] ?? SCALES.Major;

  /* Direct DOM class toggle for instant 0ms pad flash (zero 64-pad Preact re-renders) */
  const flashPad = (idx: number) => {
    const el = padBtnRefs.current[idx];
    if (!el) return;
    el.classList.add('lit');
    if (padTimersRef.current[idx]) window.clearTimeout(padTimersRef.current[idx]);
    padTimersRef.current[idx] = window.setTimeout(() => {
      el.classList.remove('lit');
      delete padTimersRef.current[idx];
    }, 110);
  };

  /* Dedicated 60/120 Hz rAF playhead for Drum Step + Euclidean row (zero Preact re-renders) */
  useEffect(() => {
    const clearAll = () => {
      for (const btn of stepBtnRefs.current) {
        if (btn) btn.classList.remove('playhead');
      }
      if (stepBarRef.current) stepBarRef.current.style.opacity = '0';
    };
    if (!playing || padMode !== 'step') {
      clearAll();
      return;
    }
    const visSteps = Math.min(16, Math.max(1, track.lengthSteps));
    const loopTicks = Math.max(1, track.lengthSteps) * 120;
    let lastActive = -1;
    let rafId = 0;

    if (stepBarRef.current) stepBarRef.current.style.opacity = '1';

    const frame = () => {
      const ticks = playheadClock.nowTick();
      const posTicks = ((ticks % loopTicks) + loopTicks) % loopTicks;
      const fracStep = posTicks / 120;
      const activeIdx = Math.floor(fracStep);

      if (activeIdx !== lastActive) {
        if (lastActive >= 0 && lastActive < visSteps) {
          stepBtnRefs.current[lastActive]?.classList.remove('playhead');
        }
        if (activeIdx >= 0 && activeIdx < visSteps) {
          stepBtnRefs.current[activeIdx]?.classList.add('playhead');
        }
        lastActive = activeIdx;
      }

      const bar = stepBarRef.current;
      if (bar) {
        const pct = ((fracStep % visSteps) / visSteps) * 100;
        bar.style.transform = `translate3d(${pct.toFixed(2)}%, 0, 0)`;
      }
      rafId = window.requestAnimationFrame(frame);
    };

    rafId = window.requestAnimationFrame(frame);
    return () => {
      window.cancelAnimationFrame(rafId);
      clearAll();
    };
  }, [playing, padMode, track.lengthSteps, playheadClock]);

  const triggerPad = (idx: number, ev?: PointerEvent) => {
    if (ev) ev.preventDefault();

    // Touch Y-position velocity sensitivity (top = 127, bottom = 45)
    let vel = 110;
    if (ev && ev.currentTarget instanceof HTMLElement) {
      const r = ev.currentTarget.getBoundingClientRect();
      const relY = Math.max(0, Math.min(1, 1 - (ev.clientY - r.top) / Math.max(1, r.height)));
      vel = Math.round(45 + relY * 82);
    }

    // Fire MIDI note FIRST before any DOM/state work for lowest latency
    if (padMode === 'isomorphic') {
      const row = 7 - Math.floor(idx / 8);
      const col = idx % 8;
      const degree = row * 3 + col;
      const oct = Math.floor(degree / scaleIntervals.length);
      const semi = scaleIntervals[degree % scaleIntervals.length];
      const pitch = Math.min(127, 36 + scaleRoot + oct * 12 + semi);
      onLiveNote(pitch, vel, true);
      window.setTimeout(() => onLiveNote(pitch, 0, false), 220);
    } else {
      const pad = preset.pads[idx];
      if (pad) {
        const ch = pad.channel >= 0 ? pad.channel : undefined;
        onLiveNote(pad.note, vel, true, ch);
        window.setTimeout(() => onLiveNote(pad.note, 0, false, ch), 140);
      }
    }

    flashPad(idx);
    if (idx !== selectedPad) {
      setSelectedPad(idx);
    }
  };

  const activePadDef = preset.pads[selectedPad] ?? preset.pads[0];

  const toggleDrumStep = (step: number) => {
    const pitch = activePadDef.note;
    const existing = track.notes.find((n) => n.pitch === pitch && Math.floor(n.startStep) === step);
    if (existing) {
      onUpdateNotes(track.notes.filter((n) => n.id !== existing.id));
    } else {
      onUpdateNotes([
        ...track.notes,
        {
          id: nextUid(),
          startStep: step,
          lengthSteps: 1,
          pitch,
          velocity: 112,
          probability: 100,
          ratchet: 1,
          microOffset: 0,
          condition: 'ALWAYS',
        },
      ]);
    }
  };

  return (
    <div class="panel">
      <div class="toolbar">
        <span class="pill">8×8 PAD MATRIX (64 PADS)</span>
        <button class={`btn ${padMode === 'drums' ? 'active' : ''}`} onClick={() => setPadMode('drums')}>Drum / Sample Pads</button>
        <button class={`btn ${padMode === 'step' ? 'active' : ''}`} onClick={() => setPadMode('step')}>Drum Step + Euclidean</button>
        <button class={`btn ${padMode === 'isomorphic' ? 'active' : ''}`} onClick={() => setPadMode('isomorphic')}>Isomorphic Scale</button>
        <button class={`btn ${padMode === 'scenes' ? 'active' : ''}`} onClick={() => setPadMode('scenes')}>Scene Launcher</button>
      </div>

      {padMode === 'step' && (
        <div style="margin-bottom:14px;padding:10px;border-radius:8px;background:var(--panel-inset);border:1px solid var(--border)">
          <div class="toolbar">
            <span class="pill" style="color:var(--cyan)">
              PAD {selectedPad + 1}: {activePadDef.label} (Note {activePadDef.note})
            </span>
            <label style="font-size:12px">
              Pulses:
              <input class="input" type="number" min={1} max={track.lengthSteps} value={eucPulses} style="width:54px;margin-left:4px" onInput={(e) => setEucPulses(Number((e.target as HTMLInputElement).value))} />
            </label>
            <label style="font-size:12px">
              Rot:
              <input class="input" type="number" min={0} max={track.lengthSteps - 1} value={eucRot} style="width:50px;margin-left:4px" onInput={(e) => setEucRot(Number((e.target as HTMLInputElement).value))} />
            </label>
            <button class="btn active" onClick={() => onEuclidean(activePadDef.note, track.lengthSteps, eucPulses, eucRot)}>
              Generate Euclidean E({eucPulses},{track.lengthSteps})
            </button>
          </div>
          <div style="position:relative">
            <div class="step-row">
              {Array.from({ length: Math.min(16, track.lengthSteps) }, (_, s) => {
                const hasHit = track.notes.some((n) => n.pitch === activePadDef.note && Math.floor(n.startStep) === s);
                return (
                  <button
                    key={s}
                    ref={(el) => { stepBtnRefs.current[s] = el; }}
                    class={`step-btn ${hasHit ? 'on' : ''}`}
                    onClick={() => toggleDrumStep(s)}
                  >
                    {s + 1}
                  </button>
                );
              })}
            </div>
            <div class="step-playhead-track">
              <div ref={stepBarRef} class="step-playhead-needle" />
            </div>
          </div>
        </div>
      )}

      <div class="pad-grid-8x8">
        {Array.from({ length: 64 }, (_, idx) => {
          const pad = preset.pads[idx];
          const isSelected = idx === selectedPad;

          if (padMode === 'isomorphic') {
            const row = 7 - Math.floor(idx / 8);
            const col = idx % 8;
            const degree = row * 3 + col;
            const oct = Math.floor(degree / scaleIntervals.length);
            const semi = scaleIntervals[degree % scaleIntervals.length];
            const pitch = Math.min(127, 36 + scaleRoot + oct * 12 + semi);
            const isRoot = (pitch - scaleRoot + 120) % 12 === 0;
            return (
              <button
                key={idx}
                ref={(el) => { padBtnRefs.current[idx] = el; }}
                class="pad-cell"
                style={{
                  background: isRoot ? '#164e63' : '#152036',
                  borderColor: isRoot ? '#22d3ee' : 'rgba(148,163,184,0.2)',
                }}
                onPointerDown={(e) => triggerPad(idx, e)}
              >
                <span style="font-size:11px;font-weight:700">{NOTE_NAMES[pitch % 12]}{Math.floor(pitch / 12) - 1}</span>
                <span style="font-size:9px;color:var(--muted)">{isRoot ? 'ROOT' : ''}</span>
              </button>
            );
          }

          if (padMode === 'scenes') {
            const row = Math.floor(idx / 8);
            const col = idx % 8;
            return (
              <button
                key={idx}
                ref={(el) => { padBtnRefs.current[idx] = el; }}
                class="pad-cell"
                style={{ borderColor: col === track.id ? '#22d3ee' : 'rgba(148,163,184,0.18)' }}
                onPointerDown={() => flashPad(idx)}
              >
                <span style="font-size:10px;font-weight:700">S{row + 1}·T{col + 1}</span>
                <span style="font-size:9px;color:var(--muted)">P0{row + 1}</span>
              </button>
            );
          }

          return (
            <button
              key={idx}
              ref={(el) => { padBtnRefs.current[idx] = el; }}
              class="pad-cell"
              style={{
                borderColor: isSelected ? 'var(--cyan)' : `${pad.color}66`,
                background: isSelected ? `${pad.color}33` : 'var(--pad-bg)',
              }}
              onPointerDown={(e) => triggerPad(idx, e)}
            >
              <span style={{ fontSize: '10px', fontWeight: 700, color: pad.color }}>{pad.label}</span>
              <span style="font-size:9px;color:var(--muted);font-family:ui-monospace,monospace">N{pad.note}</span>
            </button>
          );
        })}
      </div>
    </div>
  );
}
