/*
 * Clean-room TypeScript implementation of the M-VAVE FM-1 (JieLi AC791N)
 * USB-MIDI SysEx firmware update wire protocol and .fwsc package parser.
 * Communicates over SynthCtrl's WebSocket <-> C6 <-> SDIO <-> P4 USB Host SysEx tunnel
 * (works on any browser, including iOS Safari & Firefox, with no Web MIDI required).
 */

import { SynthCtrlTransport } from './scProtocol';

export const FM1_CMD_ACK = 0;
export const FM1_CMD_IDENTITY = 17;
export const FM1_CMD_MBOOT_INFO = 0x12;
export const FM1_CMD_MBOOT_READ = 0x23;
export const FM1_CMD_READ = 48;

const FM1_KICK = new Uint8Array([0xf0, 0x22, 0x24, 0x35, 0x7f, 0xf7]);
export const FM1_DOWNLOAD_MODE = new Uint8Array([0xf0, 0x22, 0x24, 0x35, 0x7d, 0xf7]);
export const FM1_RESTART = new Uint8Array([0xf0, 0x22, 0x24, 0x35, 0x7e, 0xf7]);

export interface MbootInfo {
  protocol: number;
  kind: 'bootloader' | 'ram-stage';
  flags: number;
  chipKey: number;
  capacity: number;
  jedecId: number;
  uniqueIdHex: string;
  version: string;
}
const FINISH_STAGE1 = 0xe0000000;
const FINISH_STAGE2 = 0xf0000000;
const SUCCESS_BYTES = new Uint8Array([0x73, 0x75, 0x63, 0x63, 0x65, 0x73, 0x73, 0x00]); // "success\0"

const ROWS = 20;
const ROW_DATA = 47;
const ROW_SIZE = 48;
const HEAD_IMAGE = ROWS * ROW_DATA; // 940
const HEAD_FILE = ROWS * ROW_SIZE;  // 960

function crc16Xmodem(data: Uint8Array, start = 0, end = data.length): number {
  let crc = 0;
  for (let i = start; i < end; i++) {
    crc ^= data[i] << 8;
    for (let b = 0; b < 8; b++) {
      crc = (crc & 0x8000) ? (((crc << 1) ^ 0x1021) & 0xffff) : ((crc << 1) & 0xffff);
    }
  }
  return crc;
}

function lfsrDecode(src: Uint8Array, key = 0xffff): Uint8Array {
  const out = new Uint8Array(src.length);
  let k = key;
  for (let i = 0; i < src.length; i++) {
    out[i] = src[i] ^ (k & 0xff);
    k = ((k << 1) ^ ((k & 0x8000) ? 0x1021 : 0)) & 0xffff;
  }
  return out;
}

function pack7(raw: Uint8Array): Uint8Array {
  const out = new Uint8Array(Math.floor((raw.length * 8 + 6) / 7));
  let bits = 0;
  let value = 0;
  let o = 0;
  for (let i = 0; i < raw.length; i++) {
    value |= raw[i] << bits;
    bits += 8;
    while (bits >= 7) {
      out[o++] = value & 0x7f;
      value >>= 7;
      bits -= 7;
    }
  }
  if (bits > 0) out[o++] = value & 0x7f;
  return out;
}

export function buildFm1Frame(cmd: number, payload: Uint8Array = new Uint8Array(0)): Uint8Array {
  const n = payload.length;
  const raw = new Uint8Array(n + 7);
  raw[0] = 0x00;
  raw[1] = 0x59;
  raw[2] = cmd & 0xff;
  raw[3] = n & 0xff;
  raw[4] = (n >> 8) & 0xff;
  raw[5] = 0x00;
  raw.set(payload, 6);
  let sum = 0;
  for (let i = 0; i < n; i++) sum += payload[i];
  raw[6 + n] = (~sum) & 0xff;

  const packed = pack7(raw);
  const sysex = new Uint8Array(packed.length + 2);
  sysex[0] = 0xf0;
  sysex.set(packed, 1);
  sysex[sysex.length - 1] = 0xf7;
  return sysex;
}

