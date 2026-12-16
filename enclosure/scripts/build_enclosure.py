"""
SynthCtrl Slim Side-by-Side 3D-Printable Enclosure Generator (FreeCAD Python)
Target Hardware:
  - Waveshare ESP32-P4-WIFI6-DEV-KIT (85.0 x 56.5 x 20.0 mm)
  - Wemos 18650 Battery Shield V3   (105.1 x 34.0 x 24.0 mm, 4x M3 mounting holes)
  - SPDT ON-ON Micro Slide Switch   (19.5 x 4.3 x 13.6 mm)

Generates:
  - enclosure/output/synthctrl_bottom.stl & .step
  - enclosure/output/synthctrl_top.stl & .step
  - enclosure/output/synthctrl_enclosure_assembly.step
  - enclosure/output/SynthCtrl_Enclosure.FCStd (with all 3 input hardware models placed)
"""

import os
import FreeCAD
from FreeCAD import Vector, Rotation, Placement
import Part
import Mesh

ROOT = "/home/narioinc/Documents/git-projects/SynthCtrl/enclosure"
OUT_DIR = os.path.join(ROOT, "output")
os.makedirs(OUT_DIR, exist_ok=True)

# ---------------------------------------------------------------------------
# Parametric Dimensions (mm, FDM 0.4 mm nozzle / 0.2 mm layer friendly)
# ---------------------------------------------------------------------------
WALL = 2.4
FLOOR = 2.4
ROOF = 2.4
CORNER_R = 4.5

# Internal cavity:
#   X: 122.0 mm -> leaves >= 7.6 mm clear corner pockets at BOTH left & right of 105.1 mm Wemos Shield!
#   Y: 100.0 mm -> Front bay P4 (56.5 + 1.0) + 7.5 mm divider/boss zone + Rear bay Wemos (34.0 + 1.0)
#   Z: 26.2 mm  -> Wemos 18650 (24.0 mm) + 1.0 mm bottom clearance + 1.2 mm top clearance
INNER_X = 122.0
INNER_Y = 100.0
INNER_Z = 26.2

OUTER_X = INNER_X + 2.0 * WALL   # 126.8 mm
OUTER_Y = INNER_Y + 2.0 * WALL   # 104.8 mm
OUTER_Z = INNER_Z + FLOOR + ROOF # 31.0 mm

SPLIT_Z = FLOOR + 19.6           # Bottom shell height = 22.0 mm; Top lid = 9.0 mm
LIP_H = 2.2
LIP_T = 1.1
LIP_GAP = 0.25

# ESP32-P4 placement: aligned flush to RIGHT inner wall (+X) & FRONT inner wall (-Y)
P4_X0 = WALL + INNER_X - 85.0 - 0.4   # 39.0 mm
P4_Y0 = WALL + 0.5                    # 2.9 mm
P4_Z0 = FLOOR + 4.8                   # PCB top at Z=7.2 mm, PCB bottom at Z=5.6 mm (clears -4.05 mm pins)

# Wemos 18650 Battery Shield V3 placement (rotated flat: native (x,y,z) -> (z,x,y)):
#   Centered in X so X spans [10.6, 115.65] -> completely clear of Left (6.4) & Right (120.4) M3 bosses!
#   Rear edge at Y = 67.4 + 34.0 = 101.4 (1.0 mm clear of rear inner wall at 102.4)
WEMOS_X0 = 10.6
WEMOS_Y0 = WALL + 65.0                # 67.4 mm
WEMOS_Z0 = FLOOR + 1.0                # Lowest underside part at Z=3.4 mm; PCB bottom (Y_native=0) at Z=6.4 mm

# SPDT Slide Switch on Left Wall (-X) in the wide-open bay left of ESP32-P4 (X = 2.4..38.7)
SW_Y_CENTER = WALL + 38.0
SW_Z_CENTER = FLOOR + 11.5


