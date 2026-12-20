<p align="center">
  <img src="docs/static/img/synthctrl-poster.svg" alt="SynthCtrl — Dual-MCU USB MIDI Synth Sequencer" width="100%" />
</p>

<h1 align="center">SynthCtrl</h1>

<p align="center">
  <strong>Standalone, low-cost, zero-desktop-software USB MIDI Synth Sequencer powered by ESP32-P4 + ESP32-C6</strong>
</p>

<p align="center">
  <a href="https://narioinc.github.io/SynthCtrl/"><strong>Documentation (GitHub Pages)</strong></a> &middot;
  <a href="https://github.com/narioinc/SynthCtrl/releases"><strong>Latest Firmware Releases</strong></a> &middot;
  <a href="https://docs.waveshare.com/ESP32-P4-WIFI6-DEV-KIT"><strong>Target Hardware</strong></a>
</p>

---

## Highlights

- **Zero Desktop Software, mDNS & Ultra-Low-Latency Wi-Fi**: Connects directly to your saved Wi-Fi in **STA mode** (`WIFI_PS_NONE` + `TCP_NODELAY`) and advertises **`http://synthctrl.local`** (mDNS) + **UDP 5006** discovery. If no Wi-Fi is saved or connection fails, it automatically starts the `SynthCtrl` SoftAP + **Captive Portal** so you can configure Wi-Fi from any phone, tablet, or laptop browser.
- **Tight Timing, Zero-Latency Dual-MCU Split (Pure USB Host MIDI)**:
  - **ESP32-P4** (Core 1 dedicated at 480 PPQN via hardware `gptimer`, zero heap allocations, lock-free SPSC ring buffer to Core 0 USB Host MIDI) drives **any class-compliant USB-MIDI synth** — both direct and behind the Waveshare board's onboard `CH334F` 4-port USB hub (automatic FS/LS-only `HCFG.fslssupp=1` mode).
  - **ESP32-C6FH8** handles Wi-Fi 6, the embedded gzipped Preact Web UI (**Dark & Light themes**), WebSocket state sync, and GitHub Releases OTA — with automatic P4 ↔ C6 SDIO reconnect on reboot.
- **Silky 60/120 Hz GPU-Composited UI**:
  - Monotonic frequency-locked 480-PPQN playhead (`translate3d` GPU overlays, zero canvas redraws and zero Preact re-renders during playback) across the **Piano Roll**, **Velocity & up to 4 simultaneous CC lanes**, and the **Drum Step + Euclidean** strip, plus instant 0 ms DOM pad flash.
- **8 Independent Tracks (1 MIDI Channel Each)** & **Piano Roll ↔ 8×8 Pad Matrix**:
  - Run up to **8 simultaneous tracks** (MIDI Channels 1–16) with odd 1–64 step polyrhythms, probability, ratchets, microtiming, 8 live patterns (`P1–P8`), Song Mode, and instant switching between the **Piano Roll** and **8×8 Pad Matrix** (Drums, Step + Euclidean, Isomorphic Scale, Scenes).
- **Native ESP32-P4 M-VAVE FM-1 Firmware Flasher**:
  - Browse 500+ community firmwares from [The Firmware Hub](https://thefirmwarehub.com) with full card artwork, archive `.fwsc` images to the MicroSD card (`/sdcard/fm1/`), and flash natively from ESP32-P4's 32 MB PSRAM directly over USB Host MIDI (~10–15 s, zero Wi-Fi round-trips, auto-skips download when the exact `<firmware>-<version>.fwsc` is already cached on SD).
- **8-Slot Synth MIDI Mapping Presets**:
  - **Slot 1**: **M-VAVE FM-1 (Sloop)** · **Slot 2**: **M-VAVE FM-1 (Jiant)** · **Slots 3–8**: 6 user-configurable slots with live ADSR/macro sliders, dual LFOs, and JSON import/export.
- **Single-Cable Flashing + In-UI GitHub Releases OTA**:
  - Flash both ESP32-P4 and ESP32-C6 over a **single USB-C cable** (`tools/flash_all_via_p4.sh` via onboard SDIO ROM flasher) or update wirelessly from the **Wi-Fi & OTA** tab using published [GitHub Releases](https://github.com/narioinc/SynthCtrl/releases).

## Web UI Preview (Dark & Light Themes)

<p align="center">
  <img src="docs/static/img/screenshots/ui-piano-roll.png" alt="SynthCtrl Dark Theme — Piano Roll and CC Lanes" width="49%" />
  <img src="docs/static/img/screenshots/ui-piano-roll-light.png" alt="SynthCtrl Light Theme — Piano Roll and CC Lanes" width="49%" />
</p>
<p align="center">
  <img src="docs/static/img/screenshots/ui-fm1-hub-ready.png" alt="SynthCtrl FM-1 Hub — Native ESP32-P4 Flasher & Artwork" width="100%" />
</p>

---

## Architecture

<p align="center">
  <img src="docs/static/img/architecture.svg" alt="SynthCtrl Dual-MCU Architecture" width="100%" />
</p>

## Repository Layout

```text
SynthCtrl/
├── firmware/
│   ├── common/          # Shared binary SDIO protocol (CRC16), lock-free ring buffer, 8-track & 8-slot preset model
│   ├── p4/              # ESP32-P4 ESP-IDF firmware (Core 1 480 PPQN sequencer + Core 0 USB Host MIDI)
│   └── c6/              # ESP32-C6 ESP-IDF firmware (STA-first Wi-Fi + Captive Portal, Web UI server, WebSocket, OTA)
├── docs/                # Docusaurus documentation site (published to GitHub Pages)
├── tools/               # Dual-USB flash helper scripts (flash_p4.sh, flash_c6.sh)
└── .github/workflows/   # CI, Docusaurus GitHub Pages deploy, and Dual-MCU GitHub Releases pipeline
```

## Quick Start

### 1. Flash Both Chips via Dual USB
```bash
# USB Connection #1 (Waveshare P4 CH343P UART0)
chmod +x tools/flash_p4.sh tools/flash_c6.sh
./tools/flash_p4.sh /dev/ttyACM0

# USB Connection #2 (Waveshare C6 UART Pads via USB-UART adapter)
./tools/flash_c6.sh /dev/ttyUSB0
```

### 2. Run Host Protocol & Model Tests
```bash
gcc -std=c11 -Wall -Wextra -Werror -Ifirmware/common/include \
  firmware/common/src/sc_protocol.c \
  firmware/common/src/sc_presets_default.c \
  firmware/common/tests/test_common.c \
  -o /tmp/test_common && /tmp/test_common
```

### 3. Preview Documentation Locally
```bash
cd docs
npm install
npm start
```

## License

See [LICENSE](LICENSE).
