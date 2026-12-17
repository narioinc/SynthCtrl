import { createInitialPresets, MidiPresetSlot } from './presets';

export type TrackViewMode = 'pianoroll' | 'pads';
export type AppTab = 'sequencer' | 'presets' | 'mixer' | 'fm1hub' | 'firmware';

export interface NoteEvent {
  id: string;
  startStep: number; // fractional step (0..lengthSteps)
  lengthSteps: number; // gate in 16th steps (e.g. 0.5, 1, 2, 4)
  pitch: number; // 0..127
  velocity: number; // 1..127
  probability: number; // 0..100
  ratchet: number; // 1..8
  microOffset: number; // -60..+60 ticks
  condition: string;
}

export type LfoWave = 0 | 1 | 2 | 3 | 4 | 5; // Off, Sine, Tri, Saw, Square, S&H

export interface LfoConfig {
  enabled: boolean;
  wave: LfoWave;
  ccNum: number;
  depth: number;       // 0..63
  offset: number;      // 0..127
  periodTicks: number; // e.g. 480=1/4, 960=1/2, 1920=1bar, 3840=2bar, 7680=4bar
}

export interface CcLaneState {
  ccNum: number;
  interpolate: boolean;
  steps: (number | null)[]; // length up to 64
}

export interface TrackState {
  id: number; // 0..7
  name: string;
  midiChannel: number; // 0..15 (Ch 1..16)
  viewMode: TrackViewMode;
  muted: boolean;
  solo: boolean;
  lengthSteps: number; // 1..64
  clkDiv: string;
  swing: number; // 50..75
  program: number; // -1 = none
  bankMsb: number;
  notes: NoteEvent[];
  ccValues: Record<number, number>;
  ccLanes: CcLaneState[]; // up to 4 simultaneous lanes (matches SC_MAX_CC_LANES)
  lfos: [LfoConfig, LfoConfig];
}

export interface SongRow {
  id: string;
  patternIdx: number;
  repeats: number;
  muteMask: number;
}

export interface AppState {
  activeTab: AppTab;
  activeTrack: number;
  activePresetSlot: number;
  activePattern: number;
  queuedPattern: number | null;
  songMode: boolean;
  bpm: number;
  playing: boolean;
  recording: boolean;
  fillActive: boolean;
  currentStep: number;
  scaleRoot: number;
  scaleName: string;
  wsConnected: boolean;
  usbConnected: boolean;
  sdPresent: boolean;
  audioPreview: boolean;
  tracks: TrackState[];
  patterns: TrackState[][];
  presets: MidiPresetSlot[];
  songRows: SongRow[];
}

export const SCALES: Record<string, number[]> = {
  Chromatic: [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11],
  Major: [0, 2, 4, 5, 7, 9, 11],
  Minor: [0, 2, 3, 5, 7, 8, 10],
  Dorian: [0, 2, 3, 5, 7, 9, 10],
  Phrygian: [0, 1, 3, 5, 7, 8, 10],
  PentMinor: [0, 3, 5, 7, 10],
  PentMajor: [0, 2, 4, 7, 9],
  Blues: [0, 3, 5, 6, 7, 10],
};

export const NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];

let uidCounter = 1;
export function nextUid(): string {
  return `n_${uidCounter++}`;
}

