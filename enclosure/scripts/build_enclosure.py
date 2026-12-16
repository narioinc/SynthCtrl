"""
SynthCtrl Slim Side-by-Side 3D-Printable Enclosure Generator (FreeCAD Python)
Follows cad-skill FDM/DFA invariants:
  - Exact STEP-verified coordinates for Waveshare ESP32-P4-WIFI6-DEV-KIT,
    Wemos 18650 Battery Shield V3, and SPDT ON-ON Micro Slide Switch
  - Chunky-cable overmold port cutouts (merged dual USB-C stadium cutout,
    accessible Wemos Micro-USB charging input on Rear Wall + USB-A 5V out on Left Wall,
    Dual USB-A Host + RJ45 on Right Wall split cleanly across Bottom & Top)
  - 4x ESP32-P4 standoffs + 4x Wemos M3 screw posts + 4x zero-clash SHCS M3 lid bosses
  - 2x captive BOOT/RST push-rods with open-top U-channel guide + Top-Lid retainer fin
  - Automated 3D boolean interference assertions (all == 0.000 mm3) & STL mesh checks
  - Exports bed-ready STLs (build-plate face on Z=0), STEPs, and assembled .FCStd with
    Reference_Components group.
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
# Parametric Dimensions (mm, FDM 0.4 mm nozzle / 0.2 mm layer)
# ---------------------------------------------------------------------------
NOZZLE = 0.4
XY_TOL = 0.3
WALL = 2.4       # 6x nozzle width
FLOOR = 2.4
ROOF = 2.4
CORNER_R = 4.5

INNER_X = 122.0
INNER_Y = 100.0
INNER_Z = 26.2

OUTER_X = INNER_X + 2.0 * WALL   # 126.8 mm
OUTER_Y = INNER_Y + 2.0 * WALL   # 104.8 mm
OUTER_Z = INNER_Z + FLOOR + ROOF # 31.0 mm

SPLIT_Z = FLOOR + 19.6           # Bottom = 22.0 mm, Top = 9.0 mm
LIP_H = 2.2
LIP_T = 1.1
LIP_GAP = 0.3                    # XY_TOL snap-fit clearance

# ESP32-P4 placement: flush to RIGHT inner wall (+X) & FRONT inner wall (-Y)
P4_X0 = WALL + INNER_X - 85.0 - 0.4   # 39.0 mm
P4_Y0 = WALL + 0.5                    # 2.9 mm
P4_Z0 = FLOOR + 4.8                   # PCB top at Z=7.2 mm, PCB bottom at Z=5.6 mm

# Exact ESP32-P4 side-actuated BOOT & RST tactile button centers (from STEP solids 1001 & 1002)
BTN1_Y = P4_Y0 + 9.18                 # 12.08 mm
BTN2_Y = P4_Y0 + 14.78                # 17.68 mm
BTN_Z  = P4_Z0 + 1.40                 # 8.60 mm

# Wemos 18650 Battery Shield V3 placement (rotated flat: native (x,y,z) -> (z,x,y)):
#   X_min = 3.5 mm -> USB-A 5V Out sits 1.1 mm from inner Left Wall (100% accessible via Left Wall cutout!)
#   PCB starts at X = 3.5 + 5.75 = 9.25 mm -> Rear-Left M3 boss at X=5.8 (r=3.2 -> XMax=9.0) has ZERO clash!
#   Rear-Right ends at X = 3.5 + 105.05 = 108.55 mm -> Rear-Right M3 boss at X=120.5 has 12 mm clearance!
#   Y_min = 68.0 mm -> Y_max = 102.0 mm (0.4 mm from rear inner wall) -> Micro-USB charging input right at Rear Wall!
WEMOS_X0 = 3.5
WEMOS_Y0 = WALL + 65.6                # 68.0 mm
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
    """Captive 3D-printable push-rod bridging Left Wall (X=-1.8) to P4 tactile button (X=38.3)."""
    shaft_w = 3.2
    shaft_h = 3.2
    z_bot = BTN_Z - shaft_h / 2.0  # 7.00 mm
    rod = Part.makeBox(40.1, shaft_w, shaft_h, Vector(-1.8, y_center - shaft_w / 2.0, z_bot))
    collar_w = 5.0
    collar_h = 4.6
    collar = Part.makeBox(2.2, collar_w, collar_h,
                          Vector(WALL + 0.3, y_center - collar_w / 2.0, BTN_Z - collar_h / 2.0))
    return rod.fuse(collar)


def make_shared_right_port_cutouts():
    """
    Port cutouts on Right Wall (+X) that span across SPLIT_Z.
    Per cad-skill invariant: subtract the SAME cutout solid from BOTH Bottom_Shell and Top_Lid.
    """
    c1 = Part.makeBox(WALL + 3.0, 16.8, 20.4, Vector(OUTER_X - WALL - 1.5, P4_Y0 + 0.7, P4_Z0 - 3.5))
    c2 = Part.makeBox(WALL + 3.0, 16.8, 20.4, Vector(OUTER_X - WALL - 1.5, P4_Y0 + 18.7, P4_Z0 - 3.5))
    c3 = Part.makeBox(WALL + 3.0, 17.8, 18.4, Vector(OUTER_X - WALL - 1.5, P4_Y0 + 36.9, P4_Z0 - 4.4))
    return c1.fuse(c2).fuse(c3)


def build_bottom_shell():
    # --- UNION ALL STRUCTURAL GEOMETRY FIRST (cad-skill Gate 3.4: Cutouts LAST) ---
    outer = make_rounded_box(OUTER_X, OUTER_Y, SPLIT_Z, CORNER_R)
    inner = make_rounded_box(INNER_X, INNER_Y, SPLIT_Z - FLOOR + 1.0, max(1.5, CORNER_R - WALL),
                             WALL, WALL, FLOOR)
    shell = outer.cut(inner)

    # Interlocking perimeter lip
    lip_outer = make_rounded_box(OUTER_X - 2.0 * LIP_T, OUTER_Y - 2.0 * LIP_T, LIP_H,
                                 max(1.5, CORNER_R - LIP_T), LIP_T, LIP_T, SPLIT_Z)
    lip_inner = make_rounded_box(INNER_X, INNER_Y, LIP_H + 1.0, max(1.5, CORNER_R - WALL),
                                 WALL, WALL, SPLIT_Z - 0.5)
    shell = shell.fuse(lip_outer.cut(lip_inner))

    # 4x Enclosure M3 Screw Bosses (100% clear of BOTH P4 and Wemos PCBs & USB-A!)
    boss_r = 3.2
    insert_r = 2.05
    boss_coords = [
        (6.0, 6.0),                  # Front-Left
        (OUTER_X - 6.0, 63.4),       # Mid-Right (between P4 YMax=59.4 & Wemos YMin=68.0)
        (5.8, OUTER_Y - 6.0),        # Rear-Left (XMax=9.0 < Wemos PCB XMin=9.25; YMin=95.6 > USB-A YMax=91.5)
        (OUTER_X - 6.0, OUTER_Y - 6.0), # Rear-Right (XMin=117.6 > Wemos XMax=108.55)
    ]
    for bx, by in boss_coords:
        shell = shell.fuse(Part.makeCylinder(boss_r, SPLIT_Z - FLOOR, Vector(bx, by, FLOOR)))

    # Internal Divider Rib between P4 Bay and 18650 Battery Bay (with 18 mm wire-routing channel)
    div_y = WALL + 59.5  # 61.9..64.1 mm
    div_h = 10.5
    div_t = 2.2
    divider = Part.makeBox(INNER_X - 10.0, div_t, div_h, Vector(WALL, div_y, FLOOR))
    wire_notch = Part.makeBox(18.0, div_t + 2.0, div_h - 2.0, Vector(WALL + 14.0, div_y - 1.0, FLOOR + 2.0))
    shell = shell.fuse(divider.cut(wire_notch))

    # 4x ESP32-P4 PCB Mounting Standoffs (exact 58x49 mm hole pattern)
    p4_holes = [(3.5, 3.5), (3.5, 52.5), (61.5, 3.5), (61.5, 52.5)]
    p4_post_h = (P4_Z0 - 1.6) - FLOOR  # 3.2 mm
    for hx, hy in p4_holes:
        sx, sy = P4_X0 + hx, P4_Y0 + hy
        shell = shell.fuse(Part.makeCylinder(3.0, p4_post_h, Vector(sx, sy, FLOOR)))
        shell = shell.fuse(Part.makeCylinder(1.2, p4_post_h + 1.2, Vector(sx, sy, FLOOR)))

    # 4x Wemos 18650 Battery Shield M3 Screw Posts (exact 95.3 x 25.3 mm hole pattern)
    wemos_holes_native = [(2.7, 2.0), (28.0, 2.0), (2.7, 97.3), (28.0, 97.3)]
    wemos_post_h = (WEMOS_Z0 + 3.00) - FLOOR  # 4.0 mm
    for nx, nz in wemos_holes_native:
        wx = WEMOS_X0 + 5.75 + nz
        wy = WEMOS_Y0 + 1.60 + nx
        shell = shell.fuse(Part.makeCylinder(2.8, wemos_post_h, Vector(wx, wy, FLOOR)))

    # Open-Top U-Channel Guide Crib for BOOT & RST Push-Rods
    guide_x = 15.0
    guide_len = 16.0
    guide_y0 = BTN1_Y - 3.6
    guide_y1 = BTN2_Y + 3.6
    guide_top_z = BTN_Z + 1.9
    guide_block = Part.makeBox(guide_len, guide_y1 - guide_y0, guide_top_z - FLOOR,
                               Vector(guide_x, guide_y0, FLOOR))
    slot_w = 3.8
    slot_floor_z = BTN_Z - 1.85
    for by in (BTN1_Y, BTN2_Y):
        guide_block = cut_box(guide_block, guide_x - 1.0, by - slot_w / 2.0, slot_floor_z,
                              guide_len + 2.0, slot_w, guide_top_z - slot_floor_z + 2.0)
    shell = shell.fuse(guide_block)

    # --- SUBTRACT ALL PORT CUTOUTS & FASTENER HOLES LAST ---
    # A. Front Wall (-Y):
    #    Merged chunky-cable stadium opening for Dual USB-C #1 (X=45.6..55.2) + USB-C #2 (X=61.4..71.0)
    #    (Per cad-skill: bridge between 14 mm overmolds would be < 2.0 mm, so merge into one 30.0 x 8.4 mm opening!)
    shell = cut_box(shell, P4_X0 + 4.4, -1.0, P4_Z0 - 2.0, 30.0, WALL + 2.5, 8.4)
    #    Audio / SD cutout (X=88.7..96.6, Z=6.7..12.5 -> 11.2 x 8.4 mm)
    shell = cut_box(shell, P4_X0 + 48.0, -1.0, P4_Z0 - 1.4, 11.2, WALL + 2.5, 8.4)

    # B. Right Wall (+X): Shared Dual USB-A Host + RJ45 cutouts
    shell = shell.cut(make_shared_right_port_cutouts())

    # C. Left Wall (-X):
    #    2x Captive Push-Rod holes (BOOT & RST)
    for by in (BTN1_Y, BTN2_Y):
        shell = cut_box(shell, -1.0, by - 1.9, BTN_Z - 1.9, WALL + 2.5, 3.8, 3.8)
    #    SPDT Power Slide Switch actuator slot + 2x M2 flange holes
    shell = cut_box(shell, -1.0, SW_Y_CENTER - 5.5, SW_Z_CENTER - 2.3, WALL + 3.0, 11.0, 4.6)
    for dy in (-7.5, 7.5):
        sh = Part.makeCylinder(1.1, WALL + 4.0, Vector(-1.0, SW_Y_CENTER + dy, SW_Z_CENTER), Vector(1, 0, 0))
        shell = shell.cut(sh)
    #    Wemos 18650 USB-A 5V Output Port cutout (solid[10]: Y=[76.3, 91.5], Z=[4.4, 14.3] -> chunky 17.2 x 11.6 mm!)
    shell = cut_box(shell, -1.0, WEMOS_Y0 + 7.3, WEMOS_Z0 + 0.4, WALL + 3.0, 17.2, 11.6)

    # D. Rear Wall (+Y):
    #    Wemos 18650 Micro-USB Charging Input Port (solid[16]: X=[94.6, 102.4], Z=[3.8, 7.2] -> chunky 15.0 x 8.6 mm!)
    shell = cut_box(shell, WEMOS_X0 + 87.5, OUTER_Y - WALL - 1.5, WEMOS_Z0 - 1.0, 15.0, WALL + 3.0, 8.6)
    #    Charge Status LED window
    led_hole = Part.makeCylinder(1.8, WALL + 3.0, Vector(WEMOS_X0 + 81.5, OUTER_Y - WALL - 1.5, WEMOS_Z0 + 3.5), Vector(0, 1, 0))
    shell = shell.cut(led_hole)

    # E. Drill M3 Heat-Set Insert holes into the 4 enclosure bosses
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

    # 4x SHCS M3 Flat Counterbored Screw Holes + internal boss pads
    for bx, by in boss_coords:
        lid = lid.fuse(Part.makeCylinder(3.2, lid_h - LIP_H - 0.3, Vector(bx, by, SPLIT_Z + LIP_H + 0.3)))
        lid = lid.cut(Part.makeCylinder(1.65, lid_h + 2.0, Vector(bx, by, SPLIT_Z - 1.0)))
        lid = lid.cut(Part.makeCylinder(3.0, 2.4, Vector(bx, by, OUTER_Z - 2.2)))

    # Top-Lid Push-Rod Retainer Fin (stops 0.35 mm above push-rods at Z=10.55)
    fin_bot_z = BTN_Z + 1.6 + 0.35
    fin_h = (OUTER_Z - ROOF) - fin_bot_z
    lid = lid.fuse(Part.makeBox(12.0, (BTN2_Y + 3.0) - (BTN1_Y - 3.0), fin_h,
                                Vector(17.0, BTN1_Y - 3.0, fin_bot_z)))

    # Subtract shared Right Wall USB-A/RJ45 cutouts LAST
    lid = lid.cut(make_shared_right_port_cutouts())

    # Ventilation slots over ESP32-P4 & 18650 Battery Bay
    for i in range(6):
        vx = WALL + 24.0 + i * 12.0
        lid = cut_box(lid, vx, WALL + 16.0, OUTER_Z - ROOF - 1.0, 4.0, 26.0, ROOF + 2.0)
        lid = cut_box(lid, vx, WEMOS_Y0 + 8.0, OUTER_Z - ROOF - 1.0, 4.0, 16.0, ROOF + 2.0)

    return lid


def check_stl_mesh(path):
    m = Mesh.Mesh(path)
    assert not m.hasNonManifolds(), f"Non-manifold edges in {path}"
    assert not m.hasSelfIntersections(), f"Self-intersections in {path}"
    return m.CountFacets


def main():
    print(f"Building SynthCtrl Slim Enclosure: {OUTER_X:.1f} x {OUTER_Y:.1f} x {OUTER_Z:.1f} mm")
    bottom, boss_coords = build_bottom_shell()
    top = build_top_lid(boss_coords)
    btn_rst = make_push_rod(BTN1_Y)
    btn_boot = make_push_rod(BTN2_Y)
    buttons_pair = Part.makeCompound([btn_rst, btn_boot])

    # B-Rep validity checks
    assert bottom.isValid() and bottom.isClosed(), "Bottom_Shell B-Rep invalid!"
    assert top.isValid() and top.isClosed(), "Top_Lid B-Rep invalid!"
    assert btn_rst.isValid() and btn_boot.isValid(), "Push-rod B-Rep invalid!"

    # Export STEPs (assembled coordinates)
    bottom.exportStep(os.path.join(OUT_DIR, "synthctrl_bottom.step"))
    top.exportStep(os.path.join(OUT_DIR, "synthctrl_top.step"))
    buttons_pair.exportStep(os.path.join(OUT_DIR, "synthctrl_buttons.step"))
    Part.makeCompound([bottom, top, btn_rst, btn_boot]).exportStep(
        os.path.join(OUT_DIR, "synthctrl_enclosure_assembly.step")
    )

    # Export print-ready STLs oriented with build-plate face on Z=0 (cad-skill Gate 4.2)
    bot_stl = os.path.join(OUT_DIR, "synthctrl_bottom.stl")
    top_stl = os.path.join(OUT_DIR, "synthctrl_top.stl")
    btn_stl = os.path.join(OUT_DIR, "synthctrl_buttons.stl")

    bottom.exportStl(bot_stl, 0.05)

    # Flip Top_Lid upside down so flat roof rests on Z=0 (zero supports!)
    top_print = top.copy()
    top_print.rotate(Vector(0, OUTER_Y / 2.0, OUTER_Z / 2.0), Vector(1, 0, 0), 180)
    top_print.translate(Vector(0, 0, -top_print.BoundBox.ZMin))
    top_print.exportStl(top_stl, 0.05)

    # Place Push-Rods flat on Z=0
    btn_print = buttons_pair.copy()
    btn_print.translate(Vector(-btn_print.BoundBox.XMin, -btn_print.BoundBox.YMin, -btn_print.BoundBox.ZMin))
    btn_print.exportStl(btn_stl, 0.05)

    f_bot = check_stl_mesh(bot_stl)
    f_top = check_stl_mesh(top_stl)
    f_btn = check_stl_mesh(btn_stl)

    # Save native FreeCAD project file (.FCStd) with Reference_Components group (cad-skill Gate 4.2)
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

    ref_grp = doc.addObject("App::DocumentObjectGroup", "Reference_Components")

    p4_shape = Part.read(os.path.join(ROOT, "ESP32-P4-WIFI6-DEV-KIT_3d-20251112.stp"))
    obj_p4 = doc.addObject("Part::Feature", "ESP32_P4_WIFI6_Board")
    obj_p4.Shape = p4_shape
    obj_p4.Placement = Placement(Vector(P4_X0, P4_Y0, P4_Z0), Rotation())
    ref_grp.addObject(obj_p4)

    wemos_shape = Part.read(os.path.join(ROOT, "Wemos Battery Shield V3.step"))
    wemos_rot = Rotation(Vector(1, 1, 1), 120)
    obj_wemos = doc.addObject("Part::Feature", "Wemos_18650_Battery_Shield")
    obj_wemos.Shape = wemos_shape
    obj_wemos.Placement = Placement(Vector(WEMOS_X0 + 5.75, WEMOS_Y0 + 1.60, WEMOS_Z0 + 3.00), wemos_rot)
    ref_grp.addObject(obj_wemos)

    sw_mesh = Mesh.Mesh(os.path.join(ROOT, "SPDT ON-ON Micro Slide Switch v7.stl"))
    obj_sw = doc.addObject("Mesh::Feature", "SPDT_Slide_Switch")
    obj_sw.Mesh = sw_mesh
    sw_rot = Rotation(Vector(0, 1, 0), -90).multiply(Rotation(Vector(0, 0, 1), 90))
    obj_sw.Placement = Placement(Vector(WALL + 1.2, SW_Y_CENTER, SW_Z_CENTER), sw_rot)
    ref_grp.addObject(obj_sw)

    doc.recompute()
    doc.saveAs(fcstd_path)

    # Gate 4.1: Automated 3D boolean interference assertions
    wemos_placed = obj_wemos.Shape
    inter_bot_top   = bottom.common(top).Volume
    inter_wemos_bot = bottom.common(wemos_placed).Volume
    inter_wemos_top = top.common(wemos_placed).Volume
    inter_btn1_bot  = bottom.common(btn_rst).Volume
    inter_btn1_top  = top.common(btn_rst).Volume
    inter_btn2_bot  = bottom.common(btn_boot).Volume
    inter_btn2_top  = top.common(btn_boot).Volume

    print(f"STL Meshes OK -> Bottom: {f_bot} tris | Top (Z=0 inverted): {f_top} tris | Buttons: {f_btn} tris")
    print(f"3D Clash Check -> Bottom/Top: {inter_bot_top:.3f} mm3")
    print(f"3D Clash Check -> Wemos/Bot:  {inter_wemos_bot:.3f} mm3 | Wemos/Top: {inter_wemos_top:.3f} mm3")
    print(f"3D Clash Check -> RST/Bot:    {inter_btn1_bot:.3f} mm3 | RST/Top:   {inter_btn1_top:.3f} mm3")
    print(f"3D Clash Check -> BOOT/Bot:   {inter_btn2_bot:.3f} mm3 | BOOT/Top:  {inter_btn2_top:.3f} mm3")

    assert inter_bot_top < 1e-3, f"Bottom/Top clash: {inter_bot_top}"
    assert inter_wemos_bot < 1e-3, f"Wemos/Bottom clash: {inter_wemos_bot}"
    assert inter_wemos_top < 1e-3, f"Wemos/Top clash: {inter_wemos_top}"
    assert inter_btn1_bot < 1e-3 and inter_btn1_top < 1e-3, "RST push-rod clash!"
    assert inter_btn2_bot < 1e-3 and inter_btn2_top < 1e-3, "BOOT push-rod clash!"
    print("ALL CAD-SKILL GATE 4 VERIFICATION ASSERTIONS PASSED!")

    FreeCAD.closeDocument(doc.Name)


main()
