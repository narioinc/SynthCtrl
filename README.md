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

- **Zero Desktop Software & Smart Wi-Fi**: Connects directly to your saved home Wi-Fi in **STA mode** on boot; if no network is saved or connection fails, it automatically starts the `SynthCtrl` SoftAP with a **Captive Portal** so you can configure Wi-Fi from any phone, tablet, or laptop browser.
- **Tight Timing, Zero-Latency Dual-MCU Split (Pure USB Host MIDI)**:
  - **ESP32-P4** (Core 1 dedicated at 480 PPQN via hardware `gptimer`, zero heap allocations, lock-free SPSC ring buffer to Core 0 USB Host MIDI) drives **any class-compliant USB-MIDI synth** with zero wireless-MIDI latency.
  - **ESP32-C6FH8** handles Wi-Fi 6 (STA-first + Captive Portal fallback), the embedded Web UI, WebSocket state sync, and GitHub Releases OTA—never interfering with P4's real-time MIDI clock.
- **8 Independent Tracks (1 MIDI Channel Each)**:
  - Run up to **8 simultaneous tracks** (defaulting to MIDI Channels 1–8, remappable 1–16), each with its own independent sequencer, pattern length, clock division, swing, and CC automation lanes.
- **Seamless Piano Roll ↔ 8×8 Pad Matrix Switching**:
  - Switch any track instantaneously between a **polyphonic Piano Roll** (complex chords, variable gate lengths, ties, microtiming, velocity/probability/CC lanes, scale-fold) and an **8×8 (64-pad) Matrix** (velocity-sensitive drum/sample pads, step sequencer, isomorphic scale/chord pads, scene launcher).
- **8-Slot Synth MIDI Mapping Presets**:
  - **Slot 1**: **M-VAVE FM-1 (Sloop)** — 4-track groovebox channels, Bank Select (`CC 0`), Drum Delay (`CC 94`), drum pad map.
  - **Slot 2**: **M-VAVE FM-1 (Jiant)** — `EDIT 1` / `EDIT 2` macro knobs (`CC 16–23`), automation shortcuts.
  - **Slots 3–8**: **6 user-configurable preset slots** (editable, cloneable, JSON import/export, persisted in flash) for other M-VAVE FM-1 firmwares or any 8-track / class-compliant USB MIDI synth.
- **Dual-USB Flashing + In-UI GitHub Releases OTA**:
  - Separate ESP-IDF firmwares for **ESP32-P4** and **ESP32-C6** flashable over two USB connections—and updatable directly from the Web UI using published GitHub Releases with SHA-256 verification and automatic rollback protection.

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