export function parseFm1Frame(sysex: Uint8Array): { cmd: number; data: Uint8Array } | null {
  const n = sysex.length;
  if (n < 10 || sysex[0] !== 0xf0 || sysex[n - 1] !== 0xf7) return null;
  const raw: number[] = [];
  let bits = 0;
  let value = 0;
  for (let i = 1; i < n - 1; i++) {
    const b = sysex[i];
    if (b > 0x7f) return null;
    value |= b << bits;
    bits += 7;
    while (bits >= 8) {
      raw.push(value & 0xff);
      value >>= 8;
      bits -= 8;
    }
  }
  if (bits >= 7 || value !== 0 || raw.length < 7) return null;
  if (raw[0] !== 0x00 || raw[1] !== 0x59) return null;
  const plen = raw[3] | (raw[4] << 8) | (raw[5] << 16);
  if (plen !== raw.length - 7) return null;
  let sum = 0;
  for (let i = 6; i < raw.length; i++) sum += raw[i];
  if ((sum & 0xff) !== 0xff) return null;
  return { cmd: raw[2], data: new Uint8Array(raw.slice(6, raw.length - 1)) };
}

export function parseIdentityString(data: Uint8Array): string | null {
  if (data.length !== 27) return null;
  let s = '';
  for (let i = 0; i < data.length; i++) {
    if (data[i] === 0) break;
    if (data[i] < 0x20 || data[i] > 0x7e) return null;
    s += String.fromCharCode(data[i]);
  }
  return s.length > 0 ? s : null;
}

export function isFm1Identity(id: string): boolean {
  const up = id.toUpperCase();
  return up.startsWith('FM-1_') || up.startsWith('FM1_') || up.startsWith('OTA-FM-1_') || up.startsWith('OTA-FM1');
}

/** Parse m-bootloader command 0x12 response body (SPEC §11.6). */
export function parseMbootInfo(data: Uint8Array): MbootInfo | null {
  if (data.length < 29) return null;
  // Magic "MBOOT"
  if (data[0] !== 0x4d || data[1] !== 0x42 || data[2] !== 0x4f || data[3] !== 0x4f || data[4] !== 0x54) {
    return null;
  }
  const protocol = data[5];
  if (protocol !== 1) return null;
  const kindByte = data[6];
  if (kindByte !== 1 && kindByte !== 2) return null;
  const dv = new DataView(data.buffer, data.byteOffset, data.byteLength);
  const flags = data[7];
  const chipKey = dv.getUint16(8, true);
  const capacity = dv.getUint32(10, true);
  const jedecId = dv.getUint32(14, true);
  let uniqueIdHex = '';
  for (let i = 18; i < 26; i++) {
    uniqueIdHex += data[i].toString(16).padStart(2, '0');
  }
  let version = '';
  for (let i = 28; i < data.length && data[i] !== 0; i++) {
    if (data[i] >= 0x20 && data[i] <= 0x7e) version += String.fromCharCode(data[i]);
  }
  if (capacity === 0 || capacity > 16 * 1024 * 1024) return null;
  return {
    protocol,
    kind: kindByte === 2 ? 'ram-stage' : 'bootloader',
    flags,
    chipKey,
    capacity,
    jedecId,
    uniqueIdHex,
    version: version || 'unknown',
  };
}

export class FwscPackage {
  public readonly product: string;
  public readonly image: Uint8Array;

