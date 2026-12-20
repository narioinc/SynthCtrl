import { useEffect, useRef, useState } from 'preact/hooks';
import { PlayheadClock } from '../state/clock';
import { CcLaneState, NOTE_NAMES, NoteEvent, SCALES, TrackState, nextUid } from '../state/store';

interface PianoRollProps {
  track: TrackState;
  allTracks: TrackState[];
  playheadClock: PlayheadClock;
  playing: boolean;
  theme?: 'dark' | 'light';
  scaleRoot: number;
  scaleName: string;
  onUpdateNotes: (notes: NoteEvent[]) => void;
  onUpdateCcLanes: (lanes: CcLaneState[], changed?: { laneIdx: number; stepIdx: number; val: number }) => void;
  onDoubleLength: () => void;
  onLiveNote: (pitch: number, vel: number, on: boolean) => void;
  presetCcs?: { label: string; ccNum: number }[];
}

const KEY_W = 52;
const ROW_H = 18;
const STEP_W = 36;
const MIN_PITCH = 36; // C2
const MAX_PITCH = 84; // C6
const NUM_ROWS = MAX_PITCH - MIN_PITCH + 1;

const CHORD_INTERVALS: Record<string, number[]> = {
  Single: [0],
  Major: [0, 4, 7],
  Minor: [0, 3, 7],
  Maj7: [0, 4, 7, 11],
  Min7: [0, 3, 7, 10],
  Sus4: [0, 5, 7],
};

