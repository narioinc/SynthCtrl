export interface CcDef {
  label: string;
  ccNum: number;
  minVal: number;
  maxVal: number;
  defaultVal: number;
  bipolar: boolean;
}

export interface PadDef {
  label: string;
  note: number;
  channel: number; // 0..15, or -1 to inherit track channel
  color: string;
}

export interface MidiPresetSlot {
  slotId: number; // 0..7 (8 slots total)
  isFactory: boolean;
  name: string;
  defaultChannels: number[]; // length 8
  ccs: CcDef[];
  pads: PadDef[]; // length 64 (8x8)
}

const PAD_COLORS = [
  '#22d3ee', '#38bdf8', '#a855f7', '#ec4899',
  '#f59e0b', '#10b981', '#fb7185', '#6366f1',
];

const GM_DRUM_NAMES = [
  'Kick', 'Rim', 'Snare', 'Clap',
  'LoTom', 'CHat', 'MidTom', 'PedHat',
  'HiTom', 'OHat', 'Crash', 'Ride',
  'Perc1', 'Perc2', 'Cowbl', 'FX',
];

function makeDefaultPads(drumCh: number): PadDef[] {
  return Array.from({ length: 64 }, (_, i) => ({
    label: i < 16 ? GM_DRUM_NAMES[i] : `Pad ${i + 1}`,
    note: 36 + i,
    channel: i < 16 ? drumCh : -1,
    color: PAD_COLORS[i % PAD_COLORS.length],
  }));
}

export function createFactoryPreset(slotId: number): MidiPresetSlot {
  if (slotId === 0) {
    return {
      slotId: 0,
      isFactory: true,
      name: 'M-VAVE FM-1 Sloop',
      defaultChannels: [0, 1, 2, 3, 4, 5, 6, 7],
      ccs: [
        { label: 'Bank Sel', ccNum: 0, minVal: 0, maxVal: 127, defaultVal: 0, bipolar: false },
        { label: 'Mod Wheel', ccNum: 1, minVal: 0, maxVal: 127, defaultVal: 0, bipolar: false },
        { label: 'Volume', ccNum: 7, minVal: 0, maxVal: 127, defaultVal: 100, bipolar: false },
        { label: 'Pan', ccNum: 10, minVal: 0, maxVal: 127, defaultVal: 64, bipolar: true },
        { label: 'Express', ccNum: 11, minVal: 0, maxVal: 127, defaultVal: 127, bipolar: false },
        { label: 'Filter', ccNum: 74, minVal: 0, maxVal: 127, defaultVal: 64, bipolar: false },
        { label: 'Reverb', ccNum: 91, minVal: 0, maxVal: 127, defaultVal: 32, bipolar: false },
        { label: 'Drm Delay', ccNum: 94, minVal: 0, maxVal: 127, defaultVal: 0, bipolar: false },
      ],
      pads: makeDefaultPads(3),
    };
  }
  if (slotId === 1) {
    return {
      slotId: 1,
      isFactory: true,
      name: 'M-VAVE FM-1 Jiant',
      defaultChannels: [0, 1, 2, 3, 4, 5, 6, 7],
      ccs: [
        { label: 'Edit 1A', ccNum: 16, minVal: 0, maxVal: 127, defaultVal: 64, bipolar: false },
        { label: 'Edit 1B', ccNum: 17, minVal: 0, maxVal: 127, defaultVal: 64, bipolar: false },
        { label: 'Edit 1C', ccNum: 18, minVal: 0, maxVal: 127, defaultVal: 64, bipolar: false },
        { label: 'Edit 1D', ccNum: 19, minVal: 0, maxVal: 127, defaultVal: 64, bipolar: false },
        { label: 'Edit 2A', ccNum: 20, minVal: 0, maxVal: 127, defaultVal: 64, bipolar: false },
        { label: 'Edit 2B', ccNum: 21, minVal: 0, maxVal: 127, defaultVal: 64, bipolar: false },
        { label: 'Edit 2C', ccNum: 22, minVal: 0, maxVal: 127, defaultVal: 64, bipolar: false },
        { label: 'Edit 2D', ccNum: 23, minVal: 0, maxVal: 127, defaultVal: 64, bipolar: false },
        { label: 'Mod Wheel', ccNum: 1, minVal: 0, maxVal: 127, defaultVal: 0, bipolar: false },
        { label: 'Volume', ccNum: 7, minVal: 0, maxVal: 127, defaultVal: 100, bipolar: false },
      ],
      pads: makeDefaultPads(9),
    };
  }
  return {
    slotId,
    isFactory: false,
    name: `User Preset ${slotId - 1}`,
    defaultChannels: [0, 1, 2, 3, 4, 5, 6, 7],
    ccs: [
      { label: 'Mod Wheel', ccNum: 1, minVal: 0, maxVal: 127, defaultVal: 0, bipolar: false },
      { label: 'Volume', ccNum: 7, minVal: 0, maxVal: 127, defaultVal: 100, bipolar: false },
      { label: 'Pan', ccNum: 10, minVal: 0, maxVal: 127, defaultVal: 64, bipolar: true },
      { label: 'Resonance', ccNum: 71, minVal: 0, maxVal: 127, defaultVal: 64, bipolar: false },
      { label: 'Cutoff', ccNum: 74, minVal: 0, maxVal: 127, defaultVal: 64, bipolar: false },
      { label: 'Reverb', ccNum: 91, minVal: 0, maxVal: 127, defaultVal: 20, bipolar: false },
    ],
    pads: makeDefaultPads(9),
  };
}

export function createInitialPresets(): MidiPresetSlot[] {
  return Array.from({ length: 8 }, (_, i) => createFactoryPreset(i));
}
