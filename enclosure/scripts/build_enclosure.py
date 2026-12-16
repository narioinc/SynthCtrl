"""
SynthCtrl Slim Side-by-Side 3D-Printable Enclosure Generator (FreeCAD Python)
Target Hardware:
  - Waveshare ESP32-P4-WIFI6-DEV-KIT (85.0 x 56.5 x 20.0 mm)
  - Wemos 18650 Battery Shield V3   (105.1 x 34.0 x 24.0 mm, 4x M3 mounting holes)
  - SPDT ON-ON Micro Slide Switch   (19.5 x 4.3 x 13.6 mm, 2x M2 flange holes)

Generates:
  - enclosure/output/synthctrl_bottom.stl & .step
  - enclosure/output/synthctrl_top.stl & .step
  - enclosure/output/synthctrl_buttons.stl & .step (2x captive BOOT/RST push-rods)
  - enclosure/output/synthctrl_enclosure_assembly.step
  - enclosure/output/SynthCtrl_Enclosure.FCStd (full assembly + all 3 hardware models)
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
P4_Z0 = FLOOR + 4.8                   # PCB top at Z=7.2 mm, PCB bottom at Z=5.6 mm

# Exact ESP32-P4 side-actuated BOOT & RST tactile button centers (from STEP solids 1001 & 1002)
BTN1_Y = P4_Y0 + 9.18                 # 12.08 mm
BTN2_Y = P4_Y0 + 14.78                # 17.68 mm
BTN_Z  = P4_Z0 + 1.40                 # 8.60 mm (button center Z)
BTN_FACE_X = P4_X0 - 0.29             # 38.71 mm (outer tactile actuator face)

# Wemos 18650 Battery Shield V3 placement (rotated flat: native (x,y,z) -> (z,x,y))
WEMOS_X0 = 10.6
WEMOS_Y0 = WALL + 65.0                # 67.4 mm
WEMOS_Z0 = FLOOR + 1.0                # PCB bottom (Y_native=0) at Z=6.4 mm

# SPDT Slide Switch on Left Wall (-X) in wide-open bay left of ESP32-P4 (no blocking backstop!)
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


def make_push_rod(y_center):
    """
    Captive 3D-printable push-rod bridging Left Wall (X=-1.8) to P4 tactile button (X=38.3).
    Flat-bottomed cross-section prints flat on the bed with zero supports.
    """
    shaft_w = 3.2
    shaft_h = 3.2
    z_bot = BTN_Z - shaft_h / 2.0  # 7.00 mm

    # External thumb cap + shaft passing through Left Wall (X = -1.8 .. 38.3, gap = 0.41 mm to button)
    rod = Part.makeBox(40.1, shaft_w, shaft_h, Vector(-1.8, y_center - shaft_w / 2.0, z_bot))

    # Captive stop collar just inside Left Wall (X = 2.7 .. 4.9) so rod cannot fall out
    collar_w = 5.0
    collar_h = 4.6
    collar = Part.makeBox(2.2, collar_w, collar_h,
                          Vector(WALL + 0.3, y_center - collar_w / 2.0, BTN_Z - collar_h / 2.0))
    return rod.fuse(collar)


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

    # 3. 4x Enclosure M3 Screw Bosses (100% outside BOTH P4 and Wemos footprints)
    boss_r = 3.4
    insert_r = 2.05
    boss_inset = WALL + boss_r + 0.5  # 6.3 mm
    boss_coords = [
        (boss_inset, boss_inset),                     # Front-Left  (6.3, 6.3)
        (OUTER_X - boss_inset, WALL + 61.0),          # Mid-Right   (120.5, 63.4)
        (boss_inset, OUTER_Y - boss_inset),           # Rear-Left   (6.3, 98.5)
        (OUTER_X - boss_inset, OUTER_Y - boss_inset), # Rear-Right  (120.5, 98.5)
    ]
    for bx, by in boss_coords:
        shell = shell.fuse(Part.makeCylinder(boss_r, SPLIT_Z - FLOOR, Vector(bx, by, FLOOR)))

    # 4. Internal Divider Rib between P4 Bay and 18650 Battery Bay (with 18 mm wire-routing channel)
    div_y = WALL + 59.5
    div_h = 10.5
    div_t = 2.2
    divider = Part.makeBox(INNER_X - 10.0, div_t, div_h, Vector(WALL, div_y, FLOOR))
    wire_notch = Part.makeBox(18.0, div_t + 2.0, div_h - 2.0, Vector(WALL + 14.0, div_y - 1.0, FLOOR + 2.0))
    shell = shell.fuse(divider.cut(wire_notch))

    # 5. 4x ESP32-P4 PCB Mounting Standoffs (exact 58x49 mm hole pattern)
    p4_holes = [(3.5, 3.5), (3.5, 52.5), (61.5, 3.5), (61.5, 52.5)]
    p4_post_h = (P4_Z0 - 1.6) - FLOOR  # 3.2 mm
    for hx, hy in p4_holes:
        sx, sy = P4_X0 + hx, P4_Y0 + hy
        shell = shell.fuse(Part.makeCylinder(3.0, p4_post_h, Vector(sx, sy, FLOOR)))
        shell = shell.fuse(Part.makeCylinder(1.2, p4_post_h + 1.2, Vector(sx, sy, FLOOR)))

    # 6. 4x Wemos 18650 Battery Shield M3 Screw Posts (exact 95.3 x 25.3 mm hole pattern)
    wemos_holes_native = [(2.7, 2.0), (28.0, 2.0), (2.7, 97.3), (28.0, 97.3)]
    wemos_post_h = (WEMOS_Z0 + 3.00) - FLOOR  # 4.0 mm
    for nx, nz in wemos_holes_native:
        wx = WEMOS_X0 + 5.75 + nz
        wy = WEMOS_Y0 + 1.60 + nx
        shell = shell.fuse(Part.makeCylinder(2.8, wemos_post_h, Vector(wx, wy, FLOOR)))

    # 7. Open-Top U-Channel Guide Crib for BOOT & RST Push-Rods (drop-in installation from top!)
    #    Positioned at X = 15.0 .. 31.0 (completely clear of left-wall switch & P4 PCB)
    guide_x = 15.0
    guide_len = 16.0
    guide_y0 = BTN1_Y - 3.6
    guide_y1 = BTN2_Y + 3.6
    guide_top_z = BTN_Z + 1.9
    guide_block = Part.makeBox(guide_len, guide_y1 - guide_y0, guide_top_z - FLOOR,
                               Vector(guide_x, guide_y0, FLOOR))
    # Cut 2 open-top U-channels (3.8 mm wide -> 0.3 mm clearance per side for 3.2 mm rod)
    slot_w = 3.8
    slot_floor_z = BTN_Z - 1.85  # 0.25 mm clearance under rod bottom (7.00 mm)
    for by in (BTN1_Y, BTN2_Y):
        guide_block = cut_box(guide_block, guide_x - 1.0, by - slot_w / 2.0, slot_floor_z,
                              guide_len + 2.0, slot_w, guide_top_z - slot_floor_z + 2.0)
    shell = shell.fuse(guide_block)

    # --- CUTOUTS ---
    # A. Front Wall (-Y) — ESP32-P4 USB-C #1, USB-C #2, Audio/SD
    shell = cut_box(shell, P4_X0 + 5.2, -1.0, P4_Z0 - 1.8, 12.4, WALL + 2.5, 7.2)
    shell = cut_box(shell, P4_X0 + 21.0, -1.0, P4_Z0 - 1.8, 12.4, WALL + 2.5, 7.2)
    shell = cut_box(shell, P4_X0 + 48.8, -1.0, P4_Z0 - 1.2, 9.8, WALL + 2.5, 7.6)

    # B. Right Wall (+X) — ESP32-P4 Dual USB-A Host + RJ45 Ethernet
    shell = cut_box(shell, OUTER_X - WALL - 1.5, P4_Y0 + 0.8, P4_Z0 - 3.4, WALL + 3.0, 16.6, 20.0)
    shell = cut_box(shell, OUTER_X - WALL - 1.5, P4_Y0 + 18.8, P4_Z0 - 3.4, WALL + 3.0, 16.6, 20.0)
    shell = cut_box(shell, OUTER_X - WALL - 1.5, P4_Y0 + 37.0, P4_Z0 - 4.3, WALL + 3.0, 17.6, 18.2)

    # C. Left Wall (-X) — 2x Push-Rod Button Holes (BOOT & RST) + SPDT Power Slide Switch
    #    Clean 3.8 x 3.8 mm square holes for the captive push-rods (0.3 mm per-side clearance)
    for by in (BTN1_Y, BTN2_Y):
        shell = cut_box(shell, -1.0, by - 1.9, BTN_Z - 1.9, WALL + 2.5, 3.8, 3.8)
    #    SPDT Slide Switch Actuator Slot + 2x M2 mounting flange holes (zero blocking backstop!)
    shell = cut_box(shell, -1.0, SW_Y_CENTER - 5.5, SW_Z_CENTER - 2.3, WALL + 3.0, 11.0, 4.6)
    for dy in (-7.5, 7.5):
        sh = Part.makeCylinder(1.1, WALL + 4.0, Vector(-1.0, SW_Y_CENTER + dy, SW_Z_CENTER), Vector(1, 0, 0))
        shell = shell.cut(sh)

    # D. Rear Wall (+Y) — Wemos 18650 Micro-USB Charging Port + Charge Status LED
    shell = cut_box(shell, WEMOS_X0 + 89.2, OUTER_Y - WALL - 1.5, WEMOS_Z0 - 0.5, 11.5, WALL + 3.0, 6.2)
    led_hole = Part.makeCylinder(1.8, WALL + 3.0, Vector(WEMOS_X0 + 83.0, OUTER_Y - WALL - 1.5, WEMOS_Z0 + 3.5), Vector(0, 1, 0))
    shell = shell.cut(led_hole)

    # E. Drill M3 Heat-Set Insert holes into the 4 enclosure screw bosses
    for bx, by in boss_coords:
        shell = shell.cut(Part.makeCylinder(insert_r, 8.0, Vector(bx, by, SPLIT_Z - 7.5)))

    # F. Drill M2.5 screw pilot holes in P4 standoffs
    for hx, hy in p4_holes:
        shell = shell.cut(Part.makeCylinder(0.9, p4_post_h + 2.0, Vector(P4_X0 + hx, P4_Y0 + hy, FLOOR + 0.8)))

    # G. Drill M2.5/M3 screw pilot holes in the 4 Wemos mounting posts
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

    # Top-Lid Push-Rod Retainer Fin: reaches down to 0.35 mm above the push-rods (Z=10.55)
    # so the rods drop easily into the open U-channels during assembly, then are fully captive
    # on all 4 sides once the lid closes (prints vertically upward with zero supports!)
    fin_bot_z = BTN_Z + 1.6 + 0.35  # 10.55 mm (0.35 mm vertical running clearance above 10.20 mm rods)
    fin_h = (OUTER_Z - ROOF) - fin_bot_z
    retainer_fin = Part.makeBox(12.0, (BTN2_Y + 3.0) - (BTN1_Y - 3.0), fin_h,
                                Vector(17.0, BTN1_Y - 3.0, fin_bot_z))
    lid = lid.fuse(retainer_fin)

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
    btn_rst = make_push_rod(BTN1_Y)
    btn_boot = make_push_rod(BTN2_Y)
    buttons_pair = Part.makeCompound([btn_rst, btn_boot])

    bottom.exportStep(os.path.join(OUT_DIR, "synthctrl_bottom.step"))
    top.exportStep(os.path.join(OUT_DIR, "synthctrl_top.step"))
    buttons_pair.exportStep(os.path.join(OUT_DIR, "synthctrl_buttons.step"))

    bottom.exportStl(os.path.join(OUT_DIR, "synthctrl_bottom.stl"), 0.05)
    top.exportStl(os.path.join(OUT_DIR, "synthctrl_top.stl"), 0.05)
    buttons_pair.exportStl(os.path.join(OUT_DIR, "synthctrl_buttons.stl"), 0.05)
    Part.makeCompound([bottom, top, btn_rst, btn_boot]).exportStep(
        os.path.join(OUT_DIR, "synthctrl_enclosure_assembly.step")
    )

    # Save native FreeCAD project file (.FCStd) with enclosure + push-rods + all 3 hardware models
    fcstd_path = os.path.join(OUT_DIR, "SynthCtrl_Enclosure.FCStd")
    doc = FreeCAD.newDocument("SynthCtrl_Enclosure")

    obj_bottom = doc.addObject("Part::Feature", "Bottom_Shell")
    obj_bottom.Shape = bottom
    obj_top = doc.addObject("Part::Feature", "Top_Lid")
    obj_top.Shape = top
    obj_btn1 = doc.addObject("Part::Feature", "RST_PushRod")
    obj_btn1.Shape = btn_rst
    obj_btn2 = doc.addObject("Part::Feature", "BOOT_PushRod")
    obj_btn2.Shape = btn_boot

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

    # Automated 3D boolean interference checks
    wemos_placed = obj_wemos.Shape
    inter_wemos_bot = bottom.common(wemos_placed).Volume
    inter_wemos_top = top.common(wemos_placed).Volume
    inter_btn1_bot  = bottom.common(btn_rst).Volume
    inter_btn2_bot  = bottom.common(btn_boot).Volume
    inter_btn1_top  = top.common(btn_rst).Volume
    inter_btn2_top  = top.common(btn_boot).Volume

    print(f"3D Interference -> Wemos/Bot: {inter_wemos_bot:.3f} mm3 | Wemos/Top: {inter_wemos_top:.3f} mm3")
    print(f"3D Interference -> RST_Rod/Bot: {inter_btn1_bot:.3f} mm3 | RST_Rod/Top: {inter_btn1_top:.3f} mm3")
    print(f"3D Interference -> BOOT_Rod/Bot: {inter_btn2_bot:.3f} mm3 | BOOT_Rod/Top: {inter_btn2_top:.3f} mm3")
    FreeCAD.closeDocument(doc.Name)


main()
