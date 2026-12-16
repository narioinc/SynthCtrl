import { useState } from 'preact/hooks';
import { MidiPresetSlot, createFactoryPreset } from '../state/presets';
import { TrackState } from '../state/store';

interface SynthPresetsProps {
  presets: MidiPresetSlot[];
  activeSlot: number;
  track: TrackState;
  onSelectSlot: (slotId: number) => void;
  onUpdatePreset: (slotId: number, updated: MidiPresetSlot) => void;
  onSendCC: (ccNum: number, val: number) => void;
}

function KnobArc({ value, color }: { value: number; color: string }) {
  const norm = Math.max(0, Math.min(1, value / 127));
  const startDeg = 135;
  const sweepDeg = norm * 270;
  const endDeg = startDeg + sweepDeg;
  const r = 22;
  const cx = 28;
  const cy = 28;
  const rad = (d: number) => (d * Math.PI) / 180;
  const x1 = cx + r * Math.cos(rad(startDeg));
  const y1 = cy + r * Math.sin(rad(startDeg));
  const x2 = cx + r * Math.cos(rad(endDeg));
  const y2 = cy + r * Math.sin(rad(endDeg));
  const px = cx + 15 * Math.cos(rad(endDeg));
  const py = cy + 15 * Math.sin(rad(endDeg));
  const largeArc = sweepDeg > 180 ? 1 : 0;

  return (
    <svg viewBox="0 0 56 56" width="56" height="56">
      <circle cx={cx} cy={cy} r={r} fill="#111c30" stroke="#334155" stroke-width="2" />
      {sweepDeg > 1 && (
        <path
          d={`M ${x1.toFixed(2)} ${y1.toFixed(2)} A ${r} ${r} 0 ${largeArc} 1 ${x2.toFixed(2)} ${y2.toFixed(2)}`}
          fill="none"
          stroke={color}
          stroke-width="3.5"
          stroke-linecap="round"
        />
      )}
      <line x1={cx} y1={cy} x2={px.toFixed(2)} y2={py.toFixed(2)} stroke="#f8fafc" stroke-width="2.5" stroke-linecap="round" />
    </svg>
  );
}

const KNOB_COLORS = ['#22d3ee', '#a855f7', '#f59e0b', '#ec4899', '#10b981', '#38bdf8', '#fb7185', '#818cf8'];

export function SynthPresets({
  presets,
  activeSlot,
  track,
  onSelectSlot,
  onUpdatePreset,
  onSendCC,
}: SynthPresetsProps) {
  const [editing, setEditing] = useState(false);
  const slot = presets[activeSlot];

  const exportJson = () => {
    const blob = new Blob([JSON.stringify(slot, null, 2)], { type: 'application/json' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `synthctrl-slot${activeSlot + 1}-${slot.name.toLowerCase().replace(/[^a-z0-9]+/g, '-')}.json`;
    a.click();
    URL.revokeObjectURL(url);
  };

  return (
    <div style="display:flex;flex-direction:column;gap:12px">
      {/* 8-Slot Selector Bar */}
      <div class="panel">
        <div class="toolbar">
          <span class="pill">8 MIDI MAPPING PRESET SLOTS</span>
          <button class={`btn ${editing ? 'active' : ''}`} onClick={() => setEditing(!editing)}>
            {editing ? 'Done Editing' : 'Edit Slot'}
          </button>
          <button class="btn" onClick={() => onUpdatePreset(activeSlot, createFactoryPreset(activeSlot))}>
            Reset Default
          </button>
          <button class="btn" onClick={exportJson}>Export JSON</button>
        </div>

        <div class="track-strip" style="padding:0;border:none;background:transparent">
          {presets.map((p) => (
            <button
              key={p.slotId}
              class={`track-btn ${p.slotId === activeSlot ? 'selected' : ''}`}
              onClick={() => onSelectSlot(p.slotId)}
            >
              <div class="track-row">
                <span>Slot {p.slotId + 1}</span>
                <span style={{ fontSize: '9px', color: p.isFactory ? 'var(--cyan)' : 'var(--pink)' }}>
                  {p.isFactory ? 'BUILT-IN' : 'USER'}
                </span>
              </div>
              <div class="track-meta" style="white-space:nowrap;overflow:hidden;text-overflow:ellipsis">
                {p.name}
              </div>
            </button>
          ))}
        </div>
      </div>

      {/* Live Macro Knobs */}
      <div class="panel">
        <div class="toolbar">
          <span class="pill" style="color:var(--cyan)">{slot.name} · CH {track.midiChannel + 1}</span>
          {editing && (
            <input
              class="input"
              value={slot.name}
              onInput={(e) => onUpdatePreset(activeSlot, { ...slot, name: (e.target as HTMLInputElement).value })}
              placeholder="Preset Name"
            />
          )}
        </div>

        <div class="knob-grid">
          {slot.ccs.map((cc, idx) => {
            const val = track.ccValues[cc.ccNum] ?? cc.defaultVal;
            const color = KNOB_COLORS[idx % KNOB_COLORS.length];
            return (
              <div key={`${cc.ccNum}-${idx}`} class="knob-card">
                <KnobArc value={val} color={color} />
                <div style="font-size:11px;font-weight:700">{cc.label}</div>
                <div style="font-size:10px;color:var(--muted);font-family:ui-monospace,monospace">
                  CC {cc.ccNum} · {val}
                </div>
                <input
                  type="range"
                  min={cc.minVal}
                  max={cc.maxVal}
                  value={val}
                  style="width:100%"
                  onInput={(e) => onSendCC(cc.ccNum, Number((e.target as HTMLInputElement).value))}
                />
                {editing && (
                  <div style="display:flex;gap:4px;width:100%">
                    <input
                      class="input"
                      style="width:65%;font-size:10px;padding:3px 5px"
                      value={cc.label}
                      onInput={(e) => {
                        const next = slot.ccs.map((c, i) =>
                          i === idx ? { ...c, label: (e.target as HTMLInputElement).value } : c
                        );
                        onUpdatePreset(activeSlot, { ...slot, ccs: next });
                      }}
                    />
                    <input
                      class="input"
                      type="number"
                      min={0}
                      max={127}
                      style="width:35%;font-size:10px;padding:3px 4px"
                      value={cc.ccNum}
                      onInput={(e) => {
                        const next = slot.ccs.map((c, i) =>
                          i === idx ? { ...c, ccNum: Number((e.target as HTMLInputElement).value) & 0x7f } : c
                        );
                        onUpdatePreset(activeSlot, { ...slot, ccs: next });
                      }}
                    />
                  </div>
                )}
              </div>
            );
          })}
        </div>
      </div>
    </div>
  );
}