def make_rounded_box(w, d, h, r, x0=0.0, y0=0.0, z0=0.0):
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
    # 1. Outer shell + hollow cavity
    outer = make_rounded_box(OUTER_X, OUTER_Y, SPLIT_Z, CORNER_R)
    inner = make_rounded_box(INNER_X, INNER_Y, SPLIT_Z - FLOOR + 1.0, max(1.5, CORNER_R - WALL),
                             WALL, WALL, FLOOR)
    shell = outer.cut(inner)

    # 2. Interlocking perimeter lip
    lip_outer = make_rounded_box(OUTER_X - 2.0 * LIP_T, OUTER_Y - 2.0 * LIP_T, LIP_H,
                                 max(1.5, CORNER_R - LIP_T), LIP_T, LIP_T, SPLIT_Z)
    lip_inner = make_rounded_box(INNER_X, INNER_Y, LIP_H + 1.0, max(1.5, CORNER_R - WALL),
                                 WALL, WALL, SPLIT_Z - 0.5)
    shell = shell.fuse(lip_outer.cut(lip_inner))

    # 3. 4x Enclosure M3 Screw Bosses (100% outside BOTH P4 and Wemos footprints!)
    boss_r = 3.4
    insert_r = 2.05
    boss_inset = WALL + boss_r + 0.5  # 6.3 mm from outer edges
    boss_coords = [
        (boss_inset, boss_inset),                     # Front-Left  (6.3, 6.3)
        (OUTER_X - boss_inset, WALL + 61.0),          # Mid-Right   (120.5, 63.4) — between P4 (59.4) & Wemos (67.4)
        (boss_inset, OUTER_Y - boss_inset),           # Rear-Left   (6.3, 98.5) — clear left of Wemos (10.6)
        (OUTER_X - boss_inset, OUTER_Y - boss_inset), # Rear-Right  (120.5, 98.5) — clear right of Wemos (115.65)
    ]
    for bx, by in boss_coords:
        shell = shell.fuse(Part.makeCylinder(boss_r, SPLIT_Z - FLOOR, Vector(bx, by, FLOOR)))

    # 4. Internal Divider Rib between P4 Bay and 18650 Battery Bay (with 18 mm wire-routing channel)
    div_y = WALL + 59.5  # 61.9..64.1 mm (between P4 YMax=59.4 and Wemos YMin=67.4)
    div_h = 10.5
    div_t = 2.2
    divider = Part.makeBox(INNER_X - 10.0, div_t, div_h, Vector(WALL, div_y, FLOOR))
    wire_notch = Part.makeBox(18.0, div_t + 2.0, div_h - 2.0, Vector(WALL + 14.0, div_y - 1.0, FLOOR + 2.0))
    shell = shell.fuse(divider.cut(wire_notch))

    # 5. 4x ESP32-P4 PCB Mounting Standoffs (exact 58x49 mm hole pattern from STEP)
    p4_holes = [(3.5, 3.5), (3.5, 52.5), (61.5, 3.5), (61.5, 52.5)]
    p4_post_h = (P4_Z0 - 1.6) - FLOOR  # 3.2 mm
    for hx, hy in p4_holes:
        sx, sy = P4_X0 + hx, P4_Y0 + hy
        shell = shell.fuse(Part.makeCylinder(3.0, p4_post_h, Vector(sx, sy, FLOOR)))
        shell = shell.fuse(Part.makeCylinder(1.2, p4_post_h + 1.2, Vector(sx, sy, FLOOR)))

    # 6. 4x Wemos 18650 Battery Shield M3 Screw Posts (exact native holes: x=2.7/28.0, z=2.0/97.3, r=1.5 mm)
    #    Under cyclic rotation (x,y,z)->(z,x,y) + shift (WEMOS_X0+5.75, WEMOS_Y0+1.60, WEMOS_Z0+3.00):
    #      encl_x = WEMOS_X0 + 5.75 + z_native
    #      encl_y = WEMOS_Y0 + 1.60 + x_native
    #      PCB bottom face sits at Z = WEMOS_Z0 + 3.00 (height above FLOOR = 4.0 mm)
    wemos_holes_native = [(2.7, 2.0), (28.0, 2.0), (2.7, 97.3), (28.0, 97.3)]
    wemos_post_h = (WEMOS_Z0 + 3.00) - FLOOR  # 4.0 mm
    for nx, nz in wemos_holes_native:
        wx = WEMOS_X0 + 5.75 + nz
        wy = WEMOS_Y0 + 1.60 + nx
        shell = shell.fuse(Part.makeCylinder(2.8, wemos_post_h, Vector(wx, wy, FLOOR)))

    # 7. SPDT Slide Switch Retaining Backstop on Left Wall (-X)
    sw_backstop = Part.makeBox(2.0, 21.0, 12.0, Vector(WALL + 9.5, SW_Y_CENTER - 10.5, FLOOR))
    shell = shell.fuse(sw_backstop)

    # --- CUTOUTS ---
    # A. Front Wall (-Y) — ESP32-P4 USB-C #1, USB-C #2, Audio/SD
    shell = cut_box(shell, P4_X0 + 5.2, -1.0, P4_Z0 - 1.8, 12.4, WALL + 2.5, 7.2)
    shell = cut_box(shell, P4_X0 + 21.0, -1.0, P4_Z0 - 1.8, 12.4, WALL + 2.5, 7.2)
    shell = cut_box(shell, P4_X0 + 48.8, -1.0, P4_Z0 - 1.2, 9.8, WALL + 2.5, 7.6)

    # B. Right Wall (+X) — ESP32-P4 Dual USB-A Host + RJ45 Ethernet
    shell = cut_box(shell, OUTER_X - WALL - 1.5, P4_Y0 + 0.8, P4_Z0 - 3.4, WALL + 3.0, 16.6, 20.0)
    shell = cut_box(shell, OUTER_X - WALL - 1.5, P4_Y0 + 18.8, P4_Z0 - 3.4, WALL + 3.0, 16.6, 20.0)
    shell = cut_box(shell, OUTER_X - WALL - 1.5, P4_Y0 + 37.0, P4_Z0 - 4.3, WALL + 3.0, 17.6, 18.2)

    # C. Left Wall (-X) — P4 BOOT/RST + SPDT Power Slide Switch (slot + 2x M2 holes)
    shell = cut_box(shell, -1.0, P4_Y0 + 6.0, P4_Z0 - 1.0, WALL + 2.5, 12.5, 6.0)
    shell = cut_box(shell, -1.0, SW_Y_CENTER - 5.5, SW_Z_CENTER - 2.3, WALL + 3.0, 11.0, 4.6)
    for dy in (-7.5, 7.5):
        sh = Part.makeCylinder(1.1, WALL + 4.0, Vector(-1.0, SW_Y_CENTER + dy, SW_Z_CENTER), Vector(1, 0, 0))
        shell = shell.cut(sh)

    # D. Rear Wall (+Y) — Wemos 18650 Micro-USB Charging Port + Charge Status LED
    #    Micro-USB lands at X = WEMOS_X0 + 5.75 + [85.36, 93.14] = WEMOS_X0 + [91.11, 98.89]
    shell = cut_box(shell, WEMOS_X0 + 89.2, OUTER_Y - WALL - 1.5, WEMOS_Z0 - 0.5, 11.5, WALL + 3.0, 6.2)
    led_hole = Part.makeCylinder(1.8, WALL + 3.0, Vector(WEMOS_X0 + 83.0, OUTER_Y - WALL - 1.5, WEMOS_Z0 + 3.5), Vector(0, 1, 0))
    shell = shell.cut(led_hole)

    # E. Drill M3 Heat-Set Insert holes into the 4 enclosure screw bosses
    for bx, by in boss_coords:
        shell = shell.cut(Part.makeCylinder(insert_r, 8.0, Vector(bx, by, SPLIT_Z - 7.5)))

    # F. Drill M2.5 screw pilot holes in P4 standoffs
    for hx, hy in p4_holes:
        shell = shell.cut(Part.makeCylinder(0.9, p4_post_h + 2.0, Vector(P4_X0 + hx, P4_Y0 + hy, FLOOR + 0.8)))

    # G. Drill M2.5/M3 screw pilot holes (Ø2.4 mm) in the 4 Wemos mounting posts
    for nx, nz in wemos_holes_native:
        wx = WEMOS_X0 + 5.75 + nz
        wy = WEMOS_Y0 + 1.60 + nx
        shell = shell.cut(Part.makeCylinder(1.2, wemos_post_h + 0.5, Vector(wx, wy, FLOOR + 0.6)))

    return shell, boss_coords