  constructor(fileBytes: Uint8Array) {
    if (fileBytes.length < HEAD_FILE + 64 || fileBytes.length > 2 * 1024 * 1024) {
      throw new Error('Invalid .fwsc package size');
    }
    const imageLen = fileBytes.length - ROWS;
    const image = new Uint8Array(imageLen);
    let product = '';
    let ended = false;

    for (let i = 0; i < ROWS; i++) {
      const srcOff = i * ROW_SIZE;
      image.set(fileBytes.subarray(srcOff, srcOff + ROW_DATA), i * ROW_DATA);
      const marker = fileBytes[srcOff + ROW_DATA];
      if (marker === 125) {
        ended = true;
      } else {
        const ch = (marker - i - 1) & 0xff;
        if (ended || ch < 32 || ch > 126) {
          throw new Error('Invalid .fwsc product marker');
        }
        product += String.fromCharCode(ch);
      }
    }
    image.set(fileBytes.subarray(HEAD_FILE), HEAD_IMAGE);

    // Verify 64-byte LFSR-decoded AC791N header
    const hdr = lfsrDecode(image.subarray(0, 64));
    const dv = new DataView(hdr.buffer, hdr.byteOffset, hdr.byteLength);
    const hdrCrc = dv.getUint16(0, true);
    const hdrImgLen = dv.getUint32(4, true);
    if (hdrCrc !== crc16Xmodem(hdr, 2, 64) || hdrImgLen !== imageLen) {
      throw new Error('.fwsc header CRC or length mismatch');
    }
    let chip = '';
    for (let i = 16; i < 32 && hdr[i] !== 0; i++) chip += String.fromCharCode(hdr[i]);
    if (chip !== 'AC791N') {
      throw new Error(`Unsupported chip type "${chip}" (expected AC791N)`);
    }

    this.product = product;
    this.image = image;
  }
}

export async function verifySha256(bytes: Uint8Array, expectedHex: string): Promise<boolean> {
  if (!expectedHex || typeof crypto === 'undefined' || !crypto.subtle) return true;
  const copy = new Uint8Array(bytes.byteLength);
  copy.set(bytes);
  const digest = await crypto.subtle.digest('SHA-256', copy.buffer);
  const actual = Array.from(new Uint8Array(digest))
    .map((b) => b.toString(16).padStart(2, '0'))
    .join('');
  return actual.toLowerCase() === expectedHex.toLowerCase();
}

export class Fm1SysExSession {
  private partial: number[] = [];
  private inbox: Uint8Array[] = [];
  private waiters: Array<(msg: Uint8Array) => void> = [];

  constructor(private readonly transport: SynthCtrlTransport) {}

  /** Feed incoming 4-byte USB-MIDI SysEx packets from SC_MSG_SYSEX_RX. */
  feedUsbMidi(pkts: Uint8Array): void {
    for (let i = 0; i + 3 < pkts.length; i += 4) {
      const cin = pkts[i] & 0x0f;
      if (cin === 0x04) {
        if (pkts[i + 1] === 0xf0) this.partial = [];
        this.partial.push(pkts[i + 1], pkts[i + 2], pkts[i + 3]);
      } else if ((cin === 0x05 || cin === 0x06 || cin === 0x07) && this.partial.length > 0) {
        const count = cin - 0x04;
        for (let k = 0; k < count; k++) this.partial.push(pkts[i + 1 + k]);
        if (this.partial[this.partial.length - 1] === 0xf7) {
          const msg = new Uint8Array(this.partial);
          this.partial = [];
          const w = this.waiters.shift();
          if (w) w(msg);
          else this.inbox.push(msg);
        } else {
          this.partial = [];
        }
      }
    }
  }

  private recv(timeoutMs: number): Promise<Uint8Array | null> {
    if (this.inbox.length > 0) return Promise.resolve(this.inbox.shift()!);
    return new Promise((resolve) => {
      const timer = window.setTimeout(() => {
        const idx = this.waiters.indexOf(onMsg);
        if (idx >= 0) this.waiters.splice(idx, 1);
        resolve(null);
      }, timeoutMs);
      const onMsg = (msg: Uint8Array) => {
        window.clearTimeout(timer);
        resolve(msg);
      };
      this.waiters.push(onMsg);
    });
  }

  async probeIdentity(timeoutMs = 900, retries = 3): Promise<string | null> {
    if (!this.transport.connected) return null;
    for (let attempt = 0; attempt < retries; attempt++) {
      this.inbox = [];
      this.transport.sendSysEx(buildFm1Frame(FM1_CMD_IDENTITY));
      const reply = await this.recv(timeoutMs);
      if (reply) {
        const parsed = parseFm1Frame(reply);
        if (parsed) {
          const id = parseIdentityString(parsed.data);
          if (id && isFm1Identity(id)) return id;
        }
      }
      if (attempt + 1 < retries) {
        await new Promise((r) => setTimeout(r, 250));
      }
    }
    return null;
  }

