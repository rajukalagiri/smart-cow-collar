# Read-only probe for build-2 DRC diagnosis (30 Nov 2026).
# Dumps: U1 left-column pad extents, Reed silk lines, J2 pads, GND pour
# islands < 12 mm2 with pads inside, nearest main-pour point for U2-5/U6-1,
# F.Cu tracks near U2-5 and U6-1, J1 (2.2,7.2) rot90 clearance check.
import pcbnew, os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import design
KD = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', 'kicad'))
b = pcbnew.LoadBoard(f'{KD}/cow_collar_v4.kicad_pcb')
mm = pcbnew.FromMM
def XY(v):
    return (round(pcbnew.ToMM(v.x) - design.OX, 3), round(pcbnew.ToMM(v.y) - design.OY, 3))
def fp(ref):
    return b.FindFootprintByReference(ref)

print('--- U1 pads (left column, x~10) ---')
for p in fp('U1').Pads():
    x, y = XY(p.GetPosition())
    if x < 12:
        print(f"  U1 pad {p.GetNumber()} net={p.GetNetname()} pos=({x},{y}) size={pcbnew.ToMM(p.GetSize().x):.2f}x{pcbnew.ToMM(p.GetSize().y):.2f}")

print('--- SW1 silk segments (F.SilkS) ---')
for item in fp('SW1').GraphicalItems():
    if item.GetLayer() == pcbnew.F_SilkS:
        try:
            s, e = XY(item.GetStart()), XY(item.GetEnd())
            print(f"  seg ({s}) -> ({e})")
        except Exception:
            print('  item', item.GetClass())

print('--- SW1 pads ---')
for p in fp('SW1').Pads():
    print(f"  SW1 pad {p.GetNumber()} net={p.GetNetname()} pos={XY(p.GetPosition())} size={pcbnew.ToMM(p.GetSize().x):.2f}x{pcbnew.ToMM(p.GetSize().y):.2f}")

print('--- J2 pads ---')
for p in fp('J2').Pads():
    print(f"  J2 pad {p.GetNumber()} net={p.GetNetname()} pos={XY(p.GetPosition())} size={pcbnew.ToMM(p.GetSize().x):.2f}x{pcbnew.ToMM(p.GetSize().y):.2f}")

print('--- U2 pads ---')
for p in fp('U2').Pads():
    print(f"  U2 pad {p.GetNumber()} net={p.GetNetname()} pos={XY(p.GetPosition())} size={pcbnew.ToMM(p.GetSize().x):.2f}x{pcbnew.ToMM(p.GetSize().y):.2f}")

print('--- U6 pads ---')
for p in fp('U6').Pads():
    print(f"  U6 pad {p.GetNumber()} net={p.GetNetname()} pos={XY(p.GetPosition())} size={pcbnew.ToMM(p.GetSize().x):.2f}x{pcbnew.ToMM(p.GetSize().y):.2f}")

print('--- J1 (current) pads ---')
for p in fp('J1').Pads():
    print(f"  J1 pad {p.GetNumber()} net={p.GetNetname()} pos={XY(p.GetPosition())} size={pcbnew.ToMM(p.GetSize().x):.2f}x{pcbnew.ToMM(p.GetSize().y):.2f}")

print('--- C5 ref / R4 pads ---')
print('  C5 ref pos', XY(fp('C5').Reference().GetPosition()), 'angle', fp('C5').Reference().GetTextAngle())
for p in fp('R4').Pads():
    print(f"  R4 pad {p.GetNumber()} net={p.GetNetname()} pos={XY(p.GetPosition())} size={pcbnew.ToMM(p.GetSize().x):.2f}x{pcbnew.ToMM(p.GetSize().y):.2f}")

print('--- GND pour polygons (filled) ---')
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
def outlines_of(zone):
    ps = zone.GetFilledPolysList(zone.GetLayer())
    res = []
    for i in range(ps.OutlineCount()):
        ol = ps.Outline(i)
        pts = []
        for j in range(ol.GetPointCount()):
            pts.append(XY(ol.GetPoint(j)))
        a = 0.0
        for k in range(len(pts)):
            x1, y1 = pts[k]; x2, y2 = pts[(k + 1) % len(pts)]
            a += x1 * y2 - x2 * y1
        res.append((abs(a) / 2.0, pts))
    return res
def in_poly(x, y, pts):
    inside = False; n = len(pts); j = n - 1
    for i in range(n):
        xi, yi = pts[i]; xj, yj = pts[j]
        if ((yi > y) != (yj > y)) and (x < (xj - xi) * (y - yi) / (yj - yi) + xi):
            inside = not inside
        j = i
    return inside
