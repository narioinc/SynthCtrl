# SynthCtrl Enclosure — Sequence of Installation (`ASSEMBLY.md`)

Target Hardware:
- **Waveshare ESP32-P4-WIFI6-DEV-KIT** (`[VERIFIED FROM STEP]`)
- **Wemos 18650 Battery Shield V3** (`[VERIFIED FROM STEP]`)
- **SPDT ON-ON Micro Slide Switch** (`[VERIFIED FROM STL]`)

## Print Orientation (Zero Supports Required)
All exported STLs in `enclosure/output/` are pre-oriented with their build-plate face on **`Z = 0`**:
1. `synthctrl_bottom.stl` — Print flat on base (`0.20 mm` layer, `0.4 mm` nozzle, `3` perimeters).
2. `synthctrl_top.stl` — Pre-flipped inverted on its flat roof (retainer fin prints vertically upward with zero supports).
3. `synthctrl_buttons.stl` — Print flat on bed (`2×` captive push-rods).

## Chronological Sequence of Installation

1. **Install M3 Heat-Set Inserts (`4×`)** `[VERIFIED FROM STEP]`
   - Press 4× M3 brass heat-set inserts (`OD 4.2 mm`) straight down (`-Z`) into the 4 enclosure corner/mid-right bosses in `Bottom_Shell`.
2. **Mount SPDT Micro Slide Power Switch** `[VERIFIED FROM STL]`
   - Drop the switch into the open left-wall bay (`-Z`), guide its actuator through the `11.0 × 4.6 mm` left-wall slot, and fasten from outside (`+X`) with **2× M2×5 mm screws**. Solder power leads while the cavity is completely open.
3. **Drop In Captive `RST` & `BOOT` Push-Rods** `[VERIFIED FROM STEP]`
   - Drop `RST_PushRod` and `BOOT_PushRod` vertically (`-Z`) into the open-top U-channel guide crib and guide their external tips through the twin `3.8 × 3.8 mm` holes in the left wall. Their captive stop collars seat behind the inner left wall so they cannot fall out.
4. **Install Waveshare ESP32-P4-WIFI6-DEV-KIT** `[VERIFIED FROM STEP]`
   - Tilt the board slightly (`~15°`) so its Dual USB-A Host + RJ45 jacks enter the right-wall cutouts, then lower (`-Z`) onto the 4 exact `58 × 49 mm` standoffs. Fasten with **4× M2.5×5 mm screws**.
5. **Install Wemos 18650 Battery Shield V3** `[VERIFIED FROM STEP]`
   - Lower (`-Z`) onto the 4 exact `95.3 × 25.3 mm` M3 screw posts in the rear bay (USB-A 5V Out aligned to the left-wall cutout, Micro-USB charging input aligned to the rear-wall cutout). Fasten with **4× M3×5 mm screws** and route 5V power + switch leads through the `18 mm` divider notch.
6. **Insert 18650 Cell & Close Top Lid** `[VERIFIED FROM STEP]`
   - Seat the 18650 cell into the Wemos holder, lower `Top_Lid` straight down (`-Z`) so its interlocking perimeter lip engages and its internal retainer fin seats `0.35 mm` above both push-rods, and fasten with **4× M3×8–10 mm SHCS** screws.
