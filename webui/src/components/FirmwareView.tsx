import { useEffect, useState } from 'preact/hooks';

interface DeviceInfo {
  version: string;
  protocol: number;
  tracks: number;
  presetSlots: number;
  repo: string;
}

interface GithubRelease {
  tag_name: string;
  name: string;
  body: string;
  html_url: string;
  assets: Array<{ name: string; browser_download_url: string; size: number }>;
}

export function FirmwareView({ onOpenFm1Hub }: { onOpenFm1Hub?: () => void }) {
  const [info, setInfo] = useState<DeviceInfo>({
    version: '0.1.0',
    protocol: 1,
    tracks: 8,
    presetSlots: 8,
    repo: 'narioinc/SynthCtrl',
  });
  const [release, setRelease] = useState<GithubRelease | null>(null);
  const [statusMsg, setStatusMsg] = useState('Click "Check GitHub Releases" to fetch the latest P4 + C6 build.');
  const [checking, setChecking] = useState(false);
  const [progress, setProgress] = useState<number | null>(null);
  const [wifiSsid, setWifiSsid] = useState('');
  const [wifiPass, setWifiPass] = useState('');
  const [wifiSaving, setWifiSaving] = useState(false);
  const [wifiMsg, setWifiMsg] = useState<{ text: string; ok: boolean } | null>(null);
  const [wifiStatus, setWifiStatus] = useState<{ mode: string; ssid: string; ip: string }>({
    mode: 'AP',
    ssid: 'SynthCtrl',
    ip: '192.168.4.1',
  });

  useEffect(() => {
    fetch('/api/info')
      .then((r) => (r.ok ? r.json() : null))
      .then((data) => {
        if (data?.version) setInfo(data);
      })
      .catch(() => {});
    fetch('/api/wifi/status')
      .then((r) => (r.ok ? r.json() : null))
      .then((data) => {
        if (data?.mode) setWifiStatus(data);
      })
      .catch(() => {});
  }, []);

  const uploadBinary = (target: 'p4' | 'c6', blob: Blob, label: string) => {
    setProgress(0);
    setStatusMsg(`Flashing ${target.toUpperCase()} (${label}, ${Math.round(blob.size / 1024)} KB)...`);

    const xhr = new XMLHttpRequest();
    xhr.open('POST', `/api/ota/${target}`);
    xhr.setRequestHeader('Content-Type', 'application/octet-stream');
    xhr.upload.onprogress = (ev) => {
      if (ev.lengthComputable) {
        setProgress(Math.round((ev.loaded / ev.total) * 100));
      }
    };
    xhr.onload = () => {
      if (xhr.status >= 200 && xhr.status < 300) {
        setProgress(100);
        setStatusMsg(`${target.toUpperCase()} OTA succeeded! Chip is rebooting into the new firmware slot.`);
      } else {
        setProgress(null);
        setStatusMsg(`${target.toUpperCase()} OTA failed (HTTP ${xhr.status}): ${xhr.responseText || 'error'}`);
      }
    };
    xhr.onerror = () => {
      setProgress(null);
      setStatusMsg(`Upload failed — make sure you are connected to SynthCtrl Wi-Fi.`);
    };
    xhr.send(blob);
  };

  const checkGithub = async () => {
    setChecking(true);
    setStatusMsg('Querying GitHub Releases API...');
    try {
      const res = await fetch(`https://api.github.com/repos/${info.repo}/releases/latest`);
      if (!res.ok) {
        setStatusMsg(`No published GitHub release found yet (HTTP ${res.status}). Push a v* tag to publish.`);
        setRelease(null);
      } else {
        const data = (await res.json()) as GithubRelease;
        setRelease(data);
        setStatusMsg(`Latest release available: ${data.tag_name}`);
      }
    } catch {
      setStatusMsg('Could not reach GitHub API (configure Home Wi-Fi STA below or upload a .bin file).');
    } finally {
      setChecking(false);
    }
  };

  const flashReleaseAsset = async (target: 'p4' | 'c6', url: string, name: string) => {
    try {
      setStatusMsg(`Downloading ${name} from GitHub Releases...`);
      const res = await fetch(url);
      if (!res.ok) throw new Error(`HTTP ${res.status}`);
      const blob = await res.blob();
      uploadBinary(target, blob, name);
    } catch {
      setStatusMsg(`Browser could not download ${name} directly (CORS/offline). Download it manually and use Offline Upload below.`);
    }
  };

  const saveWifiSta = async () => {
    const ssid = wifiSsid.trim();
    if (!ssid) {
      setWifiMsg({ text: 'Please enter a Wi-Fi SSID.', ok: false });
      return;
    }
    setWifiSaving(true);
    setWifiMsg({ text: `Saving "${ssid}"...`, ok: true });
    const ac = new AbortController();
    const timer = window.setTimeout(() => ac.abort(), 6000);
    try {
      const res = await fetch('/api/wifi', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ ssid, password: wifiPass }),
        signal: ac.signal,
      });
      window.clearTimeout(timer);
      if (res.ok) {
        setWifiMsg({
          text: `Saved "${ssid}"! ESP32-C6 is restarting to connect in STA mode. Reconnect your device to "${ssid}" and open SynthCtrl's new IP (if it fails after 5 retries, the "SynthCtrl" SoftAP will return).`,
          ok: true,
        });
      } else {
        setWifiMsg({ text: `Failed to save Wi-Fi credentials (HTTP ${res.status}).`, ok: false });
        setWifiSaving(false);
      }
    } catch {
      window.clearTimeout(timer);
      setWifiMsg({ text: 'Timed out waiting for ESP32-C6 /api/wifi. Make sure you are still connected to the SynthCtrl Wi-Fi and try again.', ok: false });
      setWifiSaving(false);
    }
  };

  const forgetWifi = async () => {
    setWifiSaving(true);
    try {
      const res = await fetch('/api/wifi/forget', { method: 'POST' });
      if (res.ok) {
        setWifiMsg({ text: 'Wi-Fi credentials cleared. ESP32-C6 is restarting into SoftAP mode (SSID: SynthCtrl).', ok: true });
      } else {
        setWifiMsg({ text: `Failed to clear Wi-Fi (HTTP ${res.status}).`, ok: false });
        setWifiSaving(false);
      }
    } catch {
      setWifiMsg({ text: 'Could not reach ESP32-C6 /api/wifi/forget endpoint.', ok: false });
      setWifiSaving(false);
    }
  };

  return (
    <div style="display:flex;flex-direction:column;gap:12px">
      <div class="panel">
        <div class="toolbar">
          <span class="pill" style="color:var(--green)">WI-FI SETTINGS (STA-FIRST + CAPTIVE PORTAL FALLBACK)</span>
          <span class="pill" style="color:var(--cyan)">
            MODE: {wifiStatus.mode} · {wifiStatus.ssid} ({wifiStatus.ip})
          </span>
        </div>
        <p style="font-size:12px;color:var(--muted);margin-top:0">
          On boot, ESP32-C6 connects directly to your saved Wi-Fi network in <strong>STA mode</strong>. If it fails after 5 retries (or no network is saved), it automatically restores the <strong>SynthCtrl</strong> SoftAP and Captive Portal.
        </p>
        <div style="display:flex;flex-wrap:wrap;gap:8px;align-items:center">
          <input
            class="input"
            placeholder="Home Wi-Fi SSID"
            value={wifiSsid}
            disabled={wifiSaving}
            onInput={(e) => setWifiSsid((e.target as HTMLInputElement).value)}
          />
          <input
            class="input"
            type="password"
            placeholder="Password"
            value={wifiPass}
            disabled={wifiSaving}
            onInput={(e) => setWifiPass((e.target as HTMLInputElement).value)}
          />
          <button class="btn active" onClick={saveWifiSta} disabled={wifiSaving}>
            {wifiSaving ? 'Saving & Restarting...' : 'Save & Restart'}
          </button>
          <button class="btn" onClick={forgetWifi} disabled={wifiSaving}>
            Forget Wi-Fi (AP Mode)
          </button>
        </div>
        {wifiMsg && (
          <div style={{
            marginTop: '10px',
            padding: '10px 12px',
            borderRadius: '8px',
            fontSize: '12px',
            background: wifiMsg.ok ? '#0b2218' : '#2a121c',
            border: `1px solid ${wifiMsg.ok ? 'var(--green)' : 'var(--red)'}`,
            color: wifiMsg.ok ? '#bbf7d0' : '#fecdd3',
          }}>
            {wifiMsg.text}
          </div>
        )}
      </div>

      <div class="panel">
        <div class="toolbar">
          <span class="pill" style="color:var(--cyan)">DUAL-MCU FIRMWARE &amp; GITHUB OTA</span>
          <button class="btn active" onClick={checkGithub} disabled={checking}>
            {checking ? 'Checking...' : 'Check GitHub Releases'}
          </button>
          {onOpenFm1Hub && (
            <button class="btn" style="margin-left:auto" onClick={onOpenFm1Hub}>
              ⚡ Open FM-1 Firmware Hub
            </button>
          )}
        </div>

        <div style="display:grid;grid-template-columns:repeat(auto-fit,minmax(210px,1fr));gap:10px;margin-bottom:12px">
          <div class="knob-card" style="align-items:flex-start;padding:12px">
            <div style="font-size:11px;color:var(--muted)">RUNNING FIRMWARE</div>
            <div style="font-size:18px;font-weight:800;color:var(--cyan)">v{info.version}</div>
            <div style="font-size:11px;color:var(--muted)">Protocol v{info.protocol} · {info.tracks} Tracks · {info.presetSlots} Slots</div>
          </div>
          <div class="knob-card" style="align-items:flex-start;padding:12px">
            <div style="font-size:11px;color:var(--muted)">TARGET HARDWARE</div>
            <div style="font-size:14px;font-weight:700">Waveshare ESP32-P4-WIFI6</div>
            <div style="font-size:11px;color:var(--muted)">ESP32-P4 (16MB) + ESP32-C6FH8 (8MB)</div>
          </div>
          <div class="knob-card" style="align-items:flex-start;padding:12px">
            <div style="font-size:11px;color:var(--muted)">RELEASE REPOSITORY</div>
            <div style="font-size:14px;font-weight:700">{info.repo}</div>
            <a href={`https://github.com/${info.repo}/releases`} target="_blank" rel="noreferrer" style="font-size:11px;color:var(--cyan)">
              Open GitHub Releases ↗
            </a>
          </div>
        </div>

        <div style="padding:10px 12px;border-radius:8px;background:#0b1120;border:1px solid var(--border);font-size:12px">
          {statusMsg}
          {progress !== null && (
            <div style="margin-top:8px;height:8px;border-radius:4px;background:#1e293b;overflow:hidden">
              <div style={{ width: `${progress}%`, height: '100%', background: 'var(--cyan)', transition: 'width 0.15s' }} />
            </div>
          )}
        </div>

        {release && (
          <div style="margin-top:12px;padding:12px;border-radius:8px;background:#0b1120;border:1px solid var(--cyan)">
            <div style="font-weight:700;margin-bottom:6px">{release.name || release.tag_name}</div>
            <div style="display:flex;flex-wrap:wrap;gap:8px;margin-top:8px">
              {release.assets.map((a) => {
                const isP4 = a.name.includes('p4') && a.name.endsWith('.bin');
                const isC6 = a.name.includes('c6') && a.name.endsWith('.bin');
                return (
                  <div key={a.name} style="display:flex;gap:6px;align-items:center">
                    <a href={a.browser_download_url} class="btn" style="text-decoration:none">
                      ⬇ {a.name} ({Math.round(a.size / 1024)} KB)
                    </a>
                    {(isP4 || isC6) && (
                      <button
                        class="btn active"
                        onClick={() => flashReleaseAsset(isP4 ? 'p4' : 'c6', a.browser_download_url, a.name)}
                      >
                        Flash {isP4 ? 'P4' : 'C6'}
                      </button>
                    )}
                  </div>
                );
              })}
            </div>
          </div>
        )}
      </div>

      <div class="panel">
        <div class="toolbar">
          <span class="pill">OFFLINE / SOFTAP FIRMWARE UPLOAD (P4 OVER SDIO · C6 DIRECT)</span>
        </div>
        <p style="font-size:12px;color:var(--muted);margin-top:0">
          Select <code>synthctrl-p4-app.bin</code> or <code>synthctrl-c6-app.bin</code> from GitHub Releases. P4 images stream over the onboard 4-bit SDIO bus into P4&apos;s inactive OTA slot; both chips verify and protect against bad flashes with automatic rollback.
        </p>
        <div style="display:flex;flex-wrap:wrap;gap:10px">
          <label class="btn active">
            Upload &amp; Flash P4 (.bin)
            <input type="file" accept=".bin" style="display:none" onChange={(e) => {
              const f = (e.target as HTMLInputElement).files?.[0];
              if (f) uploadBinary('p4', f, f.name);
            }} />
          </label>
          <label class="btn active">
            Upload &amp; Flash C6 (.bin)
            <input type="file" accept=".bin" style="display:none" onChange={(e) => {
              const f = (e.target as HTMLInputElement).files?.[0];
              if (f) uploadBinary('c6', f, f.name);
            }} />
          </label>
        </div>
      </div>
    </div>
  );
}
