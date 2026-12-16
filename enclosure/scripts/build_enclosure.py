"""
SynthCtrl Slim Side-by-Side 3D-Printable Enclosure Generator (FreeCAD Python)
Target Hardware:
  - Waveshare ESP32-P4-WIFI6-DEV-KIT (85.0 x 56.5 x 20.0 mm)
  - Wemos 18650 Battery Shield V3   (105.1 x 34.0 x 24.0 mm)
  - SPDT ON-ON Micro Slide Switch   (19.5 x 4.3 x 13.6 mm)

Layout (Side-by-Side Slim Profile, ~114 x 100 x 30 mm):
  - Front Bay (Y = 0..56.5): ESP32-P4-WIFI6-DEV-KIT
      * Front wall (-Y): USB-C #1 (UART/PWR), USB-C #2 (OTG), Audio/SD
      * Right wall (+X): Dual USB-A Host (for M-VAVE FM-1) + RJ45 Ethernet
      * Left wall  (-X): BOOT & RST tactile button access
  - Rear Bay  (Y = 60.5..94.5): Wemos 18650 Battery Shield V3 (laid flat along X)
      * Rear wall  (+Y): Micro-USB 5V Charging Port + Charge LED window
      * Right wall (+X): SPDT Power Slide Switch (recessed pocket + slot + screw bosses)
  - Interlocking 2-part shell (Bottom Case + Top Lid) with 4x M3 corner fasteners,
    ventilation slots, internal divider rib with wire-routing notch, and FDM-friendly
    0.4 mm clearances & fillets.
"""

import os
import math
import FreeCAD
from FreeCAD import Vector, Rotation, Placement
import Part
import Mesh

ROOT = "/home/narioinc/Documents/git-projects/SynthCtrl/enclosure"
OUT_DIR = os.path.join(ROOT, "output")
os.makedirs(OUT_DIR, exist_ok=True)

# ---------------------------------------------------------------------------
# Parametric Dimensions (all in mm, FDM 0.4 mm nozzle / 0.2 mm layer friendly)
# ---------------------------------------------------------------------------
WALL = 2.4           # Perimeter wall thickness (6x 0.4 mm perimeters)
FLOOR = 2.4          # Bottom floor thickness
ROOF = 2.4           # Top lid thickness
CLEARANCE = 0.6      # PCB edge clearance
CORNER_R = 4.5       # Outer corner fillet radius

# Internal cavity dimensions (Side-by-Side layout)
# X: fits 105.1 mm Wemos Shield (with 1.5 mm margin each side) = 109.0 mm
#    ESP32-P4 (85.0 mm) aligned flush to RIGHT wall (+X) so USB-A/RJ45 protrude cleanly!
INNER_X = 109.0
# Y: Front bay P4 (56.5 + 1.0) + 5.5 mm divider/boss zone + Rear bay Wemos (34.0 + 1.0) = 98.0 mm
INNER_Y = 98.0
# Z: Wemos 18650 height (24.0) + 1.2 mm bottom cushion/gap + 0.8 mm top clearance = 26.0 mm
INNER_Z = 26.0

OUTER_X = INNER_X + 2.0 * WALL   # 113.8 mm
OUTER_Y = INNER_Y + 2.0 * WALL   # 100.3 mm
OUTER_Z = INNER_Z + FLOOR + ROOF # 30.8 mm

SPLIT_Z = FLOOR + 19.5           # Bottom shell height = 21.9 mm; Top lid = 8.9 mm
LIP_H = 2.2                      # Interlocking step-lip height
LIP_T = 1.1                      # Interlocking lip thickness
LIP_GAP = 0.25                   # FDM snap-fit tolerance

# Coordinate origin: Outer bottom-front-left corner at (0, 0, 0)
# Inner cavity spans:
#   X in [WALL, WALL + INNER_X]
#   Y in [WALL, WALL + INNER_Y]
#   Z in [FLOOR, FLOOR + INNER_Z]

# ESP32-P4 placement in enclosure coordinates:
#   Aligned to RIGHT inner wall (X_max = WALL + INNER_X - 0.5) so USB-A/RJ45 sit at outer right wall!
#   Aligned to FRONT inner wall (Y_min = WALL + 0.5) so USB-C ports sit at outer front wall!
#   PCB top face (Z=0 in STEP) placed at Z = FLOOR + 4.8 mm (clears Z=-4.05 mm bottom pins by 0.75 mm!)
P4_X0 = WALL + INNER_X - 85.0 - 0.4
P4_Y0 = WALL + 0.5
P4_Z0 = FLOOR + 4.8   # PCB bottom is at P4_Z0 - 1.6 = FLOOR + 3.2 mm

