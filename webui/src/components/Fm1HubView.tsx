import { useEffect, useMemo, useState } from 'preact/hooks';
import { Fm1SysExSession, FwscPackage, MbootInfo, verifySha256 } from '../protocol/fm1Flasher';
import { SC_MSG, SynthCtrlTransport } from '../protocol/scProtocol';

interface HubFirmware {
  id: string;
  name: string;
  kind?: string;
  author?: string;
  repo?: string;
  source?: string;
  what?: string;
  version?: string;
  date?: string;
  pkg?: string;
  product?: string;
  size?: number;
  sha256?: string;
  card?: string | null;
  color?: string | null;
  installs?: number;
  stars?: number;
  devices?: string[];
}

interface HubCatalog {
  updated?: string;
  firmwares: HubFirmware[];
}

interface Fm1HubViewProps {
  fm1Identity: string | null;
  wsConnected: boolean;
  sdPresent: boolean;
  sdFiles: string[];
  transport: SynthCtrlTransport | null;
  session: Fm1SysExSession | null;
  onStopPlayback: () => void;
  onIdentityUpdated: (id: string | null) => void;
}

const HUB_BASE = 'https://thefirmwarehub.com';
const CACHE_KEY = 'sc_fmhub_catalog_v1';
const CACHE_TTL_MS = 24 * 60 * 60 * 1000; // Honor CC-BY-4.0: fetch at most once per day