def build_top_lid(boss_coords):
    lid_h = OUTER_Z - SPLIT_Z
    outer = make_rounded_box(OUTER_X, OUTER_Y, lid_h, CORNER_R, 0.0, 0.0, SPLIT_Z)
    inner = make_rounded_box(INNER_X, INNER_Y, lid_h - ROOF + 0.5, max(1.5, CORNER_R - WALL),
                             WALL, WALL, SPLIT_Z - 0.5)
    lid = outer.cut(inner)

    groove = make_rounded_box(OUTER_X - 2.0 * (LIP_T - LIP_GAP),
                              OUTER_Y - 2.0 * (LIP_T - LIP_GAP),
                              LIP_H + 0.3,
                              max(1.5, CORNER_R - (LIP_T - LIP_GAP)),
                              LIP_T - LIP_GAP, LIP_T - LIP_GAP, SPLIT_Z - 0.1)
    lid = lid.cut(groove)

    # Top clearance notches on Right Wall (+X) where Dual USB-A Host ports rise above SPLIT_Z
    lid = cut_box(lid, OUTER_X - WALL - 1.5, P4_Y0 + 0.8, SPLIT_Z - 0.5, WALL + 3.0, 16.6, 4.2)
    lid = cut_box(lid, OUTER_X - WALL - 1.5, P4_Y0 + 18.8, SPLIT_Z - 0.5, WALL + 3.0, 16.6, 4.2)

    # 4x M3 Countersunk Screw Holes + internal boss pads
    for bx, by in boss_coords:
        lid = lid.fuse(Part.makeCylinder(3.4, lid_h - LIP_H - 0.3, Vector(bx, by, SPLIT_Z + LIP_H + 0.3)))
        lid = lid.cut(Part.makeCylinder(1.65, lid_h + 2.0, Vector(bx, by, SPLIT_Z - 1.0)))
        lid = lid.cut(Part.makeCylinder(3.1, 2.4, Vector(bx, by, OUTER_Z - 2.2)))

    # Ventilation slots over ESP32-P4 & 18650 Battery Bay
    for i in range(6):
        vx = WALL + 24.0 + i * 12.0
        lid = cut_box(lid, vx, WALL + 16.0, OUTER_Z - ROOF - 1.0, 4.0, 26.0, ROOF + 2.0)
        lid = cut_box(lid, vx, WEMOS_Y0 + 8.0, OUTER_Z - ROOF - 1.0, 4.0, 16.0, ROOF + 2.0)

    return lid


