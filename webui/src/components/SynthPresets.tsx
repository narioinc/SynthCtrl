import { useState } from 'preact/hooks';
import { MidiPresetSlot, createFactoryPreset } from '../state/presets';
import { LfoConfig, LfoWave, TrackState } from '../state/store';

interface SynthPresetsProps {
  presets: MidiPresetSlot[];
  activeSlot: number;
  track: TrackState;
  onSelectSlot: (slotId: number) => void;
  onUpdatePreset: (slotId: number, updated: MidiPresetSlot) => void;
  onUpdateLfo: (lfoIdx: 0 | 1, cfg: LfoConfig) => void;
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
  onUpdateLfo,
  onSendCC,
}: SynthPresetsProps) {
  const [editing, setEditing] = useState(false);
  const [adsrCc, setAdsrCc] = useState({ a: 73, d: 75, s: 79, r: 72 });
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
          <label class="btn">
            Import JSON
            <input
              type="file"
              accept=".json,application/json"
              style="display:none"
              onChange={async (e) => {
                const f = (e.target as HTMLInputElement).files?.[0];
                if (!f) return;
                try {
                  const parsed = JSON.parse(await f.text()) as MidiPresetSlot;
                  if (parsed && typeof parsed.name === 'string' && Array.isArray(parsed.ccs) && Array.isArray(parsed.pads)) {
                    onUpdatePreset(activeSlot, { ...parsed, slotId: activeSlot, isFactory: false });
                  }
                } catch {
                  /* ignore malformed preset JSON */
                }
              }}
            />
          </label>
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
      {/* Interactive ADSR Envelope Visualizer (standard CC 73/75/79/72, remappable) */}
      <div class="panel">
        <div class="toolbar">
          <span class="pill" style="color:var(--pink)">ADSR ENVELOPE · CH {track.midiChannel + 1}</span>
          <span style="font-size:11px;color:var(--muted)">
            Remap CC numbers to match any FM-1 / USB-MIDI synth
          </span>
        </div>
        {(() => {
          const a = track.ccValues[adsrCc.a] ?? 12;
          const d = track.ccValues[adsrCc.d] ?? 48;
          const s = track.ccValues[adsrCc.s] ?? 86;
          const r = track.ccValues[adsrCc.r] ?? 44;
          const xA = 10 + (a / 127) * 90;
          const xD = xA + 8 + (d / 127) * 90;
          const yS = 84 - (s / 127) * 72;
          const xHold = xD + 70;
          const xR = xHold + 8 + (r / 127) * 90;
          const pts = `10,84 ${xA.toFixed(1)},12 ${xD.toFixed(1)},${yS.toFixed(1)} ${xHold.toFixed(1)},${yS.toFixed(1)} ${xR.toFixed(1)},84`;
          const stages: Array<{ key: 'a' | 'd' | 's' | 'r'; label: string; val: number; cc: number }> = [
            { key: 'a', label: 'Attack', val: a, cc: adsrCc.a },
            { key: 'd', label: 'Decay', val: d, cc: adsrCc.d },
            { key: 's', label: 'Sustain', val: s, cc: adsrCc.s },
            { key: 'r', label: 'Release', val: r, cc: adsrCc.r },
          ];
          return (
            <div style="display:grid;grid-template-columns:minmax(240px,1.2fr) minmax(240px,1fr);gap:14px;align-items:center">
              <svg viewBox="0 0 380 94" style="width:100%;height:94px;background:#0b1120;border:1px solid var(--border);border-radius:8px">
                <polygon points={`${pts} 10,84`} fill="rgba(236,72,153,0.16)" />
                <polyline points={pts} fill="none" stroke="#ec4899" stroke-width="2.5" stroke-linejoin="round" stroke-linecap="round" />
                <circle cx={xA} cy={12} r="3.5" fill="#22d3ee" />
                <circle cx={xD} cy={yS} r="3.5" fill="#a855f7" />
                <circle cx={xR} cy={84} r="3.5" fill="#f59e0b" />
              </svg>
              <div style="display:grid;grid-template-columns:1fr 1fr;gap:8px;font-size:11px">
                {stages.map((st) => (
                  <div key={st.key} style="display:flex;flex-direction:column;gap:3px">
                    <div style="display:flex;justify-content:space-between;align-items:center">
                      <span><strong>{st.label}</strong> {st.val}</span>
                      <label style="color:var(--muted);font-size:10px">
                        CC
                        <input
                          class="input"
                          type="number"
                          min={0}
                          max={127}
                          value={st.cc}
                          style="width:40px;padding:1px 3px;margin-left:2px;font-size:10px"
                          onInput={(e) => setAdsrCc({ ...adsrCc, [st.key]: Number((e.target as HTMLInputElement).value) & 0x7f })}
                        />
                      </label>
                    </div>
                    <input
                      type="range"
                      min={0}
                      max={127}
                      value={st.val}
                      onInput={(e) => onSendCC(st.cc, Number((e.target as HTMLInputElement).value))}
                    />
                  </div>
                ))}
              </div>
            </div>
          );
        })()}
      </div>

      {/* Universal Per-Track MIDI LFOs (2 per track, BPM-synced on ESP32-P4 Core 1) */}
      <div class="panel">
        <div class="toolbar">
          <span class="pill" style="color:var(--violet)">BUILT-IN MIDI LFOs · TRACK {track.id + 1} (ANY USB-MIDI CC)</span>
        </div>
        <div style="display:grid;grid-template-columns:repeat(auto-fit,minmax(290px,1fr));gap:10px">
          {([0, 1] as const).map((idx) => {
            const lfo = track.lfos[idx];
            return (
              <div key={idx} class="knob-card" style="align-items:stretch;padding:12px">
                <div class="toolbar" style="margin-bottom:8px">
                  <span style="font-weight:700;font-size:12px">LFO {idx + 1}</span>
                  <button
                    class={`btn ${lfo.enabled ? 'active' : ''}`}
                    style="padding:3px 9px;font-size:11px"
                    onClick={() => onUpdateLfo(idx, { ...lfo, enabled: !lfo.enabled })}
                  >
                    {lfo.enabled ? 'ON' : 'OFF'}
                  </button>
                  <select
                    class="select"
                    value={lfo.wave}
                    onChange={(e) => onUpdateLfo(idx, { ...lfo, wave: Number((e.target as HTMLSelectElement).value) as LfoWave })}
                  >
                    <option value={1}>Sine</option>
                    <option value={2}>Triangle</option>
                    <option value={3}>Saw</option>
                    <option value={4}>Square</option>
                    <option value={5}>Sample &amp; Hold</option>
                  </select>
                  <select
                    class="select"
                    value={lfo.periodTicks}
                    onChange={(e) => onUpdateLfo(idx, { ...lfo, periodTicks: Number((e.target as HTMLSelectElement).value) })}
                  >
                    <option value={480}>1/4 Note</option>
                    <option value={960}>1/2 Note</option>
                    <option value={1920}>1 Bar</option>
                    <option value={3840}>2 Bars</option>
                    <option value={7680}>4 Bars</option>
                  </select>
                </div>
                <div style="display:flex;gap:8px;align-items:center;font-size:11px">
                  <label>
                    CC#
                    <input class="input" type="number" min={0} max={127} value={lfo.ccNum} style="width:48px;margin-left:4px"
                      onInput={(e) => onUpdateLfo(idx, { ...lfo, ccNum: Number((e.target as HTMLInputElement).value) & 0x7f })} />
                  </label>
                  <label style="flex:1">
                    Depth {lfo.depth}
                    <input type="range" min={0} max={63} value={lfo.depth} style="width:100%"
                      onInput={(e) => onUpdateLfo(idx, { ...lfo, depth: Number((e.target as HTMLInputElement).value) })} />
                  </label>
                  <label style="flex:1">
                    Center {lfo.offset}
                    <input type="range" min={0} max={127} value={lfo.offset} style="width:100%"
                      onInput={(e) => onUpdateLfo(idx, { ...lfo, offset: Number((e.target as HTMLInputElement).value) })} />
                  </label>
                </div>
              </div>
            );
          })}
        </div>
      </div>
    </div>
  );
}
