---
id: architecture
title: Architecture & Protocol
sidebar_position: 6
---

# Dual-MCU Architecture & SDIO Protocol

![SynthCtrl Dual-MCU Architecture](/img/architecture.svg)

## Why Split Across ESP32-P4 and ESP32-C6?

Wi-Fi/HTTP/WebSocket stacks introduce unpredictable interrupt latency and heap pressure. By isolating the **embedded JavaScript Web UI, Wi-Fi 6, BLE-MIDI, and HTTPS OTA** onto the **ESP32-C6**, the **ESP32-P4** remains 100% focused on deterministic real-time MIDI sequencing and native USB Host MIDI.

## Shared Binary Protocol (`firmware/common`)

Both MCUs share the exact same C11 protocol and data-model headers in `firmware/common/include/`:

- **`sc_protocol.h`**: Compact binary frames (`0x53 0x43` magic, version, opcode, sequence ID, payload length up to 1024 B, **CRC-16/CCITT-FALSE**).
- **`sc_model.h`**: Fixed-size, zero-allocation structs for 8 tracks, 480 PPQN polyphonic notes, CC automation lanes, and 8 MIDI preset slots.
- **`sc_ringbuf.h`**: Lock-free SPSC atomic ring buffer connecting P4 Core 1 (sequencer tick) to P4 Core 0 (USB Host MIDI Bulk OUT).