def main():
    print(f"Building SynthCtrl Slim Enclosure: {OUTER_X:.1f} x {OUTER_Y:.1f} x {OUTER_Z:.1f} mm")
    bottom, boss_coords = build_bottom_shell()
    top = build_top_lid(boss_coords)

    bottom.exportStep(os.path.join(OUT_DIR, "synthctrl_bottom.step"))
    top.exportStep(os.path.join(OUT_DIR, "synthctrl_top.step"))
    bottom.exportStl(os.path.join(OUT_DIR, "synthctrl_bottom.stl"), 0.05)
    top.exportStl(os.path.join(OUT_DIR, "synthctrl_top.stl"), 0.05)
    Part.makeCompound([bottom, top]).exportStep(os.path.join(OUT_DIR, "synthctrl_enclosure_assembly.step"))

    # Save native FreeCAD project file (.FCStd) with all 3 placed hardware models
    fcstd_path = os.path.join(OUT_DIR, "SynthCtrl_Enclosure.FCStd")
    doc = FreeCAD.newDocument("SynthCtrl_Enclosure")

    obj_bottom = doc.addObject("Part::Feature", "Bottom_Shell")
    obj_bottom.Shape = bottom
    obj_top = doc.addObject("Part::Feature", "Top_Lid")
    obj_top.Shape = top

    p4_shape = Part.read(os.path.join(ROOT, "ESP32-P4-WIFI6-DEV-KIT_3d-20251112.stp"))
    obj_p4 = doc.addObject("Part::Feature", "ESP32_P4_WIFI6_Board")
    obj_p4.Shape = p4_shape
    obj_p4.Placement = Placement(Vector(P4_X0, P4_Y0, P4_Z0), Rotation())

    wemos_shape = Part.read(os.path.join(ROOT, "Wemos Battery Shield V3.step"))
    wemos_rot = Rotation(Vector(1, 1, 1), 120)
    obj_wemos = doc.addObject("Part::Feature", "Wemos_18650_Battery_Shield")
    obj_wemos.Shape = wemos_shape
    obj_wemos.Placement = Placement(Vector(WEMOS_X0 + 5.75, WEMOS_Y0 + 1.60, WEMOS_Z0 + 3.00), wemos_rot)

    sw_mesh = Mesh.Mesh(os.path.join(ROOT, "SPDT ON-ON Micro Slide Switch v7.stl"))
    obj_sw = doc.addObject("Mesh::Feature", "SPDT_Slide_Switch")
    obj_sw.Mesh = sw_mesh
    sw_rot = Rotation(Vector(0, 1, 0), -90).multiply(Rotation(Vector(0, 0, 1), 90))
    obj_sw.Placement = Placement(Vector(WALL + 1.2, SW_Y_CENTER, SW_Z_CENTER), sw_rot)

    doc.recompute()
    doc.saveAs(fcstd_path)

    # Automated 3D boolean interference check between Wemos Shield and Bottom/Top shells!
    wemos_placed = obj_wemos.Shape
    inter_wemos_bot = bottom.common(wemos_placed).Volume
    inter_wemos_top = top.common(wemos_placed).Volume

    print("Placed P4    BB:", obj_p4.Shape.BoundBox)
    print("Placed Wemos BB:", wemos_placed.BoundBox)
    print("Placed Sw    BB:", obj_sw.Mesh.BoundBox)
    print("Enclosure In BB: X=[%.2f, %.2f] Y=[%.2f, %.2f] Z=[%.2f, %.2f]" % (
        WALL, WALL + INNER_X, WALL, WALL + INNER_Y, FLOOR, FLOOR + INNER_Z))
    print(f"3D Interference Check -> Wemos vs Bottom: {inter_wemos_bot:.3f} mm3 | Wemos vs Top: {inter_wemos_top:.3f} mm3")

    FreeCAD.closeDocument(doc.Name)


main()