export function createInitialState(): AppState {
  const presets = createInitialPresets();
  const trackNames = ['Synth 1', 'Synth 2', 'Synth 3', 'Drums', 'Track 5', 'Track 6', 'Track 7', 'Track 8'];

  const tracks: TrackState[] = Array.from({ length: 8 }, (_, i) => ({
    id: i,
    name: trackNames[i],
    midiChannel: i,
    viewMode: i === 3 ? 'pads' : 'pianoroll',
    muted: false,
    solo: false,
    lengthSteps: 16,
    clkDiv: '1/16',
    swing: 50,
    program: -1,
    bankMsb: -1,
    notes: i === 0
      ? [
          { id: nextUid(), startStep: 0, lengthSteps: 4, pitch: 60, velocity: 105, probability: 100, ratchet: 1, microOffset: 0, condition: 'ALWAYS' },
          { id: nextUid(), startStep: 0, lengthSteps: 4, pitch: 64, velocity: 98, probability: 100, ratchet: 1, microOffset: 0, condition: 'ALWAYS' },
          { id: nextUid(), startStep: 0, lengthSteps: 4, pitch: 67, velocity: 95, probability: 100, ratchet: 1, microOffset: 0, condition: 'ALWAYS' },
          { id: nextUid(), startStep: 8, lengthSteps: 4, pitch: 57, velocity: 102, probability: 100, ratchet: 1, microOffset: 0, condition: 'ALWAYS' },
          { id: nextUid(), startStep: 8, lengthSteps: 4, pitch: 60, velocity: 96, probability: 100, ratchet: 1, microOffset: 0, condition: 'ALWAYS' },
          { id: nextUid(), startStep: 8, lengthSteps: 4, pitch: 64, velocity: 92, probability: 100, ratchet: 1, microOffset: 0, condition: 'ALWAYS' },
        ]
      : i === 3
      ? [
          { id: nextUid(), startStep: 0, lengthSteps: 1, pitch: 36, velocity: 120, probability: 100, ratchet: 1, microOffset: 0, condition: 'ALWAYS' },
          { id: nextUid(), startStep: 4, lengthSteps: 1, pitch: 38, velocity: 112, probability: 100, ratchet: 1, microOffset: 0, condition: 'ALWAYS' },
          { id: nextUid(), startStep: 8, lengthSteps: 1, pitch: 36, velocity: 118, probability: 100, ratchet: 1, microOffset: 0, condition: 'ALWAYS' },
          { id: nextUid(), startStep: 12, lengthSteps: 1, pitch: 38, velocity: 115, probability: 100, ratchet: 1, microOffset: 0, condition: 'ALWAYS' },
          { id: nextUid(), startStep: 2, lengthSteps: 0.5, pitch: 41, velocity: 85, probability: 90, ratchet: 1, microOffset: 0, condition: 'ALWAYS' },
          { id: nextUid(), startStep: 6, lengthSteps: 0.5, pitch: 41, velocity: 85, probability: 90, ratchet: 1, microOffset: 0, condition: 'ALWAYS' },
          { id: nextUid(), startStep: 10, lengthSteps: 0.5, pitch: 41, velocity: 85, probability: 90, ratchet: 1, microOffset: 0, condition: 'ALWAYS' },
          { id: nextUid(), startStep: 14, lengthSteps: 0.5, pitch: 41, velocity: 85, probability: 90, ratchet: 2, microOffset: 0, condition: 'ALWAYS' },
        ]
      : [],
    ccValues: { 0: 0, 1: 0, 7: 100, 10: 64, 16: 64, 17: 64, 18: 64, 19: 64, 20: 64, 21: 64, 22: 64, 23: 64, 74: 64, 91: 32, 94: 0 },
    ccLanes: [
      {
        ccNum: 74, // Universal Filter Cutoff default (works on any USB-MIDI synth)
        interpolate: true,
        steps: Array.from({ length: 16 }, () => null),
      },
    ],
    lfos: [
      { enabled: false, wave: 1, ccNum: 74, depth: 32, offset: 64, periodTicks: 1920 },
      { enabled: false, wave: 2, ccNum: 1,  depth: 24, offset: 32, periodTicks: 3840 },
    ],
  }));

  const cloneTracksEmpty = (): TrackState[] =>
    tracks.map((t) => ({
      ...t,
      notes: [],
      ccValues: { ...t.ccValues },
      ccLanes: t.ccLanes.map((l) => ({ ...l, steps: Array.from({ length: t.lengthSteps }, () => null) })),
      lfos: [{ ...t.lfos[0] }, { ...t.lfos[1] }],
    }));

  const patterns: TrackState[][] = Array.from({ length: 8 }, (_, idx) =>
    idx === 0 ? tracks : cloneTracksEmpty()
  );

  return {
    activeTab: 'sequencer',
    activeTrack: 0,
    activePresetSlot: 0,
    activePattern: 0,
    queuedPattern: null,
    songMode: false,
    bpm: 124.0,
    playing: false,
    recording: false,
    fillActive: false,
    currentStep: 0,
    scaleRoot: 0,
    scaleName: 'Major',
    wsConnected: false,
    usbConnected: false,
    sdPresent: false,
    audioPreview: true,
    tracks,
    patterns,
    presets,
    songRows: [
      { id: 's1', patternIdx: 0, repeats: 4, muteMask: 0 },
      { id: 's2', patternIdx: 1, repeats: 4, muteMask: 0 },
      { id: 's3', patternIdx: 2, repeats: 2, muteMask: 0b00000100 },
    ],
  };
}