# Wemos 18650 Battery Shield V3 placement:
#   Laid flat along X in rear bay (Y_min = WALL + 60.5 mm)
#   Micro-USB charging port facing Rear Wall (+Y)
WEMOS_X0 = WALL + 2.0
WEMOS_Y0 = WALL + 63.0
WEMOS_Z0 = FLOOR + 1.0

# SPDT Slide Switch placement on Left Wall (-X) in the 23 mm wide-open pocket left of ESP32-P4
#   Switch body (19.5 mm along Y, 4.3 mm along Z, 13.6 mm along X incl. pins & actuator)
#   Gives >14 mm clearance to P4 PCB (X=25.7) and routes directly through the divider wire notch!
SW_Y_CENTER = WALL + 38.0
SW_Z_CENTER = FLOOR + 11.5


def make_rounded_box(w, d, h, r, x0=0.0, y0=0.0, z0=0.0):
    """Create a vertical prism with rounded XY corners."""
    box = Part.makeBox(w, d, h, Vector(x0, y0, z0))
    v_edges = [
        e for e in box.Edges
        if abs(e.Vertexes[0].Point.x - e.Vertexes[1].Point.x) < 1e-4
        and abs(e.Vertexes[0].Point.y - e.Vertexes[1].Point.y) < 1e-4
    ]
    return box.makeFillet(r, v_edges)


def cut_box(shape, x, y, z, w, d, h):
    return shape.cut(Part.makeBox(w, d, h, Vector(x, y, z)))