for z in b.Zones():
    if z.GetIsRuleArea():
        continue
    name, layer = z.GetZoneName(), z.GetLayer()
    polys = outlines_of(z)
    polys.sort(reverse=True)
    print(f'  zone {name} layer {layer}: {len(polys)} polys, largest {polys[0][0]:.1f} mm2')
    for area, pts in polys:
        if area >= 12.0:
            continue
        xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
        inside_pads = []
        for f in b.GetFootprints():
            for p in f.Pads():
                px, py = XY(p.GetPosition())
                if in_poly(px, py, pts):
                    inside_pads.append(f"{f.GetReference()}-{p.GetNumber()}({p.GetNetname()})")
        print(f'    SMALL area={area:.2f} bbox x[{min(xs):.2f},{max(xs):.2f}] y[{min(ys):.2f},{max(ys):.2f}] pads_inside={inside_pads}')

# nearest main-pour point for U2-5 and U6-1
zf = None
for z in b.Zones():
    if z.GetZoneName() == 'GND_F' and z.GetLayer() == pcbnew.F_Cu:
        zf = outlines_of(z)
main = max(zf, key=lambda t: t[0])[1]
def nearest_on_poly(px, py, pts):
    best = (1e9, None)
    for i in range(len(pts)):
        x1, y1 = pts[i]; x2, y2 = pts[(i + 1) % len(pts)]
        dx, dy = x2 - x1, y2 - y1
        L2 = dx * dx + dy * dy
        t = 0 if L2 == 0 else max(0, min(1, ((px - x1) * dx + (py - y1) * dy) / L2))
        cx, cy = x1 + t * dx, y1 + t * dy
        d = math.hypot(px - cx, py - cy)
        if d < best[0]:
            best = (d, (round(cx, 2), round(cy, 2)))
    return best
for ref, num in (('U2', '5'), ('U6', '1')):
    p = None
    for pp in fp(ref).Pads():
        if pp.GetNumber() == num:
            p = pp
    px, py = XY(p.GetPosition())
    d, pt = nearest_on_poly(px, py, main)
    print(f'--- {ref}-{num} at ({px},{py}): nearest main F pour point {pt} dist {d:.2f} mm')

print('--- F.Cu tracks within 3.5 mm of U2-5 (17.75,24.76) ---')
for t in b.GetTracks():
    if t.GetLayer() != pcbnew.F_Cu or t.GetClass() == 'PCB_VIA':
        continue
    s, e = XY(t.GetStart()), XY(t.GetEnd())
    mx, my = (s[0] + e[0]) / 2, (s[1] + e[1]) / 2
    if math.hypot(mx - 17.75, my - 24.76) < 3.5:
        print(f"  {t.GetNetname()} ({s}) -> ({e}) w={pcbnew.ToMM(t.GetWidth()):.2f}")
print('--- F.Cu tracks within 3.5 mm of U6-1 (28.06,20.55) ---')
for t in b.GetTracks():
    if t.GetLayer() != pcbnew.F_Cu or t.GetClass() == 'PCB_VIA':
        continue
    s, e = XY(t.GetStart()), XY(t.GetEnd())
    mx, my = (s[0] + e[0]) / 2, (s[1] + e[1]) / 2
    if math.hypot(mx - 28.06, my - 20.55) < 3.5:
        print(f"  {t.GetNetname()} ({s}) -> ({e}) w={pcbnew.ToMM(t.GetWidth()):.2f}")
print('--- B.Cu tracks within 3.5 mm of U6-1 ---')
for t in b.GetTracks():
    if t.GetLayer() != pcbnew.B_Cu or t.GetClass() == 'PCB_VIA':
        continue
    s, e = XY(t.GetStart()), XY(t.GetEnd())
    mx, my = (s[0] + e[0]) / 2, (s[1] + e[1]) / 2
    if math.hypot(mx - 28.06, my - 20.55) < 3.5:
        print(f"  {t.GetNetname()} ({s}) -> ({e}) w={pcbnew.ToMM(t.GetWidth()):.2f}")
print('--- B.Cu tracks within 3.5 mm of U2-5 ---')
for t in b.GetTracks():
    if t.GetLayer() != pcbnew.B_Cu or t.GetClass() == 'PCB_VIA':
        continue
    s, e = XY(t.GetStart()), XY(t.GetEnd())
    mx, my = (s[0] + e[0]) / 2, (s[1] + e[1]) / 2
    if math.hypot(mx - 17.75, my - 24.76) < 3.5:
        print(f"  {t.GetNetname()} ({s}) -> ({e}) w={pcbnew.ToMM(t.GetWidth()):.2f}")
print('--- GND vias near U2-5 / U6-1 ---')
for t in b.GetTracks():
    if t.GetClass() == 'PCB_VIA' and t.GetNetname() == '/GND':
        x, y = XY(t.GetPosition())
        if math.hypot(x - 17.75, y - 24.76) < 4 or math.hypot(x - 28.06, y - 20.55) < 4:
            print(f"  via ({x},{y})")
