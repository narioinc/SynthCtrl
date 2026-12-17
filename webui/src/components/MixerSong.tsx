import { useState } from 'preact/hooks';
import { SongRow, TrackState } from '../state/store';

interface MixerSongProps {
  tracks: TrackState[];
  songRows: SongRow[];
  activePattern: number;
  queuedPattern: number | null;
  songMode: boolean;
  onPatchTrack: (trackId: number, patch: Partial<TrackState>) => void;
  onUpdateSong: (rows: SongRow[]) => void;
  onToggleSongMode: () => void;
  onQueuePattern: (patIdx: number, immediate: boolean) => void;
  onSaveProjectSlot: (slot: number) => void;
  onLoadProjectSlot: (slot: number) => void;
  onExportProjectJson: () => void;
  onImportProjectJson: (jsonText: string) => void;
}

export function MixerSong({
  tracks,
  songRows,
  activePattern,
  queuedPattern,
  songMode,
  onPatchTrack,
  onUpdateSong,
  onToggleSongMode,
  onQueuePattern,
  onSaveProjectSlot,
  onLoadProjectSlot,
  onExportProjectJson,
  onImportProjectJson,
}: MixerSongProps) {
  const [projSlot, setProjSlot] = useState(0);
  const [snapMsg, setSnapMsg] = useState<string | null>(null);
  return (
    <div style="display:flex;flex-direction:column;gap:12px">
      <div class="panel">
        <div class="toolbar">
          <span class="pill">8-TRACK MIXER &amp; MIDI CHANNEL ROUTING</span>
        </div>
        <div class="mixer-grid">
          {tracks.map((t) => (
            <div key={t.id} class="knob-card" style="align-items:stretch;padding:10px">
              <div class="track-row" style="margin-bottom:6px">
                <span>T{t.id + 1}: {t.name}</span>
                <span style="color:var(--cyan);font-family:ui-monospace,monospace">CH {t.midiChannel + 1}</span>
              </div>

              <label style="font-size:11px;color:var(--muted);display:flex;justify-content:space-between;align-items:center">
                MIDI Ch
                <select
                  class="select"
                  value={t.midiChannel}
                  onChange={(e) => onPatchTrack(t.id, { midiChannel: Number((e.target as HTMLSelectElement).value) })}
                >
                  {Array.from({ length: 16 }, (_, ch) => (
                    <option key={ch} value={ch}>Ch {ch + 1}</option>
                  ))}
                </select>
              </label>

              <label style="font-size:11px;color:var(--muted);display:flex;justify-content:space-between;align-items:center">
                Steps (1–64)
                <input
                  class="input"
                  type="number"
                  min={1}
                  max={64}
                  value={t.lengthSteps}
                  style="width:52px;padding:3px 5px;font-size:11px"
                  onInput={(e) => {
                    const v = Math.max(1, Math.min(64, Number((e.target as HTMLInputElement).value) || 1));
                    onPatchTrack(t.id, { lengthSteps: v });
                  }}
                />
              </label>

              <label style="font-size:11px;color:var(--muted);display:flex;justify-content:space-between;align-items:center">
                Swing {t.swing}%
                <input
                  type="range"
                  min={50}
                  max={75}
                  value={t.swing}
                  style="width:72px"
                  onInput={(e) => onPatchTrack(t.id, { swing: Number((e.target as HTMLInputElement).value) })}
                />
              </label>

              <div style="display:flex;gap:6px;margin-top:6px">
                <button
                  class={`btn ${t.muted ? 'rec-on' : ''}`}
                  style="flex:1;padding:4px"
                  onClick={() => onPatchTrack(t.id, { muted: !t.muted })}
                >
                  M
                </button>
                <button
                  class={`btn ${t.solo ? 'fill-on' : ''}`}
                  style="flex:1;padding:4px"
                  onClick={() => onPatchTrack(t.id, { solo: !t.solo })}
                >
                  S
                </button>
                <button
                  class="btn"
                  style="flex:1.5;padding:4px;font-size:10px"
                  onClick={() => onPatchTrack(t.id, { viewMode: t.viewMode === 'pianoroll' ? 'pads' : 'pianoroll' })}
                >
                  {t.viewMode === 'pianoroll' ? 'KEYS' : '8×8'}
                </button>
              </div>
            </div>
          ))}
        </div>
      </div>

      <div class="panel">
        <div class="toolbar">
          <span class="pill" style="color:var(--cyan)">LIVE PATTERN QUEUE (P1–P8)</span>
          <span style="font-size:11px;color:var(--muted)">
            Click to queue at next bar · Shift+Click to switch immediately
          </span>
        </div>
        <div style="display:grid;grid-template-columns:repeat(8,1fr);gap:6px">
          {Array.from({ length: 8 }, (_, idx) => {
            const isActive = activePattern === idx;
            const isQueued = queuedPattern === idx;
            return (
              <button
                key={idx}
                class={`btn ${isActive ? 'active' : isQueued ? 'fill-on' : ''}`}
                style="padding:10px 4px;font-weight:700"
                onClick={(e) => onQueuePattern(idx, (e as MouseEvent).shiftKey)}
              >
                P{idx + 1}{isQueued ? ' ⏳' : ''}
              </button>
            );
          })}
        </div>
      </div>

      <div class="panel">
        <div class="toolbar">
          <span class="pill">SONG MODE ARRANGER</span>
          <button
            class={`btn ${songMode ? 'play-on' : ''}`}
            onClick={onToggleSongMode}
          >
            {songMode ? 'Song Mode: ON' : 'Song Mode: OFF'}
          </button>
          <button
            class="btn active"
            onClick={() =>
              onUpdateSong([
                ...songRows,
                { id: `s_${Date.now()}`, patternIdx: songRows.length % 8, repeats: 4, muteMask: 0 },
              ])
            }
          >
            + Add Row
          </button>
        </div>

        <div style="display:flex;flex-direction:column;gap:6px">
          {songRows.map((row, idx) => (
            <div key={row.id} style="display:flex;flex-wrap:wrap;align-items:center;gap:8px;padding:8px;border-radius:8px;background:#0b1120;border:1px solid var(--border)">
              <span class="pill">#{idx + 1}</span>
              <label style="font-size:12px">
                Pattern
                <input
                  class="input"
                  type="number"
                  min={1}
                  max={8}
                  value={row.patternIdx + 1}
                  style="width:56px;margin-left:4px"
                  onInput={(e) => {
                    const v = Math.max(0, Math.min(7, Number((e.target as HTMLInputElement).value) - 1));
                    onUpdateSong(songRows.map((r) => (r.id === row.id ? { ...r, patternIdx: v } : r)));
                  }}
                />
              </label>
              <label style="font-size:12px">
                Repeats
                <input
                  class="input"
                  type="number"
                  min={1}
                  max={32}
                  value={row.repeats}
                  style="width:54px;margin-left:4px"
                  onInput={(e) => {
                    const v = Math.max(1, Math.min(32, Number((e.target as HTMLInputElement).value)));
                    onUpdateSong(songRows.map((r) => (r.id === row.id ? { ...r, repeats: v } : r)));
                  }}
                />
              </label>
              <button
                class="btn"
                style="margin-left:auto"
                onClick={() => onUpdateSong(songRows.filter((r) => r.id !== row.id))}
              >
                Remove
              </button>
            </div>
          ))}
        </div>
      </div>

      <div class="panel">
        <div class="toolbar">
          <span class="pill" style="color:var(--green)">PROJECT &amp; PATCH SNAPSHOTS (SD / P4 FLASH + JSON)</span>
        </div>
        <div class="toolbar" style="margin-bottom:0">
          <label style="font-size:12px">
            Slot:
            <select
              class="select"
              style="margin-left:4px"
              value={projSlot}
              onChange={(e) => setProjSlot(Number((e.target as HTMLSelectElement).value))}
            >
              {Array.from({ length: 8 }, (_, i) => (
                <option key={i} value={i}>Project Slot {i + 1}</option>
              ))}
            </select>
          </label>
          <button
            class="btn active"
            onClick={() => {
              onSaveProjectSlot(projSlot);
              setSnapMsg(`Saved Project Slot ${projSlot + 1} to SynthCtrl (SD/Flash)`);
            }}
          >
            Save Slot
          </button>
          <button
            class="btn"
            onClick={() => {
              onLoadProjectSlot(projSlot);
              setSnapMsg(`Loaded Project Slot ${projSlot + 1}`);
            }}
          >
            Load Slot
          </button>
          <button class="btn" style="margin-left:auto" onClick={onExportProjectJson}>
            Export Project JSON
          </button>
          <label class="btn">
            Import Project JSON
            <input
              type="file"
              accept=".json,application/json"
              style="display:none"
              onChange={async (e) => {
                const f = (e.target as HTMLInputElement).files?.[0];
                if (!f) return;
                onImportProjectJson(await f.text());
                setSnapMsg(`Imported ${f.name}`);
              }}
            />
          </label>
        </div>
        {snapMsg && <div style="font-size:11px;color:var(--green);margin-top:6px">{snapMsg}</div>}
      </div>
    </div>
  );
}
