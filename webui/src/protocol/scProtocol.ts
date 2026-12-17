/* Exact JS mirror of firmware/common/include/sc_protocol.h */

export const SC_PROTO_VERSION = 1;
export const SC_PPQN = 480;
export const SC_TICKS_PER_16TH = 120;

export const SC_MSG = {
  HELLO: 0x01,
  STATUS_SNAPSHOT: 0x04,
  LIVE_MIDI: 0x10,
  MIDI_PANIC: 0x12,
  TRANSPORT_PLAY: 0x30,
  TRANSPORT_STOP: 0x31,
  TRANSPORT_CONT: 0x32,
  RECORD_ARM: 0x33,
  SET_BPM: 0x34,
  TAP_TEMPO: 0x35,
  PLAYHEAD_TICK: 0x36,
  TRACK_CONFIG: 0x50,
  NOTE_UPSERT: 0x51,
  NOTE_DELETE: 0x52,
  CC_POINT_SET: 0x53,
  PATTERN_SELECT: 0x54,
  PATTERN_CLEAR: 0x55,
  MUTE_SOLO: 0x56,
  EUCLIDEAN_GEN: 0x57,
  LFO_CONFIG: 0x58,
  PRESET_GET: 0x80,
  PRESET_SET: 0x81,
  PRESET_RESET: 0x82,
} as const;

export function crc16(data: Uint8Array, len: number): number {
  let crc = 0xffff;
  for (let i = 0; i < len; i++) {
    crc ^= data[i] << 8;
    for (let b = 0; b < 8; b++) {
      crc = (crc & 0x8000) ? (((crc << 1) ^ 0x1021) & 0xffff) : ((crc << 1) & 0xffff);
    }
  }
  return crc;
}

let txSeq = 0;

export function encodeFrame(type: number, payload?: Uint8Array): Uint8Array {
  const plen = payload ? payload.length : 0;
  const buf = new Uint8Array(8 + plen + 2);
  const view = new DataView(buf.buffer);
  buf[0] = 0x53; // 'S'
  buf[1] = 0x43; // 'C'
  buf[2] = SC_PROTO_VERSION;
  buf[3] = type & 0xff;
  view.setUint16(4, (txSeq++) & 0xffff, true);
  view.setUint16(6, plen, true);
  if (payload && plen > 0) {
    buf.set(payload, 8);
  }
  const c = crc16(buf, 8 + plen);
  buf[8 + plen] = c & 0xff;
  buf[8 + plen + 1] = (c >> 8) & 0xff;
  return buf;
}

export function makeUsbMidi3B(status: number, d1: number, d2: number, cable = 0): Uint8Array {
  const cin = (status >> 4) & 0x0f;
  return new Uint8Array([((cable & 0x0f) << 4) | cin, status & 0xff, d1 & 0x7f, d2 & 0x7f]);
}

export interface PlayheadStatus {
  tick: number;
  bpm: number;
  patternIdx: number;
  playing: boolean;
  recording: boolean;
  usbConnected: boolean;
  activePresetSlot: number;
}

export function decodePlayhead(payload: Uint8Array): PlayheadStatus | null {
  if (payload.length < 12) return null;
  const v = new DataView(payload.buffer, payload.byteOffset, payload.byteLength);
  return {
    tick: v.getUint32(0, true),
    bpm: v.getUint16(4, true) / 10,
    patternIdx: payload[6],
    playing: payload[7] !== 0,
    recording: payload[8] !== 0,
    usbConnected: payload[9] !== 0,
    activePresetSlot: payload[10],
  };
}

export class SynthCtrlTransport {
  private ws: WebSocket | null = null;
  private reconnectTimer: number | null = null;
  public connected = false;
  public onStatus?: (st: PlayheadStatus) => void;
  public onConnectionChange?: (ok: boolean) => void;

  connect(): void {
    if (typeof window === 'undefined') return;
    const proto = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
    const url = `${proto}//${window.location.host}/ws`;
    try {
      this.ws = new WebSocket(url);
      this.ws.binaryType = 'arraybuffer';
      this.ws.onopen = () => {
        this.connected = true;
        this.onConnectionChange?.(true);
      };
      this.ws.onclose = () => {
        this.connected = false;
        this.onConnectionChange?.(false);
        this.scheduleReconnect();
      };
      this.ws.onerror = () => {
        this.ws?.close();
      };
      this.ws.onmessage = (ev) => {
        if (!(ev.data instanceof ArrayBuffer)) return;
        const buf = new Uint8Array(ev.data);
        if (buf.length < 10 || buf[0] !== 0x53 || buf[1] !== 0x43) return;
        const type = buf[3];
        const plen = buf[6] | (buf[7] << 8);
        if (buf.length !== 10 + plen) return;
        const payload = buf.subarray(8, 8 + plen);
        if (type === SC_MSG.PLAYHEAD_TICK) {
          const st = decodePlayhead(payload);
          if (st) this.onStatus?.(st);
        }
      };
    } catch {
      this.scheduleReconnect();
    }
  }

  private scheduleReconnect(): void {
    if (this.reconnectTimer !== null) return;
    this.reconnectTimer = window.setTimeout(() => {
      this.reconnectTimer = null;
      this.connect();
    }, 2500);
  }

  send(type: number, payload?: Uint8Array): void {
    if (!this.ws || this.ws.readyState !== WebSocket.OPEN) return;
    this.ws.send(encodeFrame(type, payload));
  }

  sendLiveNote(ch: number, note: number, vel: number, on = true): void {
    const status = (on ? 0x90 : 0x80) | (ch & 0x0f);
    this.send(SC_MSG.LIVE_MIDI, makeUsbMidi3B(status, note, vel));
  }

  sendLiveCC(ch: number, cc: number, val: number): void {
    const status = 0xb0 | (ch & 0x0f);
    this.send(SC_MSG.LIVE_MIDI, makeUsbMidi3B(status, cc, val));
  }
}

/* Optional lightweight Web Audio preview for offline browser testing */
let audioCtx: AudioContext | null = null;
export function previewNoteAudio(pitch: number, velocity: number, isDrum = false): void {
  try {
    if (!audioCtx) audioCtx = new AudioContext();
    if (audioCtx.state === 'suspended') audioCtx.resume();
    const now = audioCtx.currentTime;
    const osc = audioCtx.createOscillator();
    const gain = audioCtx.createGain();
    const amp = Math.max(0.03, (velocity / 127) * 0.14);

    if (isDrum) {
      osc.type = pitch <= 37 ? 'sine' : 'triangle';
      const base = pitch <= 37 ? 130 : 220 + (pitch % 12) * 55;
      osc.frequency.setValueAtTime(base, now);
      osc.frequency.exponentialRampToValueAtTime(38, now + 0.11);
      gain.gain.setValueAtTime(amp, now);
      gain.gain.exponentialRampToValueAtTime(0.001, now + 0.13);
      osc.connect(gain).connect(audioCtx.destination);
      osc.start(now);
      osc.stop(now + 0.14);
    } else {
      osc.type = 'sawtooth';
      const freq = 440 * Math.pow(2, (pitch - 69) / 12);
      osc.frequency.setValueAtTime(freq, now);
      gain.gain.setValueAtTime(amp, now);
      gain.gain.exponentialRampToValueAtTime(0.001, now + 0.22);
      osc.connect(gain).connect(audioCtx.destination);
      osc.start(now);
      osc.stop(now + 0.24);
    }
  } catch {
    /* ignore audio policy errors */
  }
}
