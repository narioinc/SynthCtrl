---
id: hardware
title: Hardware & Pinout
sidebar_position: 2
---

# Hardware & Board Mapping

SynthCtrl targets the **[Waveshare ESP32-P4-WIFI6-DEV-KIT](https://docs.waveshare.com/ESP32-P4-WIFI6-DEV-KIT)**.

## Board Resources Used

| Subsystem | Hardware | Role |
|---|---|---|
| **Main Sequencer MCU** | ESP32-P4 (`ESP32-P4NRW32X`, 16 MB Flash, 32 MB PSRAM) | Real-time 480 PPQN 8-track sequencer + USB Host MIDI |
| **Radio & UI MCU** | ESP32-C6 (`ESP32-C6FH8`, 8 MB Flash) | Wi-Fi 6 (STA-first + Captive Portal), Embedded JS Web UI, OTA |
| **Synth Connection** | ESP32-P4 USB 2.0 OTG Port | USB Host MIDI (M-VAVE FM-1, USB hubs, controllers) |
| **USB Flashing #1 (P4)** | Onboard Type-C UART (CH343P) | Flashing & serial monitor for ESP32-P4 + 5V board power |
| **USB Flashing #2 (C6)** | Dedicated ESP32-C6 UART Pads (`U0TXD`/`U0RXD`) | Independent flashing & serial monitor for ESP32-C6 |

## Onboard P4 ↔ C6 SDIO Pinout

The Waveshare board hardwires the ESP32-P4 and ESP32-C6 over a 4-bit SDIO bus, so **no external jumper wires are required** for inter-chip communication:

| Signal | ESP32-P4 GPIO | Function |
|---|---|---|
| `SDIO_CLK` | `GPIO18` | SDIO Clock (P4 Host → C6 Slave) |
| `SDIO_CMD` | `GPIO19` | SDIO Command / Response |
| `SDIO_D0` | `GPIO14` | SDIO Data 0 |
| `SDIO_D1` | `GPIO15` | SDIO Data 1 |
| `SDIO_D2` | `GPIO16` | SDIO Data 2 |
| `SDIO_D3` | `GPIO17` | SDIO Data 3 |
| `C6_RESET` | `GPIO54` | Active-low reset/enable for ESP32-C6 |

## Flash Partition Layouts

### ESP32-P4 (16 MB Flash)
- `nvs` (64 KB) + `otadata` (8 KB)
- `ota_0` (4 MB) & `ota_1` (4 MB) — Dual OTA slots with rollback protection
- `storage` (7.5 MB LittleFS) — Projects, patterns, songs, and the 8 MIDI preset slots

### ESP32-C6 (8 MB Flash — `ESP32-C6FH8`)
- `nvs` (64 KB) + `otadata` (8 KB)
- `ota_0` (2.5 MB) & `ota_1` (2.5 MB) — Dual OTA slots with rollback protection
- `webui` (2.875 MB LittleFS) — Embedded JavaScript SPA, presets, and recovery assets
