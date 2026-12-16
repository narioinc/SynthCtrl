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

export function FirmwareView() {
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

  useEffect(() => {
    fetch('/api/info')
      .then((r) => (r.ok ? r.json() : null))
      .then((data) => {
        if (data?.version) setInfo(data);
      })
      .catch(() => {
        /* offline preview mode */
      });
  }, []);

  const checkGithub = async () => {
    setChecking(true);
    setStatusMsg('Querying GitHub Releases API...');
    try {
      const res = await fetch(`https://api.github.com/repos/${info.repo}/releases/latest`);
      if (!res.ok) {
        setStatusMsg(`No published GitHub release found yet (HTTP ${res.status}). Push a v* tag to trigger CI release.`);
        setRelease(null);
      } else {
        const data = (await res.json()) as GithubRelease;
        setRelease(data);
        setStatusMsg(`Latest release available: ${data.tag_name}`);
      }
    } catch {
      setStatusMsg('Could not reach GitHub API (connect to Wi-Fi STA or upload .bin manually below).');
    } finally {
      setChecking(false);
    }
  };

  return (
    <div style="display:flex;flex-direction:column;gap:12px">
      <div class="panel">
        <div class="toolbar">
          <span class="pill" style="color:var(--cyan)">DUAL-MCU FIRMWARE &amp; GITHUB OTA</span>
          <button class="btn active" onClick={checkGithub} disabled={checking}>
            {checking ? 'Checking...' : 'Check GitHub Releases'}
          </button>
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
        </div>

        {release && (
          <div style="margin-top:12px;padding:12px;border-radius:8px;background:#0b1120;border:1px solid var(--cyan)">
            <div style="font-weight:700;margin-bottom:6px">{release.name || release.tag_name}</div>
            <div style="display:flex;flex-wrap:wrap;gap:8px;margin-top:8px">
              {release.assets.map((a) => (
                <a key={a.name} href={a.browser_download_url} class="btn" style="text-decoration:none">
                  ⬇ {a.name} ({Math.round(a.size / 1024)} KB)
                </a>
              ))}
            </div>
          </div>
        )}
      </div>

      <div class="panel">
        <div class="toolbar">
          <span class="pill">OFFLINE / SOFTAP FIRMWARE UPLOAD</span>
        </div>
        <p style="font-size:12px;color:var(--muted);margin-top:0">
          When connected directly to the SynthCtrl Wi-Fi SoftAP without internet access, download <code>synthctrl-p4-app.bin</code> or <code>synthctrl-c6-app.bin</code> from GitHub Releases and upload here to flash over OTA with SHA-256 verification and automatic rollback protection.
        </p>
        <div style="display:flex;flex-wrap:wrap;gap:10px">
          <label class="btn">
            Select P4 Binary (.bin)
            <input type="file" accept=".bin" style="display:none" onChange={(e) => {
              const f = (e.target as HTMLInputElement).files?.[0];
              if (f) setStatusMsg(`Selected P4 image: ${f.name} (${Math.round(f.size / 1024)} KB) — ready for Phase 4 OTA upload endpoint.`);
            }} />
          </label>
          <label class="btn">
            Select C6 Binary (.bin)
            <input type="file" accept=".bin" style="display:none" onChange={(e) => {
              const f = (e.target as HTMLInputElement).files?.[0];
              if (f) setStatusMsg(`Selected C6 image: ${f.name} (${Math.round(f.size / 1024)} KB) — ready for Phase 4 OTA upload endpoint.`);
            }} />
          </label>
        </div>
      </div>
    </div>
  );
}
