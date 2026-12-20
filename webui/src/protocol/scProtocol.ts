/* Exact JS mirror of firmware/common/include/sc_protocol.h */

export const SC_PROTO_VERSION = 1;
export const SC_PPQN = 480;
export const SC_TICKS_PER_16TH = 120;

export const SC_MSG = {
  HELLO: 0x01,
  STATUS_SNAPSHOT: 0x04,
  LIVE_MIDI: 0x10,
  MIDI_PANIC: 0x12,
  SYSEX_RX: 0x13,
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
  SONG_CONFIG: 0x59,
  PRESET_GET: 0x80,
  PRESET_SET: 0x81,
  PRESET_RESET: 0x82,
  PROJECT_SAVE: 0x83,
  PROJECT_LOAD: 0x84,
  SD_WRITE_BEGIN: 0x85,
  SD_WRITE_CHUNK: 0x86,
  SD_WRITE_END: 0x87,
  SD_LIST_REQ: 0x88,
  SD_LIST_RESP: 0x89,
  SD_READ_REQ: 0x8a,
  SD_READ_NEXT: 0x8b,
  SD_READ_DATA: 0x8c,
  FM1_FLASH_START: 0x8d,
  FM1_FLASH_STATUS: 0x8e,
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
  sdPresent: boolean;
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
    sdPresent: payload[11] !== 0,
  };
}

export interface Fm1FlashStatus {
  state: number; // 0=idle, 1=running, 2=done, 3=error
  pct: number;   // 0..100
  msg: string;
}

export class SynthCtrlTransport {
  private ws: WebSocket | null = null;
  private reconnectTimer: number | null = null;
  public connected = false;
  public onStatus?: (st: PlayheadStatus) => void;
  public onConnectionChange?: (ok: boolean) => void;
  public onSysExPacket?: (usbMidiPkts: Uint8Array) => void;
  public onSdList?: (files: string[]) => void;
  public onFm1FlashStatus?: (st: Fm1FlashStatus) => void;
  private sdReadWaiter: ((chunk: Uint8Array) => void) | null = null;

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
        } else if (type === SC_MSG.SYSEX_RX) {
          this.onSysExPacket?.(payload);
        } else if (type === SC_MSG.SD_LIST_RESP) {
          const text = new TextDecoder().decode(payload);
          const files = text.split('\n').map((s) => s.trim()).filter(Boolean);
          this.onSdList?.(files);
        } else if (type === SC_MSG.SD_READ_DATA) {
          const w = this.sdReadWaiter;
          this.sdReadWaiter = null;
          if (w) w(new Uint8Array(payload));
        } else if (type === SC_MSG.FM1_FLASH_STATUS && payload.length >= 3) {
          const state = payload[0];
          const pct = payload[1];
          let end = 2;
          while (end < payload.length && payload[end] !== 0) end++;
          const msg = new TextDecoder().decode(payload.subarray(2, end));
          this.onFm1FlashStatus?.({ state, pct, msg });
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

  /** Encode a complete F0..F7 SysEx message into 4-byte USB-MIDI 1.0 packets and transmit to P4. */
  sendSysEx(sysex: Uint8Array): void {
    const n = sysex.length;
    if (n < 2) return;
    const out = new Uint8Array(Math.ceil(n / 3) * 4);
    const body = Math.floor((n - 1) / 3) * 3;
    let o = 0;
    for (let i = 0; i < body; i += 3) {
      out[o++] = 0x04; // CIN: SysEx start/continue (3 bytes)
      out[o++] = sysex[i];
      out[o++] = sysex[i + 1];
      out[o++] = sysex[i + 2];
    }
    const left = n - body;
    out[o++] = 0x04 + left; // CIN 5 (1 byte), 6 (2 bytes), 7 (3 bytes)
    for (let k = 0; k < left; k++) {
      out[o++] = sysex[body + k];
    }
    // Split into <= 960-byte frames (multiple of 4) so large SysEx replies stay within SC_PROTO_MAX_PAYLOAD
    for (let off = 0; off < out.length; off += 960) {
      this.send(SC_MSG.LIVE_MIDI, out.subarray(off, Math.min(out.length, off + 960)));
    }
  }

  /** Trigger native ESP32-P4 PSRAM -> USB Host MIDI flashing from /sdcard/fm1/<filename>. */
  startNativeFm1Flash(filename: string): void {
    const safeName = filename.replace(/[^a-zA-Z0-9._-]/g, '_').slice(0, 90);
    const nameBytes = new TextEncoder().encode(safeName + '\0');
    this.send(SC_MSG.FM1_FLASH_START, nameBytes);
  }

  /** Save a file (.fwsc or .bin backup) to /sdcard/fm1/<filename> on the ESP32-P4 MicroSD card. */
  async saveFileToSd(filename: string, bytes: Uint8Array, onProgress?: (pct: number) => void): Promise<void> {
    const safeName = filename.replace(/[^a-zA-Z0-9._-]/g, '_').slice(0, 90);
    const nameBytes = new TextEncoder().encode(safeName + '\0');
    this.send(SC_MSG.SD_WRITE_BEGIN, nameBytes);
    const chunkSz = 960;
    for (let off = 0; off < bytes.length; off += chunkSz) {
      const end = Math.min(bytes.length, off + chunkSz);
      this.send(SC_MSG.SD_WRITE_CHUNK, bytes.subarray(off, end));
      if (onProgress) onProgress(Math.min(99, Math.round((end / bytes.length) * 100)));
      await new Promise((r) => setTimeout(r, 8));
    }
    this.send(SC_MSG.SD_WRITE_END);
    // Allow ESP32-P4 to drain SDIO and flush/fclose the file on MicroSD before SysEx flashing begins
    await new Promise((r) => setTimeout(r, 450));
    if (onProgress) onProgress(100);
  }

  /** Read a previously saved file from /sdcard/fm1/<filename> on the ESP32-P4 MicroSD card. */
  async readFileFromSd(filename: string, onProgress?: (bytesRead: number) => void): Promise<Uint8Array> {
    if (!this.connected) throw new Error('Not connected to SynthCtrl');
    const safeName = filename.replace(/[^a-zA-Z0-9._-]/g, '_').slice(0, 90);
    const nameBytes = new TextEncoder().encode(safeName + '\0');

    const waitChunk = (): Promise<Uint8Array> =>
      new Promise((resolve, reject) => {
        const timer = window.setTimeout(() => {
          this.sdReadWaiter = null;
          reject(new Error(`Timed out reading ${safeName} from MicroSD`));
        }, 3000);
        this.sdReadWaiter = (chunk) => {
          window.clearTimeout(timer);
          resolve(chunk);
        };
      });

    const chunks: Uint8Array[] = [];
    let total = 0;
    let p = waitChunk();
    this.send(SC_MSG.SD_READ_REQ, nameBytes);

    for (;;) {
      const chunk = await p;
      if (chunk.length === 0) break;
      chunks.push(chunk);
      total += chunk.length;
      if (onProgress) onProgress(total);
      if (total > 2 * 1024 * 1024) throw new Error('SD file exceeds 2 MB limit');
      p = waitChunk();
      this.send(SC_MSG.SD_READ_NEXT);
    }

    if (total === 0) throw new Error(`File "${safeName}" could not be read from MicroSD`);
    const out = new Uint8Array(total);
    let off = 0;
    for (const c of chunks) {
      out.set(c, off);
      off += c.length;
    }
    return out;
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