def build_bottom_shell():
    # 1. Outer solid up to SPLIT_Z
    outer = make_rounded_box(OUTER_X, OUTER_Y, SPLIT_Z, CORNER_R)
    # Hollow interior
    inner = make_rounded_box(INNER_X, INNER_Y, SPLIT_Z - FLOOR + 1.0, max(1.5, CORNER_R - WALL),
                             WALL, WALL, FLOOR)
    shell = outer.cut(inner)

    # 2. Interlocking perimeter lip (recessed outer step on top of bottom shell)
    lip_outer = make_rounded_box(OUTER_X - 2.0 * LIP_T, OUTER_Y - 2.0 * LIP_T, LIP_H,
                                 max(1.5, CORNER_R - LIP_T),
                                 LIP_T, LIP_T, SPLIT_Z)
    lip_inner = make_rounded_box(INNER_X, INNER_Y, LIP_H + 1.0, max(1.5, CORNER_R - WALL),
                                 WALL, WALL, SPLIT_Z - 0.5)
    lip = lip_outer.cut(lip_inner)
    shell = shell.fuse(lip)

    # 3. 4x M3 Screw Bosses (collision-free with both P4 PCB and Wemos 18650 Shield)
    boss_r = 3.6
    insert_r = 2.05  # M3 brass heat-set insert / M3 self-tap pilot
    boss_inset = WALL + boss_r + 0.5
    boss_coords = [
        (boss_inset, boss_inset),                     # Front-Left (clear pocket left of P4)
        (OUTER_X - boss_inset, WALL + 59.8),          # Mid-Right (in divider zone between P4 & Wemos)
        (boss_inset, OUTER_Y - boss_inset),           # Rear-Left
        (OUTER_X - boss_inset, OUTER_Y - boss_inset), # Rear-Right
    ]
    for bx, by in boss_coords:
        boss = Part.makeCylinder(boss_r, SPLIT_Z - FLOOR, Vector(bx, by, FLOOR))
        shell = shell.fuse(boss)

    # 4. Internal Divider Rib between P4 Bay and 18650 Battery Bay (with center wire-routing channel)
    div_y = WALL + 58.8
    div_h = 11.0
    div_t = 2.2
    divider = Part.makeBox(INNER_X, div_t, div_h, Vector(WALL, div_y, FLOOR))
    # Cut a 16 mm wide wire routing slot in divider for 5V power & switch leads
    wire_notch = Part.makeBox(16.0, div_t + 2.0, div_h - 2.0, Vector(WALL + 14.0, div_y - 1.0, FLOOR + 2.0))
    divider = divider.cut(wire_notch)
    shell = shell.fuse(divider)

    # 5. 4x ESP32-P4 PCB Mounting Standoffs (exact Raspberry Pi 58x49 mm hole pattern from STEP!)
    #    PCB holes: (3.5, 3.5), (3.5, 52.5), (61.5, 3.5), (61.5, 52.5), r = 1.51 mm (M3/M2.5)
    p4_holes = [(3.5, 3.5), (3.5, 52.5), (61.5, 3.5), (61.5, 52.5)]
    standoff_h = (P4_Z0 - 1.6) - FLOOR  # 3.2 mm below PCB bottom
    for hx, hy in p4_holes:
        sx = P4_X0 + hx
        sy = P4_Y0 + hy
        post = Part.makeCylinder(3.0, standoff_h, Vector(sx, sy, FLOOR))
        # Alignment pin / M2.5 screw pilot
        pin = Part.makeCylinder(1.25, standoff_h + 1.4, Vector(sx, sy, FLOOR))
        shell = shell.fuse(post).fuse(pin)

    # 6. Wemos 18650 Battery Shield Support Rails (2 low-profile rails cradling the charger PCB)
    for ry in (WEMOS_Y0 + 3.0, WEMOS_Y0 + 30.0):
        rail = Part.makeBox(96.0, 2.4, 1.2, Vector(WEMOS_X0 + 4.0, ry, FLOOR))
        shell = shell.fuse(rail)

    # 7. SPDT Slide Switch Internal Retaining Cradle on Left Wall (-X)
    sw_cradle_y = SW_Y_CENTER - 10.5
    sw_backstop = Part.makeBox(2.0, 21.0, 12.0, Vector(WALL + 9.5, sw_cradle_y, FLOOR))
    shell = shell.fuse(sw_backstop)

    # --- CUTOUTS ---
    # A. Front Wall (-Y, Y = 0..WALL) — ESP32-P4 USB-C #1, USB-C #2, and Audio/SD
    #    USB-C #1: X=[6.62, 16.20], Z=[-0.91, 3.25] -> add generous cable-boot clearance!
    shell = cut_box(shell, P4_X0 + 5.2, -1.0, P4_Z0 - 1.8, 12.4, WALL + 2.5, 7.2)
    #    USB-C #2: X=[22.42, 32.00], Z=[-0.91, 3.25]
    shell = cut_box(shell, P4_X0 + 21.0, -1.0, P4_Z0 - 1.8, 12.4, WALL + 2.5, 7.2)
    #    Audio / SD / Header access: X=[49.67, 57.57], Z=[-0.50, 5.25]
    shell = cut_box(shell, P4_X0 + 48.8, -1.0, P4_Z0 - 1.2, 9.8, WALL + 2.5, 7.6)

    # B. Right Wall (+X, X = OUTER_X - WALL .. OUTER_X) — P4 Dual USB-A Host + RJ45
    #    USB-A Host #1: Y=[1.55, 16.55], Z=[-2.99, 15.99]
    shell = cut_box(shell, OUTER_X - WALL - 1.5, P4_Y0 + 0.8, P4_Z0 - 3.4, WALL + 3.0, 16.6, 20.0)
    #    USB-A Host #2: Y=[19.55, 34.55], Z=[-2.99, 15.99]
    shell = cut_box(shell, OUTER_X - WALL - 1.5, P4_Y0 + 18.8, P4_Z0 - 3.4, WALL + 3.0, 16.6, 20.0)
    #    RJ45 Ethernet: Y=[37.70, 53.90], Z=[-4.05, 13.15]
    shell = cut_box(shell, OUTER_X - WALL - 1.5, P4_Y0 + 37.0, P4_Z0 - 4.3, WALL + 3.0, 17.6, 18.2)

    # C. Left Wall (-X, X = 0..WALL) — BOOT/RST buttons + SPDT Power Slide Switch + Wemos 5V Out
    #    BOOT & RST tactile window
    shell = cut_box(shell, -1.0, P4_Y0 + 6.0, P4_Z0 - 1.0, WALL + 2.5, 12.5, 6.0)
    #    SPDT Slide Switch Actuator Slot (11.0 mm along Y, 4.6 mm tall) + 2x M2 screw holes (15 mm pitch)
    shell = cut_box(shell, -1.0, SW_Y_CENTER - 5.5, SW_Z_CENTER - 2.3, WALL + 3.0, 11.0, 4.6)
    for dy in (-7.5, 7.5):
        sh = Part.makeCylinder(1.1, WALL + 4.0, Vector(-1.0, SW_Y_CENTER + dy, SW_Z_CENTER), Vector(1, 0, 0))
        shell = shell.cut(sh)
    #    Wemos 5V USB-A Out port access on left rear
    shell = cut_box(shell, -1.0, WEMOS_Y0 + 8.0, WEMOS_Z0 + 2.0, WALL + 2.5, 15.6, 8.2)

    # D. Rear Wall (+Y, Y = OUTER_Y - WALL .. OUTER_Y) — Wemos 18650 Micro-USB Charging Port + LED slot
    #    Under cyclic rotation (x,y,z)->(z,x,y), Wemos Micro-USB (Z_old=[85.36, 93.14], Y_old=[-2.60, 0.80])
    #    lands at X = WEMOS_X0 + [91.1, 98.9], Z = WEMOS_Z0 + [0.4, 3.8]
    shell = cut_box(shell, WEMOS_X0 + 89.2, OUTER_Y - WALL - 1.5, WEMOS_Z0 - 0.5, 11.5, WALL + 3.0, 6.2)
    #    Charge status LED window
    led_hole = Part.makeCylinder(1.8, WALL + 3.0, Vector(WEMOS_X0 + 83.0, OUTER_Y - WALL - 1.5, WEMOS_Z0 + 3.5), Vector(0, 1, 0))
    shell = shell.cut(led_hole)

    # E. Drill M3 Heat-Set Insert holes into the 4 screw bosses
    for bx, by in boss_coords:
        hole = Part.makeCylinder(insert_r, 8.0, Vector(bx, by, SPLIT_Z - 7.5))
        shell = shell.cut(hole)

    # F. Drill M2.5 screw pilot holes in P4 standoffs
    for hx, hy in p4_holes:
        h = Part.makeCylinder(0.9, standoff_h + 2.0, Vector(P4_X0 + hx, P4_Y0 + hy, FLOOR + 0.8))
        shell = shell.cut(h)

    return shell, boss_coords


