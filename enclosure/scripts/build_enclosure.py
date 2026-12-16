"""
SynthCtrl Slim Side-by-Side 3D-Printable Enclosure Generator (FreeCAD Python)
Follows cad-skill FDM/DFA invariants:
  - 45-degree outer chamfers/flares on EVERY USB & port cutout (seamless across lid split)
  - Ergonomic snap-on Slider Rocker Cap for the SPDT/SPST power switch (hides slot + grip ridges)
  - 4x ESP32-P4 standoffs + 4x Wemos M3 screw posts + 4x zero-clash SHCS M3 lid bosses
  - 2x captive BOOT/RST push-rods with open-top U-channel guide + Top-Lid retainer fin
  - Automated B-Rep, STL manifold, and 3D boolean interference assertions (all == 0.000 mm3)
  - Exports bed-ready STLs (Z=0), STEPs, and assembled .FCStd with Reference_Components group.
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
WALL = 2.4
FLOOR = 2.4
ROOF = 2.4
CORNER_R = 4.5
FLARE = 1.4      # 45-degree outer port chamfer depth & expansion

INNER_X = 122.0
INNER_Y = 100.0
INNER_Z = 26.2

OUTER_X = INNER_X + 2.0 * WALL   # 126.8 mm
OUTER_Y = INNER_Y + 2.0 * WALL   # 104.8 mm
OUTER_Z = INNER_Z + FLOOR + ROOF # 31.0 mm

SPLIT_Z = FLOOR + 19.6           # Bottom = 22.0 mm, Top = 9.0 mm
LIP_H = 2.2
LIP_T = 1.1
LIP_GAP = 0.3

# ESP32-P4 placement: flush to RIGHT inner wall (+X) & FRONT inner wall (-Y)
P4_X0 = WALL + INNER_X - 85.0 - 0.4   # 39.0 mm
P4_Y0 = WALL + 0.5                    # 2.9 mm
P4_Z0 = FLOOR + 4.8                   # PCB top at Z=7.2 mm, PCB bottom at Z=5.6 mm

# Exact ESP32-P4 side-actuated BOOT & RST tactile button centers
BTN1_Y = P4_Y0 + 9.18                 # 12.08 mm
BTN2_Y = P4_Y0 + 14.78                # 17.68 mm
BTN_Z  = P4_Z0 + 1.40                 # 8.60 mm

# Wemos 18650 Battery Shield V3 placement (rotated flat: native (x,y,z) -> (z,x,y))
WEMOS_X0 = 3.5
WEMOS_Y0 = WALL + 65.6                # 68.0 mm
WEMOS_Z0 = FLOOR + 1.0                # PCB bottom at Z=6.4 mm

# SPDT Slide Switch on Left Wall (-X)
SW_Y_CENTER = WALL + 38.0             # 40.4 mm
SW_Z_CENTER = FLOOR + 11.5            # 13.9 mm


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


def make_flared_port_cutout(axis, wall_outer_coord, outward_sign, u0, v0, du, dv, flare=FLARE):
    """
    Create a straight through-wall cutout fused with a 45-degree outer chamfer/flare pyramid.
    axis: 'X' (u=Y, v=Z) or 'Y' (u=X, v=Z)
    wall_outer_coord: 0.0 or OUTER_X / OUTER_Y
    outward_sign: -1.0 (for -X / -Y outer walls) or +1.0 (for +X / +Y outer walls)
    """
    # Straight inner throat from inside wall to outer surface
    in_depth = WALL + 1.8
    # Flare starts `flare` mm inside the outer face and expands by `flare` per side at the outer face (+0.4 mm overshoot)
    f_start = wall_outer_coord - outward_sign * flare
    f_end   = wall_outer_coord + outward_sign * 0.4
    f_exp   = flare + 0.4

    def rect_wire(n_coord, u_a, u_b, v_a, v_b):
        if axis == 'X':
            pts = [Vector(n_coord, u_a, v_a), Vector(n_coord, u_b, v_a),
                   Vector(n_coord, u_b, v_b), Vector(n_coord, u_a, v_b), Vector(n_coord, u_a, v_a)]
        else:
            pts = [Vector(u_a, n_coord, v_a), Vector(u_b, n_coord, v_a),
                   Vector(u_b, n_coord, v_b), Vector(u_a, n_coord, v_b), Vector(u_a, n_coord, v_a)]
        return Part.makePolygon(pts)

    w_inner = rect_wire(f_start, u0, u0 + du, v0, v0 + dv)
    w_outer = rect_wire(f_end, u0 - f_exp, u0 + du + f_exp, v0 - f_exp, v0 + dv + f_exp)
    chamfer_solid = Part.makeLoft([w_inner, w_outer], True, True)

    # Straight inner barrel extending into interior
    if axis == 'X':
        x_start = wall_outer_coord - in_depth if outward_sign > 0 else wall_outer_coord - 0.2
        barrel = Part.makeBox(in_depth + 0.2, du, dv, Vector(x_start, u0, v0))
    else:
        y_start = wall_outer_coord - in_depth if outward_sign > 0 else wall_outer_coord - 0.2
        barrel = Part.makeBox(du, in_depth + 0.2, dv, Vector(u0, y_start, v0))

    return barrel.fuse(chamfer_solid)


def make_push_rod(y_center):
    """Captive 3D-printable push-rod bridging Left Wall (X=-1.8) to P4 tactile button (X=38.3)."""
    shaft_w = 3.2
    shaft_h = 3.2
    z_bot = BTN_Z - shaft_h / 2.0
    rod = Part.makeBox(40.1, shaft_w, shaft_h, Vector(-1.8, y_center - shaft_w / 2.0, z_bot))
    collar_w = 5.0
    collar_h = 4.6
    collar = Part.makeBox(2.2, collar_w, collar_h,
                          Vector(WALL + 0.3, y_center - collar_w / 2.0, BTN_Z - collar_h / 2.0))
    return rod.fuse(collar)


def make_switch_rocker():
    """
    Ergonomic snap-on Slider Rocker Cap for the SPDT/SPST micro slide switch on the Left Wall (-X).
    - Thin backing flange (14.0 x 6.0 x 1.2 mm) slides cleanly 0.25 mm off the outer left wall,
      hiding the internal switch slot in both ON and OFF positions.
    - Sculpted thumb block (9.6 x 5.6 x 3.2 mm) with 3 tactile grip ridges on the outer face.
    - Internal friction-fit socket (2.7 x 2.7 x 2.8 mm) slips over the switch's protruding nub.
    """
    gap_from_wall = 0.25
    flange_t = 1.2
    knob_t = 3.2

    # Backing flange sitting just outside Left Wall: X = [-1.45, -0.25]
    flange = Part.makeBox(flange_t, 14.0, 6.0,
                          Vector(-(gap_from_wall + flange_t), SW_Y_CENTER - 7.0, SW_Z_CENTER - 3.0))
    # Main thumb rocker body: X = [-4.65, -1.45]
    body = Part.makeBox(knob_t, 9.6, 5.6,
                        Vector(-(gap_from_wall + flange_t + knob_t), SW_Y_CENTER - 4.8, SW_Z_CENTER - 2.8))
    rocker = flange.fuse(body)

    # 3 tactile grip ridges along the outer -X face
    ridge_x = -(gap_from_wall + flange_t + knob_t + 0.7)
    for dy in (-2.6, 0.0, 2.6):
        ridge = Part.makeBox(0.9, 1.1, 4.4, Vector(ridge_x, SW_Y_CENTER + dy - 0.55, SW_Z_CENTER - 2.2))
        rocker = rocker.fuse(ridge)

    # Cut snug friction-fit socket for the switch actuator nub (protrudes X = 0 .. -2.3 mm)
    socket = Part.makeBox(3.0, 2.7, 2.7,
                          Vector(-3.1, SW_Y_CENTER - 1.35, SW_Z_CENTER - 1.35))
    rocker = rocker.cut(socket)
    return rocker


def make_shared_right_port_cutouts():
    """
    45-degree outer-flared cutouts on Right Wall (+X) spanning SPLIT_Z.
    Subtracted identically from BOTH Bottom_Shell and Top_Lid so the chamfer is seamless!
    """
    c1 = make_flared_port_cutout('X', OUTER_X, +1.0, P4_Y0 + 0.7,  P4_Z0 - 3.5, 16.8, 20.4)
    c2 = make_flared_port_cutout('X', OUTER_X, +1.0, P4_Y0 + 18.7, P4_Z0 - 3.5, 16.8, 20.4)
    c3 = make_flared_port_cutout('X', OUTER_X, +1.0, P4_Y0 + 36.9, P4_Z0 - 4.4, 17.8, 18.4)
    return c1.fuse(c2).fuse(c3)


def build_bottom_shell():
    # --- UNION ALL STRUCTURAL GEOMETRY FIRST ---
    outer = make_rounded_box(OUTER_X, OUTER_Y, SPLIT_Z, CORNER_R)
    inner = make_rounded_box(INNER_X, INNER_Y, SPLIT_Z - FLOOR + 1.0, max(1.5, CORNER_R - WALL),
                             WALL, WALL, FLOOR)
    shell = outer.cut(inner)

    lip_outer = make_rounded_box(OUTER_X - 2.0 * LIP_T, OUTER_Y - 2.0 * LIP_T, LIP_H,
                                 max(1.5, CORNER_R - LIP_T), LIP_T, LIP_T, SPLIT_Z)
    lip_inner = make_rounded_box(INNER_X, INNER_Y, LIP_H + 1.0, max(1.5, CORNER_R - WALL),
                                 WALL, WALL, SPLIT_Z - 0.5)
    shell = shell.fuse(lip_outer.cut(lip_inner))

    # 4x Enclosure M3 Screw Bosses
    boss_r = 3.2
    insert_r = 2.05
    boss_coords = [
        (6.0, 6.0),
        (OUTER_X - 6.0, 63.4),
        (5.8, OUTER_Y - 6.0),
        (OUTER_X - 6.0, OUTER_Y - 6.0),
    ]
    for bx, by in boss_coords:
        shell = shell.fuse(Part.makeCylinder(boss_r, SPLIT_Z - FLOOR, Vector(bx, by, FLOOR)))

    # Internal Divider Rib with 18 mm wire-routing notch
    div_y = WALL + 59.5
    div_h = 10.5
    div_t = 2.2
    divider = Part.makeBox(INNER_X - 10.0, div_t, div_h, Vector(WALL, div_y, FLOOR))
    wire_notch = Part.makeBox(18.0, div_t + 2.0, div_h - 2.0, Vector(WALL + 14.0, div_y - 1.0, FLOOR + 2.0))
    shell = shell.fuse(divider.cut(wire_notch))

    # 4x ESP32-P4 PCB Mounting Standoffs
    p4_holes = [(3.5, 3.5), (3.5, 52.5), (61.5, 3.5), (61.5, 52.5)]
    p4_post_h = (P4_Z0 - 1.6) - FLOOR
    for hx, hy in p4_holes:
        sx, sy = P4_X0 + hx, P4_Y0 + hy
        shell = shell.fuse(Part.makeCylinder(3.0, p4_post_h, Vector(sx, sy, FLOOR)))
        shell = shell.fuse(Part.makeCylinder(1.2, p4_post_h + 1.2, Vector(sx, sy, FLOOR)))

    # 4x Wemos 18650 Battery Shield M3 Screw Posts
    wemos_holes_native = [(2.7, 2.0), (28.0, 2.0), (2.7, 97.3), (28.0, 97.3)]
    wemos_post_h = (WEMOS_Z0 + 3.00) - FLOOR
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

    # --- SUBTRACT ALL 45-DEGREE CHAMFERED PORT CUTOUTS & FASTENER HOLES LAST ---
    # A. Front Wall (-Y): Chamfered Dual USB-C Stadium + Chamfered Audio/SD
    shell = shell.cut(make_flared_port_cutout('Y', 0.0, -1.0, P4_X0 + 4.4,  P4_Z0 - 2.0, 30.0, 8.4))
    shell = shell.cut(make_flared_port_cutout('Y', 0.0, -1.0, P4_X0 + 48.0, P4_Z0 - 1.4, 11.2, 8.4))

    # B. Right Wall (+X): Shared Chamfered Dual USB-A Host + RJ45
    shell = shell.cut(make_shared_right_port_cutouts())

    # C. Left Wall (-X):
    #    2x Captive Push-Rod holes
    for by in (BTN1_Y, BTN2_Y):
        shell = cut_box(shell, -1.0, by - 1.9, BTN_Z - 1.9, WALL + 2.5, 3.8, 3.8)
    #    SPDT Power Slide Switch slot + 2x M2 flange holes
    shell = cut_box(shell, -1.0, SW_Y_CENTER - 5.5, SW_Z_CENTER - 2.3, WALL + 3.0, 11.0, 4.6)
    for dy in (-7.5, 7.5):
        sh = Part.makeCylinder(1.1, WALL + 4.0, Vector(-1.0, SW_Y_CENTER + dy, SW_Z_CENTER), Vector(1, 0, 0))
        shell = shell.cut(sh)
    #    Chamfered Wemos USB-A 5V Output Port cutout
    shell = shell.cut(make_flared_port_cutout('X', 0.0, -1.0, WEMOS_Y0 + 7.3, WEMOS_Z0 + 0.4, 17.2, 11.6))

    # D. Rear Wall (+Y):
    #    Chamfered Wemos Micro-USB Charging Input Port cutout + Charge LED window
    shell = shell.cut(make_flared_port_cutout('Y', OUTER_Y, +1.0, WEMOS_X0 + 87.5, WEMOS_Z0 - 1.0, 15.0, 8.6))
    led_hole = Part.makeCylinder(1.8, WALL + 3.0, Vector(WEMOS_X0 + 81.5, OUTER_Y - WALL - 1.5, WEMOS_Z0 + 3.5), Vector(0, 1, 0))
    shell = shell.cut(led_hole)

    # E/F/G. Fastener holes
    for bx, by in boss_coords:
        shell = shell.cut(Part.makeCylinder(insert_r, 8.0, Vector(bx, by, SPLIT_Z - 7.5)))
    for hx, hy in p4_holes:
        shell = shell.cut(Part.makeCylinder(0.9, p4_post_h + 2.0, Vector(P4_X0 + hx, P4_Y0 + hy, FLOOR + 0.8)))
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

    for bx, by in boss_coords:
        lid = lid.fuse(Part.makeCylinder(3.2, lid_h - LIP_H - 0.3, Vector(bx, by, SPLIT_Z + LIP_H + 0.3)))
        lid = lid.cut(Part.makeCylinder(1.65, lid_h + 2.0, Vector(bx, by, SPLIT_Z - 1.0)))
        lid = lid.cut(Part.makeCylinder(3.0, 2.4, Vector(bx, by, OUTER_Z - 2.2)))

    # Top-Lid Push-Rod Retainer Fin (0.35 mm above push-rods)
    fin_bot_z = BTN_Z + 1.6 + 0.35
    fin_h = (OUTER_Z - ROOF) - fin_bot_z
    lid = lid.fuse(Part.makeBox(12.0, (BTN2_Y + 3.0) - (BTN1_Y - 3.0), fin_h,
                                Vector(17.0, BTN1_Y - 3.0, fin_bot_z)))

    # Subtract shared 45-degree chamfered Right Wall cutouts LAST
    lid = lid.cut(make_shared_right_port_cutouts())

    # Ventilation slots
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
    rocker = make_switch_rocker()
    buttons_pair = Part.makeCompound([btn_rst, btn_boot])

    assert bottom.isValid() and bottom.isClosed(), "Bottom_Shell B-Rep invalid!"
    assert top.isValid() and top.isClosed(), "Top_Lid B-Rep invalid!"
    assert btn_rst.isValid() and btn_boot.isValid(), "Push-rod B-Rep invalid!"
    assert rocker.isValid() and rocker.isClosed(), "Switch_Rocker B-Rep invalid!"

    # Export STEPs
    bottom.exportStep(os.path.join(OUT_DIR, "synthctrl_bottom.step"))
    top.exportStep(os.path.join(OUT_DIR, "synthctrl_top.step"))
    buttons_pair.exportStep(os.path.join(OUT_DIR, "synthctrl_buttons.step"))
    rocker.exportStep(os.path.join(OUT_DIR, "synthctrl_switch_rocker.step"))
    Part.makeCompound([bottom, top, btn_rst, btn_boot, rocker]).exportStep(
        os.path.join(OUT_DIR, "synthctrl_enclosure_assembly.step")
    )

    # Export print-ready STLs oriented on Z=0
    bot_stl = os.path.join(OUT_DIR, "synthctrl_bottom.stl")
    top_stl = os.path.join(OUT_DIR, "synthctrl_top.stl")
    btn_stl = os.path.join(OUT_DIR, "synthctrl_buttons.stl")
    rkr_stl = os.path.join(OUT_DIR, "synthctrl_switch_rocker.stl")

    bottom.exportStl(bot_stl, 0.05)

    top_print = top.copy()
    top_print.rotate(Vector(0, OUTER_Y / 2.0, OUTER_Z / 2.0), Vector(1, 0, 0), 180)
    top_print.translate(Vector(0, 0, -top_print.BoundBox.ZMin))
    top_print.exportStl(top_stl, 0.05)

    btn_print = buttons_pair.copy()
    btn_print.translate(Vector(-btn_print.BoundBox.XMin, -btn_print.BoundBox.YMin, -btn_print.BoundBox.ZMin))
    btn_print.exportStl(btn_stl, 0.05)

    # Print Switch Rocker lying flat on its outer ridged face (or side face) on Z=0
    rkr_print = rocker.copy()
    rkr_print.translate(Vector(-rkr_print.BoundBox.XMin, -rkr_print.BoundBox.YMin, -rkr_print.BoundBox.ZMin))
    rkr_print.exportStl(rkr_stl, 0.05)

    f_bot = check_stl_mesh(bot_stl)
    f_top = check_stl_mesh(top_stl)
    f_btn = check_stl_mesh(btn_stl)
    f_rkr = check_stl_mesh(rkr_stl)

    # Save native FreeCAD project file (.FCStd) with Reference_Components group
    fcstd_path = os.path.join(OUT_DIR, "SynthCtrl_Enclosure.FCStd")
    doc = FreeCAD.newDocument("SynthCtrl_Enclosure")

    for name, shp in [
        ("Bottom_Shell", bottom),
        ("Top_Lid", top),
        ("RST_PushRod", btn_rst),
        ("BOOT_PushRod", btn_boot),
        ("Switch_Rocker", rocker),
    ]:
        o = doc.addObject("Part::Feature", name)
        o.Shape = shp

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
    checks = {
        "Bottom/Top":  bottom.common(top).Volume,
        "Wemos/Bot":   bottom.common(wemos_placed).Volume,
        "Wemos/Top":   top.common(wemos_placed).Volume,
        "RST/Bot":     bottom.common(btn_rst).Volume,
        "RST/Top":     top.common(btn_rst).Volume,
        "BOOT/Bot":    bottom.common(btn_boot).Volume,
        "BOOT/Top":    top.common(btn_boot).Volume,
        "Rocker/Bot":  bottom.common(rocker).Volume,
        "Rocker/Top":  top.common(rocker).Volume,
    }
    print(f"STL Meshes OK -> Bot:{f_bot} Top:{f_top} Btns:{f_btn} Rocker:{f_rkr}")
    for k, v in checks.items():
        print(f"3D Clash Check -> {k:11s}: {v:.3f} mm3")
        assert v < 1e-3, f"Clash detected in {k}: {v} mm3"
    print("ALL CAD-SKILL GATE 4 VERIFICATION ASSERTIONS PASSED!")

    FreeCAD.closeDocument(doc.Name)


main()
