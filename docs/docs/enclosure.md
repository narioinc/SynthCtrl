---
id: enclosure
title: 3D-Printable Slim Enclosure
sidebar_position: 4
---

# 3D-Printable Slim Side-by-Side Enclosure

SynthCtrl includes a parametric, **support-free 3D-printable enclosure** designed in FreeCAD directly from the hardware STEP/STL models in `enclosure/`.

By placing the **Waveshare ESP32-P4-WIFI6-DEV-KIT** and the **Wemos 18650 Battery Shield V3** **side by side** rather than stacked, the entire portable sequencer stays remarkably slim at **`126.8 × 104.8 × 31.0 mm`** (barely thicker than an 18650 cell!) with mathematically verified **`0.000 mm³` interference**.

![SynthCtrl Slim Enclosure Exploded View](/img/enclosure-exploded.png)

## Internal Layout & Port Access

![SynthCtrl Bottom Shell Internal Layout](/img/enclosure-bottom.png)

- **Front Bay (`Y = 0..56.5 mm`)**: Waveshare `ESP32-P4-WIFI6-DEV-KIT` mounted on 4 precision standoffs matching the board's exact `58 × 49 mm` M2.5/M3 hole pattern (`3.2 mm` under-PCB clearance for bottom pins).
  - **Front Wall**: Dual USB-C ports (`UART0`/Power + OTG) and 3.5 mm Audio/SD access.
  - **Right Wall**: Dual USB-A Host ports (for M-VAVE FM-1 / USB MIDI synths) + RJ45 Ethernet.
  - **Left Wall**: Tactile `BOOT` & `RST` button window.
- **Rear Bay (`Y = 67.4..101.4 mm`)**: `Wemos 18650 Battery Shield V3` mounted on **4 precision M3 screw posts** (`4.0 mm` standoff height matching its exact `95.3 × 25.3 mm` hole pattern) behind a `2.2 mm` structural divider rib (with an `18 mm` wire-routing notch).
  - **Rear Wall**: Micro-USB 5V charging port + charge status LED window.
  - **Left Wall**: `BOOT`/`RST` tactile window + **SPDT/SPST Micro Slide Power Switch** recessed pocket (`11.0 × 4.6 mm` actuator slot + twin M2 screw holes) in the wide-open front-left bay (`14.4 mm` wiring clearance to P4).
- **Top Lid**: Interlocking perimeter step-lip (`0.25 mm` FDM clearance), dual cooling/RF-transparent ventilation slot banks, and 4 countersunk M3 fastener holes.

## Printable Files (`enclosure/output/`)

| File | Description | Volume |
|---|---|---|
| `synthctrl_bottom.stl` / `.step` | Bottom shell (print flat on base — **no supports**) | `51.4 cm³` (~64 g PLA) |
| `synthctrl_top.stl` / `.step` | Top lid (print inverted flat on roof — **no supports**) | `30.7 cm³` (~38 g PLA) |
| `synthctrl_enclosure_assembly.step` | Combined CAD assembly for inspection/remixing | — |
| `SynthCtrl_Enclosure.FCStd` | Native FreeCAD project file (`Bottom_Shell` + `Top_Lid`) | — |

Regenerate or tweak any parameter in `enclosure/scripts/build_enclosure.py`:
```bash
/snap/bin/freecad.cmd enclosure/scripts/build_enclosure.py
```

## Recommended FDM Print Settings & Hardware BOM

- **Material**: PLA+ or PETG (matte dark navy/black looks great)
- **Nozzle / Layer Height**: `0.4 mm` nozzle, `0.20 mm` layer height, `3` perimeters, `20%` gyroid infill, **0 supports**
- **Fasteners**:
  - `4×` M3×8 mm or M3×10 mm socket-head cap screws (lid to bottom shell)
  - `4×` M3 brass heat-set inserts (`OD 4.2–4.5 mm`) — or tap directly into the `Ø4.1 mm` pilot bosses
  - `4×` M2.5×5 mm screws (Waveshare ESP32-P4 board to standoffs)
  - `2×` M2×5 mm screws (micro slide power switch to right wall)