def build_top_lid(boss_coords):
    lid_h = OUTER_Z - SPLIT_Z  # 8.9 mm
    outer = make_rounded_box(OUTER_X, OUTER_Y, lid_h, CORNER_R, 0.0, 0.0, SPLIT_Z)

    # Inner hollow cavity leaving ROOF thickness at top
    inner = make_rounded_box(INNER_X, INNER_Y, lid_h - ROOF + 0.5, max(1.5, CORNER_R - WALL),
                             WALL, WALL, SPLIT_Z - 0.5)
    lid = outer.cut(inner)

    # Cut matching female interlocking step groove for the bottom shell's lip
    groove = make_rounded_box(OUTER_X - 2.0 * (LIP_T - LIP_GAP),
                              OUTER_Y - 2.0 * (LIP_T - LIP_GAP),
                              LIP_H + 0.3,
                              max(1.5, CORNER_R - (LIP_T - LIP_GAP)),
                              LIP_T - LIP_GAP, LIP_T - LIP_GAP, SPLIT_Z - 0.1)
    lid = lid.cut(groove)

    # Cut top clearance notches on Right Wall (+X) where Dual USB-A Host ports rise above SPLIT_Z
    lid = cut_box(lid, OUTER_X - WALL - 1.5, P4_Y0 + 0.8, SPLIT_Z - 0.5, WALL + 3.0, 16.6, 4.2)
    lid = cut_box(lid, OUTER_X - WALL - 1.5, P4_Y0 + 18.8, SPLIT_Z - 0.5, WALL + 3.0, 16.6, 4.2)

    # 4x M3 Countersunk Screw Holes + internal boss pads
    for bx, by in boss_coords:
        pad = Part.makeCylinder(3.6, lid_h - LIP_H - 0.3, Vector(bx, by, SPLIT_Z + LIP_H + 0.3))
        lid = lid.fuse(pad)
        # M3 clearance through-hole (Ø3.3 mm)
        thru = Part.makeCylinder(1.65, lid_h + 2.0, Vector(bx, by, SPLIT_Z - 1.0))
        # M3 socket head / countersink recess (Ø6.2 mm, 2.2 mm deep)
        csk = Part.makeCylinder(3.1, 2.4, Vector(bx, by, OUTER_Z - 2.2))
        lid = lid.cut(thru).cut(csk)

    # Slim ventilation slots above ESP32-P4 & 18650 Battery Bay (cooling + Wi-Fi 6 RF transparency)
    for i in range(6):
        vx = WALL + 18.0 + i * 11.5
        slot_p4 = Part.makeBox(4.0, 26.0, ROOF + 2.0, Vector(vx, WALL + 16.0, OUTER_Z - ROOF - 1.0))
        slot_bat = Part.makeBox(4.0, 16.0, ROOF + 2.0, Vector(vx, WEMOS_Y0 + 9.0, OUTER_Z - ROOF - 1.0))
        lid = lid.cut(slot_p4).cut(slot_bat)

    return lid