  /** Probe m-bootloader MIDI mode info (command 0x12). Must be verified before issuing 0x23 reads. */
  async probeMbootInfo(timeoutMs = 600): Promise<MbootInfo | null> {
    if (!this.transport.connected) return null;
    this.inbox = [];
    this.transport.sendSysEx(buildFm1Frame(FM1_CMD_MBOOT_INFO));
    const reply = await this.recv(timeoutMs);
    if (!reply) return null;
    const parsed = parseFm1Frame(reply);
    if (!parsed || parsed.cmd !== FM1_CMD_MBOOT_INFO) return null;
    return parseMbootInfo(parsed.data);
  }

  /** Read entire SPI flash via m-bootloader command 0x23 (requires verified MbootInfo). */
  async backupFlash(
    info: MbootInfo,
    onProgress: (phase: string, pct: number) => void
  ): Promise<Uint8Array> {
    if (!this.transport.connected) throw new Error('Not connected to SynthCtrl');
    const out = new Uint8Array(info.capacity);
    const chunkSize = 512; // Fits within SC_PROTO_MAX_PAYLOAD (1024 B) & SC_MIDI_RING_CAP (512 pkts)
    const req = new Uint8Array(8);
    const reqDv = new DataView(req.buffer);

    for (let addr = 0; addr < info.capacity; addr += chunkSize) {
      const count = Math.min(chunkSize, info.capacity - addr);
      req[0] = 0x00; // provider 0: SPI flash
      reqDv.setUint32(1, addr, true);
      req[5] = count & 0xff;
      req[6] = (count >> 8) & 0xff;
      req[7] = (count >> 16) & 0xff;

      let got = false;
      for (let attempt = 0; attempt < 3 && !got; attempt++) {
        this.inbox = [];
        this.transport.sendSysEx(buildFm1Frame(FM1_CMD_MBOOT_READ, req));
        const reply = await this.recv(1500);
        if (!reply) continue;
        const parsed = parseFm1Frame(reply);
        if (!parsed || parsed.cmd !== FM1_CMD_MBOOT_READ || parsed.data.length !== 8 + count) continue;
        const repDv = new DataView(parsed.data.buffer, parsed.data.byteOffset, 8);
        const repAddr = repDv.getUint32(1, true);
        const repCnt = parsed.data[5] | (parsed.data[6] << 8) | (parsed.data[7] << 16);
        if (parsed.data[0] !== 0 || repAddr !== addr || repCnt !== count) continue;
        out.set(parsed.data.subarray(8, 8 + count), addr);
        got = true;
      }
      if (!got) {
        throw new Error(`Flash read timed out at 0x${addr.toString(16)}`);
      }
      const done = addr + count;
      const pct = Math.min(99, Math.round((done / info.capacity) * 100));
      onProgress(`Reading FM-1 flash (${Math.round(done / 1024)} / ${Math.round(info.capacity / 1024)} KB)...`, pct);
    }
    onProgress('Flash read complete', 100);
    return out;
  }

