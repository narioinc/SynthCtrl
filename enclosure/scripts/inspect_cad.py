import os
import FreeCAD
import Part
import Mesh

ROOT = "/home/narioinc/Documents/git-projects/SynthCtrl/enclosure"

def inspect_step(name):
    path = os.path.join(ROOT, name)
    print(f"\n=== {name} ===")
    shape = Part.read(path)
    bb = shape.BoundBox
    print(f"OVERALL BB: X=[{bb.XMin:.2f}, {bb.XMax:.2f}] ({bb.XLength:.2f} mm), "
          f"Y=[{bb.YMin:.2f}, {bb.YMax:.2f}] ({bb.YLength:.2f} mm), "
          f"Z=[{bb.ZMin:.2f}, {bb.ZMax:.2f}] ({bb.ZLength:.2f} mm)")
    solids = shape.Solids
    print(f"Total solids: {len(solids)}")

    pcb_candidates = []
    edge_solids = []
    for idx, s in enumerate(solids):
        sb = s.BoundBox
        area_xy = sb.XLength * sb.YLength
        if area_xy > 800.0 and sb.ZLength < 4.0:
            pcb_candidates.append((area_xy, idx, sb))
        near_edge = (
            abs(sb.XMin - bb.XMin) < 5.0 or abs(sb.XMax - bb.XMax) < 5.0 or
            abs(sb.YMin - bb.YMin) < 5.0 or abs(sb.YMax - bb.YMax) < 5.0
        )
        if near_edge and max(sb.XLength, sb.YLength, sb.ZLength) >= 4.0 and area_xy < 1500.0:
            edge_solids.append((idx, sb))

    pcb_candidates.sort(reverse=True)
    print("PCB candidates:")
    for area, idx, sb in pcb_candidates[:3]:
        print(f"  solid[{idx}]: X=[{sb.XMin:.2f},{sb.XMax:.2f}]({sb.XLength:.2f}) "
              f"Y=[{sb.YMin:.2f},{sb.YMax:.2f}]({sb.YLength:.2f}) "
              f"Z=[{sb.ZMin:.2f},{sb.ZMax:.2f}]({sb.ZLength:.2f})")

    if pcb_candidates:
        pcb = solids[pcb_candidates[0][1]]
        holes = []
        for f in pcb.Faces:
            if hasattr(f.Surface, "Radius"):
                r = f.Surface.Radius
                if 1.0 <= r <= 3.0:
                    c = f.Surface.Center
                    holes.append((round(c.x, 2), round(c.y, 2), round(r, 2)))
        uniq_holes = sorted(set(holes))
        print(f"Mounting holes (r=1.0..3.0mm): {uniq_holes}")

    print("Edge solids (connectors/buttons, up to 25 largest):")
    edge_solids.sort(key=lambda x: x[1].XLength * x[1].YLength * x[1].ZLength, reverse=True)
    for idx, sb in edge_solids[:25]:
        print(f"  solid[{idx}]: X=[{sb.XMin:.2f},{sb.XMax:.2f}]({sb.XLength:.2f}) "
              f"Y=[{sb.YMin:.2f},{sb.YMax:.2f}]({sb.YLength:.2f}) "
              f"Z=[{sb.ZMin:.2f},{sb.ZMax:.2f}]({sb.ZLength:.2f})")

def inspect_stl(name):
    path = os.path.join(ROOT, name)
    print(f"\n=== {name} ===")
    m = Mesh.Mesh(path)
    bb = m.BoundBox
    print(f"OVERALL BB: X=[{bb.XMin:.2f}, {bb.XMax:.2f}] ({bb.XLength:.2f} mm), "
          f"Y=[{bb.YMin:.2f}, {bb.YMax:.2f}] ({bb.YLength:.2f} mm), "
          f"Z=[{bb.ZMin:.2f}, {bb.ZMax:.2f}] ({bb.ZLength:.2f} mm)")

inspect_step("ESP32-P4-WIFI6-DEV-KIT_3d-20251112.stp")
inspect_step("Wemos Battery Shield V3.step")
inspect_stl("SPDT ON-ON Micro Slide Switch v7.stl")
