import { useEffect, useRef, useState } from 'preact/hooks';
import {
  SC_MSG,
  SynthCtrlTransport,
  previewNoteAudio,
} from './protocol/scProtocol';
import { Fm1SysExSession } from './protocol/fm1Flasher';
import {
  AppState,
  CcLaneState,
  LfoConfig,
  NOTE_NAMES,
  NoteEvent,
  SCALES,
  SongRow,
  TrackState,
  createInitialState,
  nextUid,
} from './state/store';
import { MidiPresetSlot } from './state/presets';
import { PlayheadClock } from './state/clock';
import { PianoRoll } from './components/PianoRoll';
import { PadMatrix } from './components/PadMatrix';
import { SynthPresets } from './components/SynthPresets';
import { MixerSong } from './components/MixerSong';
import { Fm1HubView } from './components/Fm1HubView';
import { FirmwareView } from './components/FirmwareView';

export function App() {
  const [state, setState] = useState<AppState>(() => createInitialState());
  const [fm1Identity, setFm1Identity] = useState<string | null>(null);
  const [sdFiles, setSdFiles] = useState<string[]>([]);
  const [isApMode, setIsApMode] = useState(false);
  const [theme, setTheme] = useState<'dark' | 'light'>(() => {
    try {
      return localStorage.getItem('sc_theme') === 'light' ? 'light' : 'dark';
    } catch {
      return 'dark';
    }
  });

  useEffect(() => {
    document.documentElement.setAttribute('data-theme', theme);
    try { localStorage.setItem('sc_theme', theme); } catch { /* ignore */ }
  }, [theme]);
  const undoStackRef = useRef<NoteEvent[][]>([]);
  const transportRef = useRef<SynthCtrlTransport | null>(null);
  const fm1SessionRef = useRef<Fm1SysExSession | null>(null);
  const prevUsbRef = useRef<boolean>(false);
  const syncedOnConnectRef = useRef<boolean>(false);
  const tapTimesRef = useRef<number[]>([]);
  const clockRef = useRef<PlayheadClock>(new PlayheadClock());

  useEffect(() => {
    const t = new SynthCtrlTransport();
    const fm1 = new Fm1SysExSession(t);
    transportRef.current = t;
    fm1SessionRef.current = fm1;
    t.onConnectionChange = (ok) => {
      setState((s) => ({ ...s, wsConnected: ok }));
      if (!ok) syncedOnConnectRef.current = false;
      if (ok) {
        fm1.probeIdentity(900).then((id) => { if (id) setFm1Identity(id); });
        fetch('/api/wifi/status').then((r) => r.ok ? r.json() : null).then((w) => {
          if (w && w.mode) setIsApMode(w.mode === 'AP');
        }).catch(() => {});
      }
    };
    t.onSysExPacket = (pkts) => fm1.feedUsbMidi(pkts);
    t.onSdList = (files) => setSdFiles(files);
    t.onStatus = (st) => {
      clockRef.current.sync(st.tick, st.bpm, st.playing);
      if (st.usbConnected && !prevUsbRef.current) {
        fm1.probeIdentity(900).then((id) => { if (id) setFm1Identity(id); });
      } else if (!st.usbConnected && prevUsbRef.current) {
        setFm1Identity(null);
      }
      prevUsbRef.current = st.usbConnected;
      setState((s) => {
        const nextPat = st.patternIdx % 8;
        const patChanged = nextPat !== s.activePattern && !!s.patterns[nextPat];
        if (
          !patChanged &&
          s.bpm === st.bpm &&
          s.playing === st.playing &&
          s.recording === st.recording &&
          s.usbConnected === st.usbConnected &&
          s.sdPresent === st.sdPresent
        ) {
          return s; // Zero Preact re-renders during steady playback; rAF + PlayheadClock drives all animations
        }
        let tracks = s.tracks;
        let patterns = s.patterns;
        let activePattern = s.activePattern;
        let queuedPattern = s.queuedPattern;
        if (patChanged) {
          patterns = s.patterns.map((p, i) => (i === s.activePattern ? s.tracks : p));
          tracks = patterns[nextPat];
          activePattern = nextPat;
          if (queuedPattern === nextPat) queuedPattern = null;
        }
        return {
          ...s,
          bpm: st.bpm,
          playing: st.playing,
          recording: st.recording,
          usbConnected: st.usbConnected,
          sdPresent: st.sdPresent,
          activePattern,
          queuedPattern,
          tracks,
          patterns,
        };
      });
    };
    t.connect();
  }, []);

  /* Offline local clock preview when browser is not connected to ESP32-C6 hardware */
  useEffect(() => {
    if (state.wsConnected || !state.playing) return;
    clockRef.current.setLocalTransport(true, state.bpm, false);
    const stepMs = (60000 / state.bpm) / 4;
    let simStep = Math.floor(clockRef.current.nowTick() / 120);
    const timer = window.setInterval(() => {
      simStep = (simStep + 1) % 64;
      if (state.audioPreview) {
        const anySolo = state.tracks.some((tr) => tr.solo);
        for (const tr of state.tracks) {
          const audible = anySolo ? tr.solo : !tr.muted;
          if (!audible) continue;
          const localStep = simStep % tr.lengthSteps;
          for (const n of tr.notes) {
            if (Math.floor(n.startStep) === localStep) {
              previewNoteAudio(n.pitch, n.velocity, tr.viewMode === 'pads');
            }
          }
        }
      }
    }, stepMs);
    return () => window.clearInterval(timer);
  }, [state.wsConnected, state.playing, state.bpm, state.audioPreview, state.tracks]);

  const activeTrack = state.tracks[state.activeTrack];
  const activePreset = state.presets[state.activePresetSlot];

  const syncAllTracksToP4 = () => {
    const t = transportRef.current;
    if (!t || !t.connected) return;
    const bpmBuf = new Uint8Array(2);
    new DataView(bpmBuf.buffer).setUint16(0, Math.round(state.bpm * 10), true);
    t.send(SC_MSG.SET_BPM, bpmBuf);
    for (const tr of state.tracks) {
      if (tr.notes.length > 0) {
        syncTrackConfigToP4(tr);
        syncTrackNotesToP4(tr.id, tr.notes);
      }
    }
    syncedOnConnectRef.current = true;
  };

  const togglePlay = () => {
    const next = !state.playing;
    if (next && !syncedOnConnectRef.current) {
      syncAllTracksToP4();
    }
    clockRef.current.setLocalTransport(next, state.bpm, next);
    transportRef.current?.send(next ? SC_MSG.TRANSPORT_PLAY : SC_MSG.TRANSPORT_STOP);
    setState((s) => ({ ...s, playing: next, currentStep: next ? 0 : s.currentStep }));
  };

  const setBpm = (bpm: number) => {
    const clamped = Math.max(20, Math.min(300, Math.round(bpm * 10) / 10));
    clockRef.current.setLocalTransport(state.playing, clamped, false);
    const buf = new Uint8Array(2);
    new DataView(buf.buffer).setUint16(0, Math.round(clamped * 10), true);
    transportRef.current?.send(SC_MSG.SET_BPM, buf);
    setState((s) => ({ ...s, bpm: clamped }));
  };

  const handleTapTempo = () => {
    const now = performance.now();
    const taps = tapTimesRef.current.filter((t) => now - t < 2000);
    taps.push(now);
    tapTimesRef.current = taps;
    if (taps.length >= 2) {
      const avg = (taps[taps.length - 1] - taps[0]) / (taps.length - 1);
      setBpm(60000 / avg);
    }
  };

  const COND_MAP: Record<string, number> = {
    ALWAYS: 0, '1:2': 1, '2:2': 2, '1:4': 3, '2:4': 4, '3:4': 5, '4:4': 6, FIRST: 7, FILL: 8, '!FILL': 9,
  };

  const syncTrackNotesToP4 = (trackId: number, notes: NoteEvent[]) => {
    const t = transportRef.current;
    if (!t || !t.connected) return;
    t.send(SC_MSG.PATTERN_CLEAR, new Uint8Array([trackId]));
    for (const n of notes) {
      const buf = new Uint8Array(13);
      const dv = new DataView(buf.buffer);
      buf[0] = trackId;
      dv.setUint32(1, Math.max(0, Math.round(n.startStep * 120)), true);
      dv.setUint16(5, Math.max(10, Math.round(n.lengthSteps * 120)), true);
      buf[7] = n.microOffset & 0xff;
      buf[8] = n.pitch & 0x7f;
      buf[9] = Math.max(1, Math.min(127, n.velocity));
      buf[10] = Math.max(0, Math.min(100, n.probability));
      buf[11] = Math.max(1, Math.min(8, n.ratchet));
      buf[12] = COND_MAP[n.condition] ?? 0;
      t.send(SC_MSG.NOTE_UPSERT, buf);
    }
  };

  const syncTrackConfigToP4 = (tr: TrackState) => {
    transportRef.current?.send(
      SC_MSG.TRACK_CONFIG,
      new Uint8Array([tr.id, tr.midiChannel & 0x0f, Math.max(1, Math.min(64, tr.lengthSteps)), tr.swing, 3])
    );
  };

  const patchTrack = (trackId: number, patch: Partial<TrackState>) => {
    setState((s) => {
      const tracks = s.tracks.map((tr) => (tr.id === trackId ? { ...tr, ...patch } : tr));
      const patterns = s.patterns.map((p, i) => (i === s.activePattern ? tracks : p));
      const updated = tracks[trackId];
      if (patch.muted !== undefined || patch.solo !== undefined) {
        transportRef.current?.send(
          SC_MSG.MUTE_SOLO,
          new Uint8Array([trackId, updated.muted ? 1 : 0, updated.solo ? 1 : 0])
        );
      }
      if (patch.midiChannel !== undefined || patch.lengthSteps !== undefined || patch.swing !== undefined) {
        syncTrackConfigToP4(updated);
      }
      return { ...s, tracks, patterns };
    });
  };

  const updateTrackNotes = (notes: NoteEvent[], pushUndo = true) => {
    if (pushUndo) {
      undoStackRef.current = [...undoStackRef.current.slice(-19), activeTrack.notes];
    }
    patchTrack(state.activeTrack, { notes });
    syncTrackNotesToP4(state.activeTrack, notes);
  };

  const syncSongToP4 = (songMode: boolean, rows: SongRow[]) => {
    const len = Math.min(64, rows.length);
    const buf = new Uint8Array(2 + len * 3);
    buf[0] = songMode ? 1 : 0;
    buf[1] = len;
    for (let i = 0; i < len; i++) {
      buf[2 + i * 3] = rows[i].patternIdx & 0x07;
      buf[3 + i * 3] = Math.max(1, Math.min(32, rows[i].repeats));
      buf[4 + i * 3] = rows[i].muteMask & 0xff;
    }
    transportRef.current?.send(SC_MSG.SONG_CONFIG, buf);
  };

  const handleQueuePattern = (patIdx: number, immediate: boolean) => {
    const idx = patIdx & 0x07;
    transportRef.current?.send(SC_MSG.PATTERN_SELECT, new Uint8Array([idx, immediate ? 1 : 0]));
    setState((s) => {
      if (immediate || !s.playing || !s.wsConnected) {
        const patterns = s.patterns.map((p, i) => (i === s.activePattern ? s.tracks : p));
        return {
          ...s,
          patterns,
          tracks: patterns[idx] ?? s.tracks,
          activePattern: idx,
          queuedPattern: null,
          songMode: false,
        };
      }
      return { ...s, queuedPattern: idx, songMode: false };
    });
  };

  const handleSaveProjectSlot = (slot: number) => {
    transportRef.current?.send(SC_MSG.PROJECT_SAVE, new Uint8Array([slot & 0x07]));
    try {
      const snap = {
        version: 1,
        bpm: state.bpm,
        scaleRoot: state.scaleRoot,
        scaleName: state.scaleName,
        activePresetSlot: state.activePresetSlot,
        patterns: state.patterns.map((p, i) => (i === state.activePattern ? state.tracks : p)),
        presets: state.presets,
        songRows: state.songRows,
      };
      localStorage.setItem(`sc_proj_slot_${slot}`, JSON.stringify(snap));
    } catch { /* ignore quota */ }
  };

  const applyProjectSnapshot = (snap: any) => {
    if (!snap || !Array.isArray(snap.patterns) || snap.patterns.length === 0) return;
    const patterns: TrackState[][] = snap.patterns.slice(0, 8).map((pat: any[]) =>
      pat.map((tr: any) => ({
        ...tr,
        ccLanes: Array.isArray(tr.ccLanes) && tr.ccLanes.length > 0
          ? tr.ccLanes.slice(0, 4)
          : tr.ccLane ? [tr.ccLane] : [{ ccNum: 74, interpolate: true, steps: Array.from({ length: 16 }, () => null) }],
      }))
    );
    const tracks = patterns[0];
    setState((s) => ({
      ...s,
      bpm: typeof snap.bpm === 'number' ? snap.bpm : s.bpm,
      scaleRoot: typeof snap.scaleRoot === 'number' ? snap.scaleRoot : s.scaleRoot,
      scaleName: typeof snap.scaleName === 'string' ? snap.scaleName : s.scaleName,
      activePresetSlot: typeof snap.activePresetSlot === 'number' ? snap.activePresetSlot : s.activePresetSlot,
      patterns,
      tracks,
      activePattern: 0,
      queuedPattern: null,
      presets: Array.isArray(snap.presets) ? snap.presets : s.presets,
      songRows: Array.isArray(snap.songRows) ? snap.songRows : s.songRows,
    }));
    for (const tr of tracks) {
      syncTrackConfigToP4(tr);
      syncTrackNotesToP4(tr.id, tr.notes);
    }
  };

  const handleLoadProjectSlot = (slot: number) => {
    transportRef.current?.send(SC_MSG.PROJECT_LOAD, new Uint8Array([slot & 0x07]));
    try {
      const raw = localStorage.getItem(`sc_proj_slot_${slot}`);
      if (raw) applyProjectSnapshot(JSON.parse(raw));
    } catch { /* ignore */ }
  };

  const handleExportProjectJson = () => {
    const snap = {
      name: 'SynthCtrl Project',
      version: 1,
      bpm: state.bpm,
      scaleRoot: state.scaleRoot,
      scaleName: state.scaleName,
      activePresetSlot: state.activePresetSlot,
      patterns: state.patterns.map((p, i) => (i === state.activePattern ? state.tracks : p)),
      presets: state.presets,
      songRows: state.songRows,
    };
    const blob = new Blob([JSON.stringify(snap, null, 2)], { type: 'application/json' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `synthctrl-project-${Math.round(state.bpm)}bpm.json`;
    a.click();
    URL.revokeObjectURL(url);
  };

  const handleImportProjectJson = (jsonText: string) => {
    try {
      applyProjectSnapshot(JSON.parse(jsonText));
    } catch { /* ignore malformed JSON */ }
  };

  const handleUndo = () => {
    const prev = undoStackRef.current.pop();
    if (prev) updateTrackNotes(prev, false);
  };

  const handlePanic = () => {
    transportRef.current?.send(SC_MSG.MIDI_PANIC);
  };

  const handleDoubleLength = () => {
    const curLen = activeTrack.lengthSteps;
    if (curLen >= 64) return;
    const nextLen = Math.min(64, curLen * 2);
    const duped = activeTrack.notes.map((n) => ({
      ...n,
      id: nextUid(),
      startStep: n.startStep + curLen,
    }));
    const nextNotes = [...activeTrack.notes, ...duped];
    patchTrack(state.activeTrack, { lengthSteps: nextLen, notes: nextNotes });
    syncTrackNotesToP4(state.activeTrack, nextNotes);
  };

  const handleUpdateCcLanes = (lanes: CcLaneState[], changed?: { laneIdx: number; stepIdx: number; val: number }) => {
    patchTrack(state.activeTrack, { ccLanes: lanes });
    if (changed && lanes[changed.laneIdx]) {
      const lane = lanes[changed.laneIdx];
      const buf = new Uint8Array(9);
      const dv = new DataView(buf.buffer);
      buf[0] = state.activeTrack;
      buf[1] = changed.laneIdx & 0x03;
      buf[2] = lane.ccNum & 0x7f;
      dv.setUint32(3, changed.stepIdx * 120, true);
      buf[7] = changed.val & 0x7f;
      buf[8] = lane.interpolate ? 1 : 0;
      transportRef.current?.send(SC_MSG.CC_POINT_SET, buf);
    }
  };

  const handleUpdateLfo = (lfoIdx: 0 | 1, cfg: LfoConfig) => {
    const nextLfos: [LfoConfig, LfoConfig] = lfoIdx === 0 ? [cfg, activeTrack.lfos[1]] : [activeTrack.lfos[0], cfg];
    patchTrack(state.activeTrack, { lfos: nextLfos });
    const buf = new Uint8Array(9);
    const dv = new DataView(buf.buffer);
    buf[0] = state.activeTrack;
    buf[1] = lfoIdx;
    buf[2] = cfg.enabled ? 1 : 0;
    buf[3] = cfg.wave;
    buf[4] = cfg.ccNum & 0x7f;
    buf[5] = Math.min(63, cfg.depth);
    buf[6] = cfg.offset & 0x7f;
    dv.setUint16(7, cfg.periodTicks, true);
    transportRef.current?.send(SC_MSG.LFO_CONFIG, buf);
  };

  const sendLiveNote = (pitch: number, vel: number, on: boolean, chOverride?: number) => {
    const ch = chOverride ?? activeTrack.midiChannel;
    transportRef.current?.sendLiveNote(ch, pitch, vel, on);
    if (on && state.audioPreview && !state.wsConnected) {
      previewNoteAudio(pitch, vel, activeTrack.viewMode === 'pads');
    }
  };

  const sendLiveCC = (ccNum: number, val: number) => {
    transportRef.current?.sendLiveCC(activeTrack.midiChannel, ccNum, val);
    patchTrack(state.activeTrack, {
      ccValues: { ...activeTrack.ccValues, [ccNum]: val },
    });
  };

  const handleEuclidean = (pitch: number, steps: number, pulses: number, rot: number) => {
    const kept = activeTrack.notes.filter((n) => n.pitch !== pitch);
    const added: NoteEvent[] = [];
    for (let i = 0; i < steps; i++) {
      const prev = Math.floor((i * pulses) / steps);
      const curr = Math.floor(((i + 1) * pulses) / steps);
      if (curr > prev) {
        added.push({
          id: nextUid(),
          startStep: (i + rot) % steps,
          lengthSteps: 1,
          pitch,
          velocity: 112,
          probability: 100,
          ratchet: 1,
          microOffset: 0,
          condition: 'ALWAYS',
        });
      }
    }
    transportRef.current?.send(
      SC_MSG.EUCLIDEAN_GEN,
      new Uint8Array([state.activeTrack, pitch, steps, pulses, rot, 112])
    );
    updateTrackNotes([...kept, ...added]);
  };

  const updatePreset = (slotId: number, updated: MidiPresetSlot) => {
    setState((s) => ({
      ...s,
      presets: s.presets.map((p) => (p.slotId === slotId ? updated : p)),
    }));
  };

  return (
    <div class="app-shell">
      {/* Top Transport & Navigation Bar */}
      <header class="topbar">
        <div class="brand">Synth<span>Ctrl</span></div>

        <button class={`btn ${state.playing ? 'play-on' : ''}`} onClick={togglePlay}>
          {state.playing ? '■ STOP' : '▶ PLAY'}
        </button>
        <button
          class={`btn ${state.recording ? 'rec-on' : ''}`}
          onClick={() => {
            const next = !state.recording;
            transportRef.current?.send(SC_MSG.RECORD_ARM, new Uint8Array([next ? 1 : 0]));
            setState((s) => ({ ...s, recording: next }));
          }}
        >
          ● REC
        </button>
        <button
          class={`btn ${state.fillActive ? 'fill-on' : ''}`}
          onPointerDown={() => setState((s) => ({ ...s, fillActive: true }))}
          onPointerUp={() => setState((s) => ({ ...s, fillActive: false }))}
        >
          FILL
        </button>
        <button class="btn" title="All Notes Off (CC 123 on all 16 channels)" onClick={handlePanic}>
          PANIC
        </button>
        <button class="btn" title="Undo last note edit" onClick={handleUndo}>
          UNDO
        </button>

        <div style="display:flex;align-items:center;gap:4px">
          <input
            class="input"
            type="number"
            step="0.5"
            min="20"
            max="300"
            value={state.bpm}
            style="width:68px;font-family:ui-monospace,monospace;font-weight:700"
            onChange={(e) => setBpm(Number((e.target as HTMLInputElement).value))}
          />
          <button class="btn" onClick={handleTapTempo}>TAP</button>
        </div>

        <select
          class="select"
          value={state.scaleRoot}
          onChange={(e) => setState((s) => ({ ...s, scaleRoot: Number((e.target as HTMLSelectElement).value) }))}
        >
          {NOTE_NAMES.map((n, i) => <option key={n} value={i}>{n}</option>)}
        </select>
        <select
          class="select"
          value={state.scaleName}
          onChange={(e) => setState((s) => ({ ...s, scaleName: (e.target as HTMLSelectElement).value }))}
        >
          {Object.keys(SCALES).map((sc) => <option key={sc} value={sc}>{sc}</option>)}
        </select>

        {/* Main Navigation Tabs */}
        <div style="display:flex;gap:4px;margin-left:auto">
          <button class={`btn ${state.activeTab === 'sequencer' ? 'active' : ''}`} onClick={() => setState((s) => ({ ...s, activeTab: 'sequencer' }))}>
            Sequencer
          </button>
          <button class={`btn ${state.activeTab === 'presets' ? 'active' : ''}`} onClick={() => setState((s) => ({ ...s, activeTab: 'presets' }))}>
            Presets ({state.activePresetSlot + 1}/8)
          </button>
          <button class={`btn ${state.activeTab === 'mixer' ? 'active' : ''}`} onClick={() => setState((s) => ({ ...s, activeTab: 'mixer' }))}>
            Mixer &amp; Song
          </button>
          {(fm1Identity || state.activeTab === 'fm1hub') && (
            <button
              class={`btn ${state.activeTab === 'fm1hub' ? 'active' : ''}`}
              style={{ borderColor: 'var(--green)' }}
              onClick={() => setState((s) => ({ ...s, activeTab: 'fm1hub' }))}
            >
              ⚡ FM-1 Hub
            </button>
          )}
          <button class={`btn ${state.activeTab === 'firmware' ? 'active' : ''}`} onClick={() => setState((s) => ({ ...s, activeTab: 'firmware' }))}>
            Wi-Fi &amp; OTA
          </button>
        </div>

        <button
          class="btn"
          title={theme === 'dark' ? 'Switch to Light Theme' : 'Switch to Dark Theme'}
          onClick={() => setTheme((prev) => (prev === 'dark' ? 'light' : 'dark'))}
        >
          {theme === 'dark' ? '☀ Light' : '☾ Dark'}
        </button>

        <span class="pill" title="WebSocket link to ESP32-C6">
          <span class={`dot ${state.wsConnected ? 'on' : ''}`} />
          {state.wsConnected ? 'C6 LIVE' : 'OFFLINE SIM'}
        </span>
      </header>

      {/* 8-Track Strip (1 MIDI channel each, instant Piano Roll / 8x8 Pad switching) */}
      <div class="track-strip">
        {state.tracks.map((t) => (
          <div
            key={t.id}
            class={`track-btn ${t.id === state.activeTrack ? 'selected' : ''} ${t.muted ? 'muted' : ''}`}
            onClick={() => setState((s) => ({ ...s, activeTrack: t.id }))}
          >
            <div class="track-row">
              <span>T{t.id + 1} · {t.name}</span>
              <span style="color:var(--cyan);font-size:10px">CH{t.midiChannel + 1}</span>
            </div>
            <div class="track-meta">
              <span>{t.viewMode === 'pianoroll' ? 'PIANO ROLL' : '8×8 PADS'}</span>
              <span>{t.notes.length} ev</span>
            </div>
          </div>
        ))}
      </div>

      {/* Main Workspace */}
      <main class="main-area">
        {isApMode && state.activeTab !== 'firmware' && (
          <div style="margin-bottom:10px;padding:8px 12px;border-radius:8px;background:#2b1f0a;border:1px solid var(--amber);font-size:12px;color:#fde68a;display:flex;align-items:center;gap:10px;flex-wrap:wrap">
            <span><strong>Setup AP Mode:</strong> Connected to temporary <code>SynthCtrl</code> hotspot.</span>
            <button class="btn active" style="padding:3px 10px;font-size:11px" onClick={() => setState((s) => ({ ...s, activeTab: 'firmware' }))}>
              Configure Wi-Fi
            </button>
          </div>
        )}
        {state.activeTab === 'sequencer' && (
          <>
            <div style="display:flex;flex-wrap:wrap;align-items:center;gap:8px">
              <span class="pill" style="color:var(--cyan)">
                TRACK {activeTrack.id + 1} · {activeTrack.name} (MIDI CH {activeTrack.midiChannel + 1})
              </span>
              <button
                class={`btn ${activeTrack.viewMode === 'pianoroll' ? 'active' : ''}`}
                onClick={() => patchTrack(activeTrack.id, { viewMode: 'pianoroll' })}
              >
                🎹 Piano Roll (Keys &amp; Chords)
              </button>
              <button
                class={`btn ${activeTrack.viewMode === 'pads' ? 'active' : ''}`}
                onClick={() => patchTrack(activeTrack.id, { viewMode: 'pads' })}
              >
                🎛 8×8 Pad Matrix (Drums &amp; Samples)
              </button>
              <span class="pill" style="margin-left:auto;color:var(--violet)">
                SLOT {state.activePresetSlot + 1}: {activePreset.name}
              </span>
            </div>

            {activeTrack.viewMode === 'pianoroll' ? (
              <PianoRoll
                track={activeTrack}
                allTracks={state.tracks}
                playheadClock={clockRef.current}
                playing={state.playing}
                theme={theme}
                scaleRoot={state.scaleRoot}
                scaleName={state.scaleName}
                onUpdateNotes={updateTrackNotes}
                onUpdateCcLanes={handleUpdateCcLanes}
                onDoubleLength={handleDoubleLength}
                onLiveNote={sendLiveNote}
                presetCcs={activePreset.ccs}
              />
            ) : (
              <PadMatrix
                track={activeTrack}
                preset={activePreset}
                playheadClock={clockRef.current}
                playing={state.playing}
                scaleRoot={state.scaleRoot}
                scaleName={state.scaleName}
                onUpdateNotes={updateTrackNotes}
                onLiveNote={sendLiveNote}
                onEuclidean={handleEuclidean}
              />
            )}
          </>
        )}

        {state.activeTab === 'presets' && (
          <SynthPresets
            presets={state.presets}
            activeSlot={state.activePresetSlot}
            track={activeTrack}
            onSelectSlot={(slotId) => setState((s) => ({ ...s, activePresetSlot: slotId }))}
            onUpdatePreset={updatePreset}
            onUpdateLfo={handleUpdateLfo}
            onSendCC={sendLiveCC}
          />
        )}

        {state.activeTab === 'mixer' && (
          <MixerSong
            tracks={state.tracks}
            songRows={state.songRows}
            activePattern={state.activePattern}
            queuedPattern={state.queuedPattern}
            songMode={state.songMode}
            onPatchTrack={patchTrack}
            onUpdateSong={(rows) => {
              setState((s) => ({ ...s, songRows: rows }));
              syncSongToP4(state.songMode, rows);
            }}
            onToggleSongMode={() => {
              const next = !state.songMode;
              setState((s) => ({ ...s, songMode: next, queuedPattern: null }));
              syncSongToP4(next, state.songRows);
            }}
            onQueuePattern={handleQueuePattern}
            onSaveProjectSlot={handleSaveProjectSlot}
            onLoadProjectSlot={handleLoadProjectSlot}
            onExportProjectJson={handleExportProjectJson}
            onImportProjectJson={handleImportProjectJson}
          />
        )}

        {state.activeTab === 'fm1hub' && (
          <Fm1HubView
            fm1Identity={fm1Identity}
            wsConnected={state.wsConnected}
            sdPresent={state.sdPresent}
            sdFiles={sdFiles}
            transport={transportRef.current}
            session={fm1SessionRef.current}
            onStopPlayback={() => {
              transportRef.current?.send(SC_MSG.TRANSPORT_STOP);
              setState((s) => ({ ...s, playing: false }));
            }}
            onIdentityUpdated={(id) => setFm1Identity(id)}
          />
        )}

        {state.activeTab === 'firmware' && (
          <FirmwareView onOpenFm1Hub={() => setState((s) => ({ ...s, activeTab: 'fm1hub' }))} />
        )}
      </main>
    </div>
  );
}