  private async serveStage(
    pkg: FwscPackage,
    finishAddr: number,
    phaseLabel: string,
    onProgress: (phase: string, pct: number) => void,
    twoPass = false
  ): Promise<void> {
    const idleTimeout = finishAddr === FINISH_STAGE1 ? 10000 : 20000;
    let maxAddr = 0;
    let pass = 1;
    let pass2Bytes = 0;

    for (;;) {
      const msg = await this.recv(idleTimeout);
      if (!msg) throw new Error(`Timed out waiting for FM-1 during "${phaseLabel}"`);
      const parsed = parseFm1Frame(msg);
      if (!parsed || parsed.cmd !== FM1_CMD_READ || parsed.data.length !== 8) continue;

      const dv = new DataView(parsed.data.buffer, parsed.data.byteOffset, 8);
      const address = dv.getUint32(1, true);
      const nbytes = parsed.data[5] | (parsed.data[6] << 8) | (parsed.data[7] << 16);

      if (address === finishAddr) {
        const rep = new Uint8Array(8 + SUCCESS_BYTES.length);
        rep.set(parsed.data, 0);
        rep.set(SUCCESS_BYTES, 8);
        this.transport.sendSysEx(buildFm1Frame(FM1_CMD_READ, rep));
        onProgress(phaseLabel, 100);
        return;
      }

      if (address + nbytes > pkg.image.length) {
        throw new Error(`FM-1 requested out-of-range offset 0x${address.toString(16)}`);
      }
      const rep = new Uint8Array(8 + nbytes);
      rep.set(parsed.data, 0);
      rep.set(pkg.image.subarray(address, address + nbytes), 8);
      this.transport.sendSysEx(buildFm1Frame(FM1_CMD_READ, rep));

      if (twoPass) {
        // m-bootloader reads flash.bin twice: pass 1 checks CRCs, pass 2 writes & verifies sectors
        if (pass === 1 && maxAddr > 0x10000 && address + 0x8000 < maxAddr) {
          pass = 2;
        }
        if (pass === 1) {
          if (address + nbytes > maxAddr) maxAddr = address + nbytes;
          const pct = Math.min(49, Math.round((maxAddr / pkg.image.length) * 50));
          onProgress('Verifying package on FM-1 (pass 1/2 — nothing erased yet)...', pct);
        } else {
          pass2Bytes += nbytes;
          const pct = Math.min(99, 50 + Math.round((pass2Bytes / pkg.image.length) * 50));
          onProgress('Writing & verifying flash on FM-1 (pass 2/2)...', pct);
        }
      } else {
        if (address + nbytes > maxAddr) maxAddr = address + nbytes;
        const pct = Math.min(99, Math.round((maxAddr / pkg.image.length) * 100));
        onProgress(phaseLabel, pct);
      }
    }
  }

  async flashPackage(
    pkg: FwscPackage,
    onProgress: (phase: string, pct: number) => void,
    knownMboot?: boolean
  ): Promise<string | null> {
    onProgress('Checking FM-1 identity...', 0);
    const curId = await this.probeIdentity(1200);
    if (!curId) throw new Error('M-VAVE FM-1 did not answer identity query over USB Host MIDI');

    const alreadyLoader = curId.toLowerCase().startsWith('ota-');
    let isMboot = Boolean(knownMboot);
    if (alreadyLoader && knownMboot === undefined) {
      isMboot = (await this.probeMbootInfo(500)) !== null;
    }

    if (!alreadyLoader) {
      onProgress('Staging OTA loader...', 0);
      this.transport.sendSysEx(FM1_KICK);
      await this.serveStage(pkg, FINISH_STAGE1, 'Staging OTA loader', onProgress);

      onProgress('Waiting for FM-1 OTA loader...', 0);
      let loaderFound = false;
      for (let i = 0; i < 20; i++) {
        await new Promise((r) => setTimeout(r, 400));
        const id = await this.probeIdentity(600);
        if (id && id.toLowerCase().startsWith('ota-')) {
          loaderFound = true;
          isMboot = (await this.probeMbootInfo(400)) !== null;
          break;
        }
      }
      if (!loaderFound) throw new Error('FM-1 OTA loader did not respond after Stage 1');
    }

    onProgress(isMboot ? 'Verifying package on FM-1 (pass 1/2)...' : 'Writing firmware to FM-1...', 0);
    this.transport.sendSysEx(FM1_KICK);
    await this.serveStage(pkg, FINISH_STAGE2, 'Writing firmware to FM-1', onProgress, isMboot);

    onProgress('Rebooting FM-1...', 100);
    for (let i = 0; i < 15; i++) {
      await new Promise((r) => setTimeout(r, 500));
      const newId = await this.probeIdentity(600);
      if (newId && !newId.toLowerCase().startsWith('ota-')) return newId;
    }
    return null;
  }
}