export function PianoRoll({
  track,
  allTracks,
  playheadClock,
  playing,
  theme = 'dark',
  scaleRoot,
  scaleName,
  onUpdateNotes,
  onUpdateCcLanes,
  onDoubleLength,
  onLiveNote,
  presetCcs = [],
}: PianoRollProps) {
  const canvasRef = useRef<HTMLCanvasElement | null>(null);
  const playheadRef = useRef<HTMLDivElement | null>(null);
  const velPlayheadRef = useRef<HTMLDivElement | null>(null);
  const ccPlayheadRefs = useRef<(HTMLDivElement | null)[]>([]);
  const [gateSteps, setGateSteps] = useState(1);
  const [chordMode, setChordMode] = useState<string>('Single');
  const [showGhosts, setShowGhosts] = useState(true);
  const [showVelLane, setShowVelLane] = useState(false);
  const [showCcLane, setShowCcLane] = useState(true);
  const [selectedId, setSelectedId] = useState<string | null>(null);
  const paintingCcRef = useRef<number | null>(null);
  const paintingVelRef = useRef(false);

  const scaleSet = new Set(SCALES[scaleName] ?? SCALES.Chromatic);
  const totalWidth = KEY_W + track.lengthSteps * STEP_W;
  const totalHeight = NUM_ROWS * ROW_H;

  useEffect(() => {
    const canvas = canvasRef.current;
    if (!canvas) return;
    const dpr = window.devicePixelRatio || 1;
    canvas.width = totalWidth * dpr;
    canvas.height = totalHeight * dpr;
    const ctx = canvas.getContext('2d');
    if (!ctx) return;

    ctx.scale(dpr, dpr);
    ctx.clearRect(0, 0, totalWidth, totalHeight);
    const isLight = theme === 'light';

    // 1. Background pitch rows + piano keyboard strip
    for (let r = 0; r < NUM_ROWS; r++) {
      const pitch = MAX_PITCH - r;
      const y = r * ROW_H;
      const pc = pitch % 12;
      const isBlack = [1, 3, 6, 8, 10].includes(pc);
      const inScale = scaleSet.has((pitch - scaleRoot + 120) % 12);

      // Grid row background
      ctx.fillStyle = isLight
        ? (isBlack ? '#e2e8f0' : inScale ? '#ffffff' : '#f1f5f9')
        : (isBlack ? '#090f1d' : inScale ? '#0f192d' : '#0b1222');
      ctx.fillRect(KEY_W, y, totalWidth - KEY_W, ROW_H);

      // Row divider
      ctx.strokeStyle = isLight
        ? (pc === 0 ? '#94a3b8' : '#cbd5e1')
        : (pc === 0 ? '#334155' : '#182235');
      ctx.beginPath();
      ctx.moveTo(KEY_W, y + ROW_H);
      ctx.lineTo(totalWidth, y + ROW_H);
      ctx.stroke();

      // Piano key
      ctx.fillStyle = isBlack ? '#1e293b' : (isLight ? '#f8fafc' : '#cbd5e1');
      ctx.fillRect(0, y, KEY_W - 2, ROW_H - 1);
      if (pc === 0 || pc === scaleRoot) {
        ctx.fillStyle = isBlack ? '#e2e8f0' : '#0f172a';
        ctx.font = 'bold 10px ui-monospace, monospace';
        const oct = Math.floor(pitch / 12) - 1;
        ctx.fillText(`${NOTE_NAMES[pc]}${oct}`, 6, y + 13);
      }
    }

    // 2. Vertical step grid lines
    for (let s = 0; s <= track.lengthSteps; s++) {
      const x = KEY_W + s * STEP_W;
      ctx.strokeStyle = isLight
        ? (s % 4 === 0 ? '#94a3b8' : '#cbd5e1')
        : (s % 4 === 0 ? '#334155' : '#182235');
      ctx.lineWidth = s % 4 === 0 ? 1.2 : 1;
      ctx.beginPath();
      ctx.moveTo(x, 0);
      ctx.lineTo(x, totalHeight);
      ctx.stroke();
    }

    // 3. Ghost notes from other tracks
    if (showGhosts) {
      ctx.fillStyle = isLight ? 'rgba(71, 85, 105, 0.22)' : 'rgba(148, 163, 184, 0.16)';
      for (const other of allTracks) {
        if (other.id === track.id) continue;
        for (const n of other.notes) {
          if (n.pitch < MIN_PITCH || n.pitch > MAX_PITCH) continue;
          const x = KEY_W + n.startStep * STEP_W + 1;
          const y = (MAX_PITCH - n.pitch) * ROW_H + 2;
          ctx.fillRect(x, y, Math.max(8, n.lengthSteps * STEP_W - 2), ROW_H - 4);
        }
      }
    }

    // 4. Active track notes
    for (const n of track.notes) {
      if (n.pitch < MIN_PITCH || n.pitch > MAX_PITCH) continue;
      const x = KEY_W + n.startStep * STEP_W + 1;
      const y = (MAX_PITCH - n.pitch) * ROW_H + 1;
      const w = Math.max(10, n.lengthSteps * STEP_W - 2);
      const h = ROW_H - 2;

      const isSel = n.id === selectedId;
      ctx.fillStyle = isSel ? '#f59e0b' : n.ratchet > 1 ? '#ec4899' : '#22d3ee';
      ctx.fillRect(x, y, w, h);

      // Velocity bar indicator inside note
      ctx.fillStyle = 'rgba(0,0,0,0.3)';
      ctx.fillRect(x, y + h - 3, w * (1 - n.velocity / 127), 3);

      if (w >= 26) {
        ctx.fillStyle = '#05131c';
        ctx.font = 'bold 9px ui-monospace, monospace';
        const label = n.ratchet > 1 ? `${NOTE_NAMES[n.pitch % 12]}×${n.ratchet}` : NOTE_NAMES[n.pitch % 12];
        ctx.fillText(label, x + 4, y + 12);
      }
    }
  }, [track, allTracks, scaleRoot, scaleName, showGhosts, selectedId, totalWidth, totalHeight, theme]);

  /* Dedicated 60/120 Hz GPU-composited playhead animation (zero canvas redraws, zero React re-renders) */
  useEffect(() => {
    const el = playheadRef.current;
    const hideAll = () => {
      if (el) el.style.display = 'none';
      if (velPlayheadRef.current) velPlayheadRef.current.style.display = 'none';
      for (const c of ccPlayheadRefs.current) {
        if (c) c.style.display = 'none';
      }
    };
    if (!playing) {
      hideAll();
      return;
    }
    if (el) el.style.display = 'block';
    if (velPlayheadRef.current) velPlayheadRef.current.style.display = 'block';
    for (const c of ccPlayheadRefs.current) {
      if (c) c.style.display = 'block';
    }
    const loopTicks = Math.max(1, track.lengthSteps) * 120;
    let rafId = 0;
    const frame = () => {
      const ticks = playheadClock.nowTick();
      const posTicks = ((ticks % loopTicks) + loopTicks) % loopTicks;
      const frac = posTicks / loopTicks;
      if (el) {
        const px = KEY_W + (posTicks / 120) * STEP_W;
        el.style.transform = `translate3d(${px.toFixed(2)}px, 0, 0)`;
      }
      const lanePct = (frac * 100).toFixed(2);
      if (velPlayheadRef.current) {
        velPlayheadRef.current.style.transform = `translate3d(${lanePct}%, 0, 0)`;
      }
      for (const c of ccPlayheadRefs.current) {
        if (c) c.style.transform = `translate3d(${lanePct}%, 0, 0)`;
      }
      rafId = window.requestAnimationFrame(frame);
    };
    rafId = window.requestAnimationFrame(frame);
    return () => {
      window.cancelAnimationFrame(rafId);
      hideAll();
    };
  }, [playing, track.lengthSteps, playheadClock, showVelLane, showCcLane, track.ccLanes.length]);

  const handleCanvasClick = (ev: MouseEvent) => {
    const canvas = canvasRef.current;
    if (!canvas) return;
    const rect = canvas.getBoundingClientRect();
    const x = ev.clientX - rect.left;
    const y = ev.clientY - rect.top;
    const row = Math.floor(y / ROW_H);
    const pitch = MAX_PITCH - row;
    if (pitch < MIN_PITCH || pitch > MAX_PITCH) return;

    // Clicked keyboard strip -> audition live MIDI note
    if (x < KEY_W) {
      onLiveNote(pitch, 108, true);
      window.setTimeout(() => onLiveNote(pitch, 0, false), 220);
      return;
    }

    const step = Math.floor((x - KEY_W) / STEP_W);
    if (step < 0 || step >= track.lengthSteps) return;

    // Hit-test existing note
    const hit = track.notes.find(
      (n) => n.pitch === pitch && step >= n.startStep && step < n.startStep + n.lengthSteps
    );
    if (hit) {
      if (ev.shiftKey) {
        setSelectedId(hit.id);
      } else {
        onUpdateNotes(track.notes.filter((n) => n.id !== hit.id));
        if (selectedId === hit.id) setSelectedId(null);
      }
      return;
    }

    // Add single note or chord
    const intervals = CHORD_INTERVALS[chordMode] ?? [0];
    const added: NoteEvent[] = [];
    for (const semi of intervals) {
      const p = pitch + semi;
      if (p > 127) continue;
      added.push({
        id: nextUid(),
        startStep: step,
        lengthSteps: gateSteps,
        pitch: p,
        velocity: 105,
        probability: 100,
        ratchet: 1,
        microOffset: 0,
        condition: 'ALWAYS',
      });
      onLiveNote(p, 105, true);
      window.setTimeout(() => onLiveNote(p, 0, false), 180);
    }
    if (added.length > 0) {
      setSelectedId(added[0].id);
      onUpdateNotes([...track.notes, ...added]);
    }
  };

  const selectedNote = track.notes.find((n) => n.id === selectedId) ?? null;

  const patchSelected = (patch: Partial<NoteEvent>) => {
    if (!selectedNote) return;
    onUpdateNotes(track.notes.map((n) => (n.id === selectedNote.id ? { ...n, ...patch } : n)));
  };

  const transposeAll = (delta: number) => {
    onUpdateNotes(
      track.notes.map((n) => ({ ...n, pitch: Math.max(0, Math.min(127, n.pitch + delta)) }))
    );
  };

  const getScalePitches = (minP = 48, maxP = 76): number[] => {
    const out: number[] = [];
    for (let p = minP; p <= maxP; p++) {
      if (scaleSet.has((p - scaleRoot + 120) % 12)) out.push(p);
    }
    return out.length > 0 ? out : [60];
  };

  const randomizeInScale = () => {
    const pool = getScalePitches(48, 72);
    const out: NoteEvent[] = [];
    for (let s = 0; s < track.lengthSteps; s++) {
      const chance = s % 4 === 0 ? 0.65 : 0.32;
      if (Math.random() < chance) {
        const pitch = pool[Math.floor(Math.random() * pool.length)];
        out.push({
          id: nextUid(),
          startStep: s,
          lengthSteps: s % 4 === 0 && Math.random() < 0.4 ? 2 : 1,
          pitch,
          velocity: 78 + Math.floor(Math.random() * 44),
          probability: 100,
          ratchet: 1,
          microOffset: 0,
          condition: 'ALWAYS',
        });
      }
    }
    onUpdateNotes(out);
  };

  const mutatePattern = () => {
    if (track.notes.length === 0) {
      randomizeInScale();
      return;
    }
    const pool = getScalePitches(36, 84);
    const next = track.notes.map((n) => {
      if (Math.random() > 0.3) return n;
      const roll = Math.random();
      if (roll < 0.45) {
        let bestIdx = 0;
        let bestDist = 999;
        pool.forEach((p, i) => {
          const d = Math.abs(p - n.pitch);
          if (d < bestDist) { bestDist = d; bestIdx = i; }
        });
        const delta = Math.random() < 0.5 ? -1 : 1;
        const ni = Math.max(0, Math.min(pool.length - 1, bestIdx + delta));
        return { ...n, pitch: pool[ni] };
      } else if (roll < 0.75) {
        const shift = Math.random() < 0.5 ? -1 : 1;
        return { ...n, startStep: (n.startStep + shift + track.lengthSteps) % track.lengthSteps };
      } else {
        const dv = Math.round((Math.random() - 0.5) * 36);
        return { ...n, velocity: Math.max(24, Math.min(127, n.velocity + dv)) };
      }
    });
    onUpdateNotes(next);
  };

  const setStepVelocity = (step: number, ev: PointerEvent) => {
    const r = (ev.currentTarget as HTMLElement).getBoundingClientRect();
    const rel = Math.max(0, Math.min(1, 1 - (ev.clientY - r.top) / Math.max(1, r.height)));
    const vel = Math.max(1, Math.min(127, Math.round(rel * 127)));
    const has = track.notes.some((n) => Math.floor(n.startStep) === step);
    if (!has) return;
    onUpdateNotes(track.notes.map((n) => (Math.floor(n.startStep) === step ? { ...n, velocity: vel } : n)));
  };

  const LANE_COLORS = ['var(--cyan)', 'var(--violet)', 'var(--pink)', 'var(--green)'];
  const DEFAULT_LANE_CCS = [74, 71, 1, 16];

  const setStepCc = (laneIdx: number, step: number, ev: PointerEvent) => {
    const lane = track.ccLanes[laneIdx];
    if (!lane) return;
    const r = (ev.currentTarget as HTMLElement).getBoundingClientRect();
    const rel = Math.max(0, Math.min(1, 1 - (ev.clientY - r.top) / Math.max(1, r.height)));
    const nv = Math.round(rel * 127);
    const len = Math.max(1, Math.min(64, track.lengthSteps));
    const steps = [...lane.steps];
    while (steps.length < len) steps.push(null);
    steps[step] = nv;
    const nextLanes = track.ccLanes.map((l, i) => (i === laneIdx ? { ...l, steps } : l));
    onUpdateCcLanes(nextLanes, { laneIdx, stepIdx: step, val: nv });
  };

  return (
    <div class="panel">
      <div class="toolbar">
        <span class="pill">PIANO ROLL · CH {track.midiChannel + 1}</span>
        <label style="font-size:12px;color:var(--muted)">
          Gate:
          <select class="select" style="margin-left:4px" value={gateSteps} onChange={(e) => setGateSteps(Number((e.target as HTMLSelectElement).value))}>
            <option value={0.5}>1/32</option>
            <option value={1}>1/16</option>
            <option value={2}>1/8</option>
            <option value={4}>1/4</option>
            <option value={8}>1/2</option>
          </select>
        </label>
        <label style="font-size:12px;color:var(--muted)">
          Stamp:
          <select class="select" style="margin-left:4px" value={chordMode} onChange={(e) => setChordMode((e.target as HTMLSelectElement).value)}>
            {Object.keys(CHORD_INTERVALS).map((k) => (
              <option key={k} value={k}>{k}</option>
            ))}
          </select>
        </label>
        <button class={`btn ${showGhosts ? 'active' : ''}`} onClick={() => setShowGhosts(!showGhosts)}>
          Ghost Notes
        </button>
        <button class={`btn ${showVelLane ? 'active' : ''}`} onClick={() => setShowVelLane(!showVelLane)}>
          Vel Lane
        </button>
        <button class={`btn ${showCcLane ? 'active' : ''}`} onClick={() => setShowCcLane(!showCcLane)}>
          CC Lanes ({track.ccLanes.length})
        </button>
        <button class="btn" title="Generate random melody in active scale" onClick={randomizeInScale}>
          Rnd Scale
        </button>
        <button class="btn" title="Subtly mutate pitch, timing, and velocity" onClick={mutatePattern}>
          Mutate
        </button>
        <button class="btn" title="Shift pattern left 1 step" onClick={() => onUpdateNotes(track.notes.map((n) => ({ ...n, startStep: (n.startStep - 1 + track.lengthSteps) % track.lengthSteps })))}>
          &lt;&lt;
        </button>
        <button class="btn" title="Shift pattern right 1 step" onClick={() => onUpdateNotes(track.notes.map((n) => ({ ...n, startStep: (n.startStep + 1) % track.lengthSteps })))}>
          &gt;&gt;
        </button>
        <button class="btn" title="Double pattern length" onClick={onDoubleLength}>×2</button>
        <button class="btn" onClick={() => transposeAll(12)}>+Oct</button>
        <button class="btn" onClick={() => transposeAll(-12)}>-Oct</button>
        <button class="btn" onClick={() => onUpdateNotes([])}>Clear</button>
        <span style="font-size:11px;color:var(--muted);margin-left:auto">
          Click to add/remove · Shift+Click to inspect note
        </span>
      </div>

      <div class="piano-canvas-wrap" style="max-height:420px;overflow-y:auto">
        <div style={{ position: 'relative', overflow: 'hidden', width: `${totalWidth}px`, height: `${totalHeight}px`, contain: 'layout paint' }}>
          <canvas
            ref={canvasRef}
            style={{ width: `${totalWidth}px`, height: `${totalHeight}px`, display: 'block', cursor: 'crosshair' }}
            onClick={handleCanvasClick}
          />
          <div
            ref={playheadRef}
            style={{
              position: 'absolute',
              top: 0,
              left: 0,
              width: '2px',
              height: `${totalHeight}px`,
              background: '#f59e0b',
              boxShadow: '0 0 8px rgba(245, 158, 11, 0.75)',
              pointerEvents: 'none',
              willChange: 'transform',
              transform: `translate3d(${KEY_W}px, 0, 0)`,
              display: 'none',
            }}
          />
        </div>
      </div>

      {showVelLane && (
        <div
          style="margin-top:10px;padding:10px;border-radius:8px;background:var(--panel-inset);border:1px solid var(--border)"
          onPointerUp={() => { paintingVelRef.current = false; }}
          onPointerLeave={() => { paintingVelRef.current = false; }}
        >
          <div class="toolbar" style="margin-bottom:6px">
            <span class="pill" style="color:var(--amber)">VELOCITY LANE ({track.lengthSteps} STEPS · DRAG TO EDIT)</span>
          </div>
          <div style="overflow-x:auto">
            <div style={{ position: 'relative', overflow: 'hidden', contain: 'layout paint', display: 'flex', gap: '3px', height: '56px', alignItems: 'end', minWidth: `${track.lengthSteps * 20}px` }}>
              {Array.from({ length: track.lengthSteps }, (_, s) => {
                const notesHere = track.notes.filter((n) => Math.floor(n.startStep) === s);
                const maxV = notesHere.length > 0 ? Math.max(...notesHere.map((n) => n.velocity)) : null;
                const pct = maxV !== null ? Math.max(6, Math.round((maxV / 127) * 100)) : 0;
                return (
                  <div
                    key={s}
                    style="flex:1;min-width:16px;height:100%;background:var(--step-bg);border:1px solid var(--border);border-radius:3px;cursor:ns-resize;display:flex;align-items:flex-end"
                    title={`Step ${s + 1}: ${maxV !== null ? `Vel ${maxV}` : 'no note'}`}
                    onPointerDown={(e) => { paintingVelRef.current = true; setStepVelocity(s, e); }}
                    onPointerMove={(e) => { if (paintingVelRef.current) setStepVelocity(s, e); }}
                  >
                    {maxV !== null && (
                      <div style={{ width: '100%', height: `${pct}%`, background: 'var(--amber)', borderRadius: '2px' }} />
                    )}
                  </div>
                );
              })}
              <div
                ref={velPlayheadRef}
                style="position:absolute;top:0;left:0;width:100%;height:100%;pointer-events:none;will-change:transform;display:none"
              >
                <div style="width:2px;height:100%;background:#f59e0b;box-shadow:0 0 6px rgba(245,158,11,0.8)" />
              </div>
            </div>
          </div>
        </div>
      )}

      {showCcLane && (
        <div
          style="margin-top:10px;display:flex;flex-direction:column;gap:8px"
          onPointerUp={() => { paintingCcRef.current = null; }}
          onPointerLeave={() => { paintingCcRef.current = null; }}
        >
          {track.ccLanes.map((lane, laneIdx) => {
            const color = LANE_COLORS[laneIdx % LANE_COLORS.length];
            return (
              <div key={laneIdx} style="padding:10px;border-radius:8px;background:var(--panel-inset);border:1px solid var(--border)">
                <div class="toolbar" style="margin-bottom:8px">
                  <span class="pill" style={{ color }}>
                    CC LANE {laneIdx + 1} ({track.lengthSteps} STEPS)
                  </span>
                  {presetCcs.length > 0 && (
                    <select
                      class="select"
                      value={lane.ccNum}
                      onChange={(e) => {
                        const ccNum = Number((e.target as HTMLSelectElement).value) & 0x7f;
                        onUpdateCcLanes(track.ccLanes.map((l, i) => (i === laneIdx ? { ...l, ccNum } : l)));
                      }}
                    >
                      {presetCcs.map((c, i) => (
                        <option key={`${c.ccNum}-${i}`} value={c.ccNum}>CC {c.ccNum} · {c.label}</option>
                      ))}
                    </select>
                  )}
                  <label style="font-size:12px">
                    CC#
                    <input
                      class="input"
                      type="number"
                      min={0}
                      max={127}
                      value={lane.ccNum}
                      style="width:54px;margin-left:4px"
                      onInput={(e) => {
                        const ccNum = Number((e.target as HTMLInputElement).value) & 0x7f;
                        onUpdateCcLanes(track.ccLanes.map((l, i) => (i === laneIdx ? { ...l, ccNum } : l)));
                      }}
                    />
                  </label>
                  <button
                    class={`btn ${lane.interpolate ? 'active' : ''}`}
                    onClick={() =>
                      onUpdateCcLanes(track.ccLanes.map((l, i) => (i === laneIdx ? { ...l, interpolate: !l.interpolate } : l)))
                    }
                  >
                    {lane.interpolate ? 'Smooth Ramp' : 'Stepped P-Lock'}
                  </button>
                  <button
                    class="btn"
                    onClick={() =>
                      onUpdateCcLanes(
                        track.ccLanes.map((l, i) =>
                          i === laneIdx ? { ...l, steps: Array.from({ length: track.lengthSteps }, () => null) } : l
                        )
                      )
                    }
                  >
                    Clear
                  </button>
                  {track.ccLanes.length > 1 && (
                    <button
                      class="btn"
                      style="margin-left:auto"
                      title="Remove this CC lane"
                      onClick={() => onUpdateCcLanes(track.ccLanes.filter((_, i) => i !== laneIdx))}
                    >
                      ×
                    </button>
                  )}
                </div>
                <div style="overflow-x:auto">
                  <div style={{ position: 'relative', overflow: 'hidden', contain: 'layout paint', display: 'flex', gap: '3px', height: '58px', alignItems: 'end', minWidth: `${track.lengthSteps * 20}px` }}>
                    {Array.from({ length: track.lengthSteps }, (_, s) => {
                      const v = lane.steps[s] ?? null;
                      const pct = v !== null ? Math.max(4, Math.round((v / 127) * 100)) : 0;
                      return (
                        <div
                          key={s}
                          style="flex:1;min-width:16px;height:100%;background:var(--step-bg);border:1px solid var(--border);border-radius:3px;position:relative;cursor:ns-resize;display:flex;align-items:flex-end"
                          title={`Lane ${laneIdx + 1} · Step ${s + 1}: ${v !== null ? v : 'empty'} (dbl-click to clear)`}
                          onPointerDown={(e) => { paintingCcRef.current = laneIdx; setStepCc(laneIdx, s, e); }}
                          onPointerMove={(e) => { if (paintingCcRef.current === laneIdx) setStepCc(laneIdx, s, e); }}
                          onDblClick={() => {
                            const steps = [...lane.steps];
                            steps[s] = null;
                            onUpdateCcLanes(track.ccLanes.map((l, i) => (i === laneIdx ? { ...l, steps } : l)));
                          }}
                        >
                          {v !== null && (
                            <div style={{ width: '100%', height: `${pct}%`, background: color, borderRadius: '2px' }} />
                          )}
                        </div>
                      );
                    })}
                    <div
                      ref={(el) => { ccPlayheadRefs.current[laneIdx] = el; }}
                      style="position:absolute;top:0;left:0;width:100%;height:100%;pointer-events:none;will-change:transform;display:none"
                    >
                      <div style="width:2px;height:100%;background:#f59e0b;box-shadow:0 0 6px rgba(245,158,11,0.8)" />
                    </div>
                  </div>
                </div>
              </div>
            );
          })}
          {track.ccLanes.length < 4 && (
            <div>
              <button
                class="btn"
                onClick={() => {
                  const nextIdx = track.ccLanes.length;
                  const ccNum = DEFAULT_LANE_CCS[nextIdx] ?? 16;
                  onUpdateCcLanes([
                    ...track.ccLanes,
                    { ccNum, interpolate: nextIdx % 2 === 0, steps: Array.from({ length: track.lengthSteps }, () => null) },
                  ]);
                }}
              >
                + Add CC Lane ({track.ccLanes.length}/4)
              </button>
            </div>
          )}
        </div>
      )}

      {selectedNote && (
        <div class="toolbar" style="margin-top:10px;margin-bottom:0;padding-top:10px;border-top:1px solid var(--border)">
          <span class="pill" style="color:var(--amber)">
            NOTE {NOTE_NAMES[selectedNote.pitch % 12]}{Math.floor(selectedNote.pitch / 12) - 1}
          </span>
          <label style="font-size:12px">
            Vel {selectedNote.velocity}
            <input type="range" min={1} max={127} value={selectedNote.velocity} onInput={(e) => patchSelected({ velocity: Number((e.target as HTMLInputElement).value) })} />
          </label>
          <label style="font-size:12px">
            Prob {selectedNote.probability}%
            <input type="range" min={0} max={100} value={selectedNote.probability} onInput={(e) => patchSelected({ probability: Number((e.target as HTMLInputElement).value) })} />
          </label>
          <label style="font-size:12px">
            Ratchet ×{selectedNote.ratchet}
            <input type="range" min={1} max={8} value={selectedNote.ratchet} onInput={(e) => patchSelected({ ratchet: Number((e.target as HTMLInputElement).value) })} />
          </label>
          <label style="font-size:12px">
            Gate
            <select class="select" style="margin-left:4px" value={selectedNote.lengthSteps} onChange={(e) => patchSelected({ lengthSteps: Number((e.target as HTMLSelectElement).value) })}>
              <option value={0.5}>0.5</option>
              <option value={1}>1</option>
              <option value={2}>2</option>
              <option value={4}>4</option>
              <option value={8}>8</option>
            </select>
          </label>
          <label style="font-size:12px">
            Micro {selectedNote.microOffset > 0 ? `+${selectedNote.microOffset}` : selectedNote.microOffset}t
            <input type="range" min={-60} max={60} value={selectedNote.microOffset} onInput={(e) => patchSelected({ microOffset: Number((e.target as HTMLInputElement).value) })} />
          </label>
          <label style="font-size:12px">
            Cond
            <select class="select" style="margin-left:4px" value={selectedNote.condition} onChange={(e) => patchSelected({ condition: (e.target as HTMLSelectElement).value })}>
              {['ALWAYS', '1:2', '2:2', '1:4', '2:4', '3:4', '4:4', 'FIRST', 'FILL', '!FILL'].map((c) => (
                <option key={c} value={c}>{c}</option>
              ))}
            </select>
          </label>
        </div>
      )}
    </div>
  );
}