export function Fm1HubView({
  fm1Identity,
  wsConnected,
  sdPresent,
  sdFiles,
  transport,
  session,
  onStopPlayback,
  onIdentityUpdated,
}: Fm1HubViewProps) {
  const [catalog, setCatalog] = useState<HubCatalog | null>(null);
  const [loading, setLoading] = useState(false);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);
  const [query, setQuery] = useState('');
  const [kindFilter, setKindFilter] = useState('all');
  const [sortBy, setSortBy] = useState<'installs' | 'stars' | 'date'>('installs');
  const [limit, setLimit] = useState(36);
  const [flashPhase, setFlashPhase] = useState<string | null>(null);
  const [flashPct, setFlashPct] = useState<number>(0);
  const [mbootInfo, setMbootInfo] = useState<MbootInfo | null>(null);
  const busy = !!flashPhase && flashPct < 100;

  const loadCatalog = async (force = false) => {
    setLoading(true);
    setErrorMsg(null);
    try {
      if (!force) {
        const raw = localStorage.getItem(CACHE_KEY);
        if (raw) {
          const cached = JSON.parse(raw) as { ts: number; data: HubCatalog };
          if (Date.now() - cached.ts < CACHE_TTL_MS && Array.isArray(cached.data?.firmwares)) {
            setCatalog(cached.data);
            setLoading(false);
            return;
          }
        }
      }
      const res = await fetch(`${HUB_BASE}/catalog.json`);
      if (!res.ok) throw new Error(`HTTP ${res.status}`);
      const data = (await res.json()) as HubCatalog;
      setCatalog(data);
      try {
        localStorage.setItem(CACHE_KEY, JSON.stringify({ ts: Date.now(), data }));
      } catch {
        /* ignore quota errors */
      }
    } catch (e) {
      setErrorMsg(`Could not load catalog from The Firmware Hub (${(e as Error).message}). Ensure internet access or flash a local .fwsc file below.`);
    } finally {
      setLoading(false);
    }
  };

  useEffect(() => {
    loadCatalog(false);
    if (wsConnected && sdPresent) {
      transport?.send(SC_MSG.SD_LIST_REQ);
    }
  }, [wsConnected, sdPresent]);

  useEffect(() => {
    let cancelled = false;
    if (wsConnected && session && fm1Identity && fm1Identity.toLowerCase().startsWith('ota-')) {
      session.probeMbootInfo(600).then((info) => {
        if (!cancelled) setMbootInfo(info);
      });
    } else {
      setMbootInfo(null);
    }
    return () => { cancelled = true; };
  }, [wsConnected, session, fm1Identity]);

  const kinds = useMemo(() => {
    if (!catalog) return ['all'];
    const set = new Set<string>();
    for (const fw of catalog.firmwares) {
      if (fw.kind && fw.pkg) set.add(fw.kind);
    }
    return ['all', ...Array.from(set).sort()];
  }, [catalog]);

  const filtered = useMemo(() => {
    if (!catalog) return [];
    const q = query.trim().toLowerCase();
    return catalog.firmwares
      .filter((fw) => {
        if (!fw.pkg) return false;
        if (fw.devices && fw.devices.length > 0 && !fw.devices.includes('m-vave-fm-1')) return false;
        if (kindFilter !== 'all' && fw.kind !== kindFilter) return false;
        if (!q) return true;
        return (
          fw.name.toLowerCase().includes(q) ||
          (fw.author ?? '').toLowerCase().includes(q) ||
          (fw.what ?? '').toLowerCase().includes(q)
        );
      })
      .sort((a, b) => {
        if (sortBy === 'stars') return (b.stars ?? 0) - (a.stars ?? 0);
        if (sortBy === 'date') return (b.date ?? '').localeCompare(a.date ?? '');
        return (b.installs ?? 0) - (a.installs ?? 0);
      });
  }, [catalog, query, kindFilter, sortBy]);

  const startNativeFlash = (filename: string, label: string): Promise<void> => {
    if (!transport) return Promise.reject(new Error('Not connected'));
    return new Promise((resolve, reject) => {
      const prevHandler = transport.onFm1FlashStatus;
      transport.onFm1FlashStatus = (st) => {
        prevHandler?.(st);
        if (st.state === 1) {
          setFlashPhase(st.msg || `Flashing ${label}...`);
          setFlashPct(st.pct);
        } else if (st.state === 2) {
          transport.onFm1FlashStatus = prevHandler;
          setMbootInfo(null);
          setFlashPhase(st.msg || `Flashed "${label}"!`);
          setFlashPct(100);
          session?.probeIdentity(900).then((id) => { if (id) onIdentityUpdated(id); });
          resolve();
        } else if (st.state === 3) {
          transport.onFm1FlashStatus = prevHandler;
          reject(new Error(st.msg || 'Native P4 FM-1 flash failed'));
        }
      };
      setFlashPhase('Starting native ESP32-P4 USB flasher...');
      setFlashPct(0);
      transport.startNativeFm1Flash(filename);
    });
  };

  const runFlash = async (label: string, filename: string, bytes: Uint8Array, expectedSha?: string, alreadyOnSd = false) => {
    if (!sdPresent) {
      setErrorMsg('MicroSD card required! Insert a FAT32 MicroSD card into the ESP32-P4 slot before downloading or flashing firmware images.');
      return;
    }
    if (!session || !transport || !wsConnected) {
      setErrorMsg('Connect to SynthCtrl with an M-VAVE FM-1 plugged into the ESP32-P4 USB Host port to flash.');
      return;
    }
    const promptMsg = alreadyOnSd
      ? `Flash "${label}" natively on ESP32-P4 from /sdcard/fm1/ to your M-VAVE FM-1?\n\nDo NOT unplug USB power until complete.`
      : `Save "${label}" to /sdcard/fm1/ and flash natively on ESP32-P4 to your M-VAVE FM-1?\n\nDo NOT unplug USB power until complete.`;
    if (!window.confirm(promptMsg)) {
      setFlashPhase(null);
      return;
    }
    setErrorMsg(null);
    onStopPlayback();
    try {
      if (expectedSha) {
        setFlashPhase('Verifying SHA-256 checksum...');
        setFlashPct(0);
        const ok = await verifySha256(bytes, expectedSha);
        if (!ok) throw new Error('SHA-256 checksum mismatch — download corrupted');
      }
      if (!alreadyOnSd) {
        setFlashPhase('Validating .fwsc header (AC791N)...');
        new FwscPackage(bytes);
        setFlashPhase(`Saving ${filename} to MicroSD (/sdcard/fm1/)...`);
        await transport.saveFileToSd(filename, bytes, (pct) => setFlashPct(pct));
        transport.send(SC_MSG.SD_LIST_REQ);
      }

      await startNativeFlash(filename, label);
    } catch (e) {
      setFlashPhase(null);
      setErrorMsg(`Flash failed: ${(e as Error).message}`);
    }
  };

  const sdFileSet = useMemo(() => new Set(sdFiles), [sdFiles]);

  const getFwSdFilename = (fw: HubFirmware): string => {
    const raw = fw.pkg?.split('/').pop() || `${fw.id}-${fw.version || 'latest'}.fwsc`;
    return raw.replace(/[^a-zA-Z0-9._-]/g, '_').slice(0, 90);
  };

  const flashFromSd = async (filename: string) => {
    if (!sdPresent || !transport || !wsConnected || busy) return;
    await runFlash(filename, filename, new Uint8Array(0), undefined, true);
  };

  const flashFromHub = async (fw: HubFirmware) => {
    if (!sdPresent) {
      setErrorMsg('MicroSD card required! Insert a FAT32 MicroSD card into the ESP32-P4 slot — firmware downloads to internal flash are disabled.');
      return;
    }
    if (!fw.pkg) return;
    const filename = getFwSdFilename(fw);
    const label = `${fw.name} ${fw.version ?? ''}`.trim();

    /* If this exact firmware+version .fwsc is already cached on P4 MicroSD, skip download & Wi-Fi upload! */
    if (sdFileSet.has(filename)) {
      await runFlash(label, filename, new Uint8Array(0), undefined, true);
      return;
    }

    setErrorMsg(null);
    setFlashPhase(`Downloading ${fw.name} v${fw.version ?? ''}...`);
    setFlashPct(0);
    try {
      const url = fw.pkg.startsWith('http') ? fw.pkg : `${HUB_BASE}/${fw.pkg.replace(/^\/+/, '')}`;
      const res = await fetch(url);
      if (!res.ok) throw new Error(`HTTP ${res.status}`);
      const bytes = new Uint8Array(await res.arrayBuffer());
      await runFlash(label, filename, bytes, fw.sha256, false);
    } catch (e) {
      setFlashPhase(null);
      setErrorMsg(`Download failed: ${(e as Error).message}`);
    }
  };

  const backupToSd = async () => {
    if (!sdPresent) {
      setErrorMsg('MicroSD card required! Insert a FAT32 MicroSD card into the ESP32-P4 slot to store flash backups.');
      return;
    }
    if (!session || !transport || !wsConnected) return;
    setErrorMsg(null);
    onStopPlayback();
    try {
      setFlashPhase('Verifying m-bootloader (cmd 0x12)...');
      setFlashPct(0);
      const info = await session.probeMbootInfo(800);
      setMbootInfo(info);
      if (!info) {
        throw new Error('m-bootloader did not answer. Hold PLAY while powering on the FM-1 and select MIDI mode.');
      }
      const dump = await session.backupFlash(info, (phase, pct) => {
        setFlashPhase(phase);
        setFlashPct(Math.round(pct * 0.75));
      });
      const uidTag = info.uniqueIdHex && !/^0+$/.test(info.uniqueIdHex) ? info.uniqueIdHex.slice(-8) : 'dump';
      const filename = `fm1-backup-${uidTag}.bin`;
      setFlashPhase(`Saving ${filename} (${Math.round(dump.length / 1024)} KB) to MicroSD...`);
      await transport.saveFileToSd(filename, dump, (pct) => {
        setFlashPct(75 + Math.round(pct * 0.25));
      });
      transport.send(SC_MSG.SD_LIST_REQ);
      setFlashPhase(`Backup complete! Saved /sdcard/fm1/${filename} (${Math.round(dump.length / 1024)} KB).`);
      setFlashPct(100);
    } catch (e) {
      setFlashPhase(null);
      setErrorMsg(`Backup failed: ${(e as Error).message}`);
    }
  };

  const probeNow = async () => {
    if (!session || !wsConnected) return;
    const id = await session.probeIdentity(1000);
    onIdentityUpdated(id);
    if (id && id.toLowerCase().startsWith('ota-')) {
      setMbootInfo(await session.probeMbootInfo(600));
    } else {
      setMbootInfo(null);
    }
    if (!id) setErrorMsg('No M-VAVE FM-1 answered the SysEx identity probe. If using m-bootloader, hold PLAY while powering on and select MIDI mode.');
    else setErrorMsg(null);
  };

  return (
    <div style="display:flex;flex-direction:column;gap:12px">
      <div class="panel">
        <div class="toolbar">
          <span class="pill" style="color:var(--cyan)">
            M-VAVE FM-1 FIRMWARE FLASHER (USB HOST SYSEX)
          </span>
          <span class="pill" style={{ color: fm1Identity ? 'var(--green)' : 'var(--amber)' }}>
            <span class={`dot ${fm1Identity ? 'on' : ''}`} />
            {fm1Identity ? `FM-1: ${fm1Identity}` : 'FM-1 NOT DETECTED'}
          </span>
          {mbootInfo && (
            <span class="pill" style="color:var(--violet)" title={`Chip key 0x${mbootInfo.chipKey.toString(16)} · JEDEC 0x${mbootInfo.jedecId.toString(16)} · UID ${mbootInfo.uniqueIdHex}`}>
              m-bootloader {mbootInfo.version} · {Math.round(mbootInfo.capacity / 1024)} KB
            </span>
          )}
          <span class="pill" style={{ color: sdPresent ? 'var(--green)' : 'var(--red)' }}>
            <span class={`dot ${sdPresent ? 'on' : ''}`} />
            {sdPresent ? `SD READY (${sdFiles.length} saved)` : 'NO SD CARD'}
          </span>
          <button class="btn" onClick={probeNow} disabled={!wsConnected || busy}>Re-Probe FM-1</button>
          <button
            class="btn"
            onClick={backupToSd}
            disabled={!wsConnected || !sdPresent || !mbootInfo || busy}
            title={
              !mbootInfo
                ? 'Requires m-bootloader MIDI mode (hold PLAY at power-on → MIDI mode)'
                : !sdPresent
                ? 'Insert a MicroSD card to save backup'
                : 'Read full FM-1 SPI flash to /sdcard/fm1/ via m-bootloader cmd 0x23'
            }
          >
            Backup Flash to SD
          </button>
          <button class="btn" onClick={() => loadCatalog(true)} disabled={loading}>
            {loading ? 'Loading...' : 'Refresh Catalog'}
          </button>
          <label class="btn" style={{ marginLeft: 'auto', opacity: sdPresent ? 1 : 0.45, pointerEvents: sdPresent ? 'auto' : 'none' }}>
            Save &amp; Flash Local .fwsc
            <input
              type="file"
              accept=".fwsc"
              disabled={!sdPresent}
              style="display:none"
              onChange={async (e) => {
                const f = (e.target as HTMLInputElement).files?.[0];
                if (!f) return;
                const bytes = new Uint8Array(await f.arrayBuffer());
                await runFlash(f.name, f.name, bytes);
              }}
            />
          </label>
        </div>

        <div style="font-size:11px;color:var(--muted);margin-bottom:10px;line-height:1.5">
          Firmware list:{' '}
          <a href={HUB_BASE} target="_blank" rel="noreferrer" style="color:var(--cyan)">
            The Firmware Hub – https://thefirmwarehub.com
          </a>{' '}
          (CC-BY-4.0 · cached up to 24h{catalog?.updated ? ` · updated ${catalog.updated}` : ''}). Flashes directly over SynthCtrl&apos;s USB Host port — no computer or Web MIDI required.
          <br />
          <strong>m-bootloader tip:</strong> Hold <code>PLAY</code> while powering on the FM-1 → select <strong>MIDI mode</strong> to flash safely (verifies CRCs before erasing, preserves <code>m-bootloader</code>) or back up full flash to SD. Raw <em>Download mode</em> (<code>REC</code>) is for M-Flasher on PC.
        </div>

        {!sdPresent && (
          <div style="padding:10px 12px;margin-bottom:10px;border-radius:8px;background:#2b1f0a;border:1px solid var(--amber);font-size:12px;color:#fde68a">
            <strong>MicroSD Card Required:</strong> Insert a FAT32 MicroSD (TF) card into the ESP32-P4 slot to download, store (<code>/sdcard/fm1/</code>), and flash FM-1 firmwares. Downloading firmware images to internal MCU flash is disabled to protect flash wear.
          </div>
        )}

        {sdPresent && sdFiles.length > 0 && (
          <div style="padding:8px 10px;margin-bottom:10px;border-radius:8px;background:#0b1120;border:1px solid var(--border);font-size:11px;display:flex;flex-wrap:wrap;gap:6px;align-items:center">
            <span style="color:var(--muted);font-weight:700">Saved on SD (/sdcard/fm1/) — click .fwsc to flash offline:</span>
            {sdFiles.map((fn) =>
              fn.endsWith('.fwsc') ? (
                <button
                  key={fn}
                  class="btn"
                  style="font-size:10px;padding:3px 8px;border-color:var(--cyan);color:var(--cyan)"
                  disabled={!wsConnected || busy}
                  title={`Flash ${fn} directly from MicroSD (no internet needed)`}
                  onClick={() => flashFromSd(fn)}
                >
                  ⚡ {fn}
                </button>
              ) : (
                <span key={fn} class="pill" style="font-size:10px">{fn}</span>
              )
            )}
          </div>
        )}

        {flashPhase && (
          <div style="padding:10px 12px;margin-bottom:10px;border-radius:8px;background:#0b1120;border:1px solid var(--cyan);font-size:12px">
            <strong>{flashPhase}</strong> ({flashPct}%)
            <div style="margin-top:6px;height:8px;border-radius:4px;background:#1e293b;overflow:hidden">
              <div style={{ width: `${flashPct}%`, height: '100%', background: 'var(--cyan)', transition: 'width 0.15s' }} />
            </div>
          </div>
        )}

        {errorMsg && (
          <div style="padding:10px 12px;margin-bottom:10px;border-radius:8px;background:#2a121c;border:1px solid var(--red);font-size:12px;color:#fecdd3">
            {errorMsg}
          </div>
        )}

        {/* Search, Filter & Sort */}
        <div class="toolbar">
          <input
            class="input"
            style="min-width:220px;flex:1"
            placeholder="Search firmwares (e.g. sloop, jiant, felucca, zp12, drums)..."
            value={query}
            onInput={(e) => {
              setQuery((e.target as HTMLInputElement).value);
              setLimit(36);
            }}
          />
          <select class="select" value={kindFilter} onChange={(e) => setKindFilter((e.target as HTMLSelectElement).value)}>
            {kinds.map((k) => (
              <option key={k} value={k}>{k === 'all' ? 'All Categories' : k}</option>
            ))}
          </select>
          <select class="select" value={sortBy} onChange={(e) => setSortBy((e.target as HTMLSelectElement).value as 'installs' | 'stars' | 'date')}>
            <option value="installs">Most Installed</option>
            <option value="stars">Most Stars</option>
            <option value="date">Newest</option>
          </select>
          <span style="font-size:11px;color:var(--muted)">{filtered.length} firmwares</span>
        </div>

        {/* Firmware Cards Grid */}
        <div style="display:grid;grid-template-columns:repeat(auto-fill,minmax(270px,1fr));gap:10px">
          {filtered.slice(0, limit).map((fw) => {
            const repoUrl = fw.source || (fw.repo ? `https://github.com/${fw.repo}` : null);
            const sizeKb = fw.size ? `${Math.round(fw.size / 1024)} KB` : '';
            const sdFilename = getFwSdFilename(fw);
            const isCachedOnSd = sdPresent && sdFileSet.has(sdFilename);
            const primaryImgUrl = fw.card
              ? (fw.card.startsWith('http') ? fw.card : `${HUB_BASE}/${fw.card.replace(/^\/+/, '')}`)
              : `${HUB_BASE}/img/${encodeURIComponent(fw.id)}.png`;
            const secondaryImgUrl = `${HUB_BASE}/img/w160/${encodeURIComponent(fw.id)}.webp`;
            return (
              <div
                key={fw.id}
                class="knob-card"
                style={{
                  alignItems: 'stretch',
                  padding: '12px',
                  justifyContent: 'space-between',
                  borderTop: fw.color ? `3px solid ${fw.color}` : undefined,
                }}
              >
                <div>
                  <div style="margin:-12px -12px 10px;border-radius:6px 6px 0 0;overflow:hidden;background:#070c17;border-bottom:1px solid var(--border)">
                    <img
                      src={primaryImgUrl}
                      alt={`${fw.name} preview`}
                      loading="lazy"
                      decoding="async"
                      style="width:100%;height:140px;object-fit:cover;display:block"
                      onError={(e) => {
                        const img = e.currentTarget as HTMLImageElement;
                        if (img.dataset.fb !== '1') {
                          img.dataset.fb = '1';
                          img.src = secondaryImgUrl;
                          return;
                        }
                        img.style.display = 'none';
                        const fb = img.nextElementSibling as HTMLElement | null;
                        if (fb) fb.style.display = 'flex';
                      }}
                    />
                    <div
                      style={{
                        display: 'none',
                        width: '100%',
                        height: '140px',
                        background: `linear-gradient(135deg, ${fw.color || '#0ea5e9'}33 0%, #091224 65%, #070c17 100%)`,
                        flexDirection: 'column',
                        alignItems: 'center',
                        justifyContent: 'center',
                        gap: '6px',
                        padding: '12px',
                        textAlign: 'center',
                      }}
                    >
                      <span style={{ fontSize: '18px', fontWeight: 800, letterSpacing: '0.04em', color: fw.color || 'var(--cyan)' }}>
                        {fw.name}
                      </span>
                      <span style="font-size:10px;color:var(--muted);text-transform:uppercase;letter-spacing:0.1em">
                        M-VAVE FM-1 · {fw.kind || 'firmware'}
                      </span>
                    </div>
                  </div>
                  <div class="track-row" style="margin-bottom:4px">
                    <span style="font-size:14px;font-weight:800;color:var(--text)">{fw.name}</span>
                    <div style="display:flex;gap:4px;align-items:center">
                      {isCachedOnSd && (
                        <span style="font-size:9px;padding:2px 5px;border-radius:4px;background:#064e3b;color:#34d399;font-weight:700">
                          ON SD
                        </span>
                      )}
                      {fw.kind && (
                        <span style="font-size:10px;padding:2px 6px;border-radius:4px;background:#162840;color:var(--cyan)">
                          {fw.kind}
                        </span>
                      )}
                    </div>
                  </div>
                  <div style="font-size:11px;color:var(--muted);margin-bottom:6px">
                    by{' '}
                    {repoUrl ? (
                      <a href={repoUrl} target="_blank" rel="noreferrer" style="color:var(--violet)">
                        {fw.author || fw.repo}
                      </a>
                    ) : (
                      <span>{fw.author || 'community'}</span>
                    )}
                    {fw.version ? ` · v${fw.version}` : ''}
                    {sizeKb ? ` · ${sizeKb}` : ''}
                  </div>
                  <p style="font-size:11.5px;color:var(--muted);margin:0 0 10px;line-height:1.4">
                    {fw.what ? (fw.what.length > 150 ? `${fw.what.slice(0, 147)}...` : fw.what) : 'Community FM-1 firmware.'}
                  </p>
                </div>
                <div style="display:flex;align-items:center;gap:6px">
                  <button
                    class={`btn ${isCachedOnSd ? 'play-on' : 'active'}`}
                    style={{ flex: 1, opacity: sdPresent ? 1 : 0.45 }}
                    disabled={!sdPresent || busy}
                    title={
                      !sdPresent
                        ? 'Insert a MicroSD card to download and flash'
                        : isCachedOnSd
                        ? `Already on MicroSD (/sdcard/fm1/${sdFilename}) — flash directly on ESP32-P4`
                        : 'Download to SD card and flash natively on ESP32-P4'
                    }
                    onClick={() => flashFromHub(fw)}
                  >
                    {!sdPresent ? 'SD Card Required' : isCachedOnSd ? '⚡ Flash from SD (Cached)' : 'Download & Flash'}
                  </button>
                  {fw.installs !== undefined && (
                    <span style="font-size:10px;color:var(--muted);font-family:ui-monospace,monospace">
                      ↓{fw.installs}
                    </span>
                  )}
                </div>
              </div>
            );
          })}
        </div>

        {filtered.length > limit && (
          <div style="text-align:center;margin-top:14px">
            <button class="btn" onClick={() => setLimit(limit + 36)}>
              Show More ({filtered.length - limit} remaining)
            </button>
          </div>
        )}
      </div>
    </div>
  );
}