def main():
    print(f"Building SynthCtrl Slim Enclosure: {OUTER_X:.1f} x {OUTER_Y:.1f} x {OUTER_Z:.1f} mm")
    bottom, boss_coords = build_bottom_shell()
    top = build_top_lid(boss_coords)

    # Export STEP & STL for both printable parts
    bottom_step = os.path.join(OUT_DIR, "synthctrl_bottom.step")
    top_step = os.path.join(OUT_DIR, "synthctrl_top.step")
    bottom_stl = os.path.join(OUT_DIR, "synthctrl_bottom.stl")
    top_stl = os.path.join(OUT_DIR, "synthctrl_top.stl")

    bottom.exportStep(bottom_step)
    top.exportStep(top_step)
    bottom.exportStl(bottom_stl, 0.05)
    top.exportStl(top_stl, 0.05)

    # Export closed assembly STEP (Bottom + Top) for quick CAD preview
    asm = Part.makeCompound([bottom, top])
    asm.exportStep(os.path.join(OUT_DIR, "synthctrl_enclosure_assembly.step"))

    # Save native FreeCAD project file (.FCStd) with enclosure + placed input hardware models for fit & finish check
    fcstd_path = os.path.join(OUT_DIR, "SynthCtrl_Enclosure.FCStd")
    doc = FreeCAD.newDocument("SynthCtrl_Enclosure")

    obj_bottom = doc.addObject("Part::Feature", "Bottom_Shell")
    obj_bottom.Shape = bottom

    obj_top = doc.addObject("Part::Feature", "Top_Lid")
    obj_top.Shape = top

    # 1. Waveshare ESP32-P4-WIFI6-DEV-KIT (exact STEP placed on standoffs)
    p4_shape = Part.read(os.path.join(ROOT, "ESP32-P4-WIFI6-DEV-KIT_3d-20251112.stp"))
    obj_p4 = doc.addObject("Part::Feature", "ESP32_P4_WIFI6_Board")
    obj_p4.Shape = p4_shape
    obj_p4.Placement = Placement(Vector(P4_X0, P4_Y0, P4_Z0), Rotation())

    # 2. Wemos 18650 Battery Shield V3 (exact STEP rotated flat: native (x,y,z) -> (z,x,y))
    wemos_shape = Part.read(os.path.join(ROOT, "Wemos Battery Shield V3.step"))
    wemos_rot = Rotation(Vector(1, 1, 1), 120)
    obj_wemos = doc.addObject("Part::Feature", "Wemos_18650_Battery_Shield")
    obj_wemos.Shape = wemos_shape
    obj_wemos.Placement = Placement(Vector(WEMOS_X0 + 5.75, WEMOS_Y0 + 1.60, WEMOS_Z0 + 3.00), wemos_rot)

    # 3. SPDT ON-ON Micro Slide Switch (exact STL positioned in left-wall pocket, actuator pointing -X)
    sw_mesh = Mesh.Mesh(os.path.join(ROOT, "SPDT ON-ON Micro Slide Switch v7.stl"))
    obj_sw = doc.addObject("Mesh::Feature", "SPDT_Slide_Switch")
    obj_sw.Mesh = sw_mesh
    sw_rot = Rotation(Vector(0, 1, 0), -90).multiply(Rotation(Vector(0, 0, 1), 90))
    obj_sw.Placement = Placement(Vector(WALL + 1.2, SW_Y_CENTER, SW_Z_CENTER), sw_rot)

    doc.recompute()
    doc.saveAs(fcstd_path)

    print("Placed P4    BB:", obj_p4.Shape.BoundBox)
    print("Placed Wemos BB:", obj_wemos.Shape.BoundBox)
    print("Placed Sw    BB:", obj_sw.Mesh.BoundBox)
    print("Enclosure In BB: X=[%.2f, %.2f] Y=[%.2f, %.2f] Z=[%.2f, %.2f]" % (
        WALL, WALL + INNER_X, WALL, WALL + INNER_Y, FLOOR, FLOOR + INNER_Z))

    FreeCAD.closeDocument(doc.Name)

    print("Bottom BB:", bottom.BoundBox)
    print("Top    BB:", top.BoundBox)
    print("Bottom valid:", bottom.isValid(), "Volume cm3:", round(bottom.Volume / 1000.0, 2))
    print("Top    valid:", top.isValid(), "Volume cm3:", round(top.Volume / 1000.0, 2))
    print("Exported STL, STEP & FCStd files to:", OUT_DIR)


main()
