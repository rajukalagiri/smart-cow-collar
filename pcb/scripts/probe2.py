# Focused probe 2 (30 Nov 2026, read-only):
# 1. Why does the island-via probe fail for the 1.17 mm2 U6-1 island?
#    Test a fine grid over its bbox; report per-point F-inside / B-inside /
#    via_ok pass, and the first colliding object when via_ok fails.
# 2. Clearance check for a 0.2 mm F.Cu track U2-5 -> U2-6.
# 3. J2 courtyard extents; U1 silk polygon extent; C6/D1/R4 pad geometry.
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
gnd = b.FindNet('/GND')
gc = gnd.GetNetCode()

pcbnew.ZONE_FILLER(b).Fill(b.Zones())
def outlines_of(zone):
    ps = zone.GetFilledPolysList(zone.GetLayer())
    res = []
    for i in range(ps.OutlineCount()):
        ol = ps.Outline(i)
        pts = [XY(ol.GetPoint(j)) for j in range(ol.GetPointCount())]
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

zf = zb = None
for z in b.Zones():
    if z.GetIsRuleArea():
        continue
    if z.GetZoneName() == 'GND_F':
        zf = outlines_of(z)
    if z.GetZoneName() == 'GND_B':
        zb = outlines_of(z)
print('F polys:', [(round(a, 2)) for a, _ in zf])
print('B polys:', [(round(a, 2)) for a, _ in zb])
island = [pts for a, pts in zf if abs(a - 1.17) < 0.05][0]
xs = [p[0] for p in island]; ys = [p[1] for p in island]
print('island bbox x', round(min(xs), 2), round(max(xs), 2), 'y', round(min(ys), 2), round(max(ys), 2))

# rebuild objs like fixup.py for via_ok diagnostics
objs = []
pth = []
for f in b.GetFootprints():
    for p in f.Pads():
        for L in (pcbnew.F_Cu, pcbnew.B_Cu):
            if p.IsOnLayer(L) or p.GetAttribute() in (pcbnew.PAD_ATTRIB_NPTH, pcbnew.PAD_ATTRIB_PTH):
                objs.append((p.GetNetCode(), p.GetEffectiveShape(L),
                             p.GetAttribute() == pcbnew.PAD_ATTRIB_NPTH or f.GetReference().startswith('H'),
                             f"{f.GetReference()}-{p.GetNumber()}({p.GetNetname()})"))
        if p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH:
            pos = p.GetPosition()
            pth.append((pcbnew.ToMM(pos.x) - design.OX, pcbnew.ToMM(pos.y) - design.OY, pcbnew.ToMM(p.GetDrillSize().x)))
    for z in f.Zones():
        objs.append(('keep', z, True, f"{f.GetReference()}-zone"))
for z in b.Zones():
    if z.GetIsRuleArea():
        objs.append(('keep', z, True, 'rule-area'))
for t in b.GetTracks():
    objs.append((t.GetNetCode(), t.GetEffectiveShape(), False, f"track {t.GetNetname()}"))

def via_check(x, y, cl=0.2):
    R = 0.3
    pt = pcbnew.VECTOR2I(mm(design.OX + x), mm(design.OY + y))
    c = pcbnew.SHAPE_CIRCLE(pt, mm(R))
    bad = []
    for net, sh, hard, label in objs:
        if net == 'keep':
            if sh.GetIsRuleArea() and (sh.Outline().Contains(pt) or sh.Outline().Collide(pt, mm(0.6))):
                bad.append(('keep-rule', label))
            continue
        if (net != gc or hard) and sh.Collide(c, mm(cl)):
            bad.append(('collide', label))
    for px, py, drill in pth:
        if math.hypot(px - x, py - y) < R + drill / 2 + 0.25:
            bad.append(('pth', (px, py, drill)))
    return bad

print('--- grid over U6-1 island (0.05 step), F-in / B-in / via_ok ---')
found = 0
for gx10 in range(int(min(xs) * 20), int(max(xs) * 20) + 1):
    gx = gx10 / 20.0
    for gy10 in range(int(min(ys) * 20), int(max(ys) * 20) + 1):
        gy = gy10 / 20.0
        if not in_poly(gx, gy, island):
            continue
        binb = any(in_poly(gx, gy, op) for _, op in zb)
        bad = via_check(gx, gy)
        if binb and not bad:
            print(f'  VIA OK at ({gx},{gy})')
            found += 1
        elif found == 0 and gx in (28.0,) and gy in (21.15, 21.25):
            print(f'  ({gx},{gy}) B-in={binb} via_bad={bad[:3]}')
print('via-ok points found:', found)
# sample a few points with reasons
for (gx, gy) in [(28.0, 21.15), (28.0, 21.25), (28.2, 21.15), (27.8, 21.15), (28.4, 21.35)]:
    if in_poly(gx, gy, island):
        binb = any(in_poly(gx, gy, op) for _, op in zb)
        print(f'  ({gx},{gy}) F-in=True B-in={binb} via_bad={via_check(gx, gy)[:4]}')
    else:
        print(f'  ({gx},{gy}) F-in=False')

print('--- U2-5 -> U2-6 track clearance (0.2 mm, y=24.763, x 17.75..18.25) ---')
# check clearance from the track rect to every other-net shape
import collections
tr = pcbnew.SHAPE_RECT(pcbnew.VECTOR2I(mm(design.OX + 17.75), mm(design.OY + 24.763)),
                        pcbnew.VECTOR2I(mm(design.OX + 18.25), mm(design.OY + 24.763)))
# use a segment shape instead: approximate with a fat line via PCB_TRACK effective shape
t = pcbnew.PCB_TRACK(b)
t.SetStart(pcbnew.VECTOR2I(mm(design.OX + 17.75), mm(design.OY + 24.763)))
t.SetEnd(pcbnew.VECTOR2I(mm(design.OX + 18.25), mm(design.OY + 24.763)))
t.SetWidth(mm(0.2))
tsh = t.GetEffectiveShape()
worst = []
for net, sh, hard, label in objs:
    if net == gc or net == 'keep':
        continue
    if sh.Collide(tsh, mm(0.2)):
        worst.append(label)
print('  other-net shapes within 0.2 mm of the track:', worst if worst else 'NONE - track is clear')

print('--- J2 courtyard ---')
for item in fp('J2').GraphicalItems():
    print('  ', item.GetClass(), item.GetLayer())
print('  J2 pos', XY(fp('J2').GetPosition()), 'bbox', [XY(v) for v in (fp('J2').GetBoundingBox().GetTopLeft(), fp('J2').GetBoundingBox().GetBottomRight())])
print('--- U1 silk polygon extent ---')
bb = None
for item in fp('U1').GraphicalItems():
    if item.GetLayer() == pcbnew.F_SilkS:
        r = item.GetBoundingBox()
        print('  silk', item.GetClass(), XY(r.GetTopLeft()), XY(r.GetBottomRight()))
print('--- C6 pads / D1 pads ---')
for ref in ('C6', 'D1', 'R8'):
    for p in fp(ref).Pads():
        print(f"  {ref}-{p.GetNumber()} {p.GetNetname()} {XY(p.GetPosition())} {pcbnew.ToMM(p.GetSize().x):.2f}x{pcbnew.ToMM(p.GetSize().y):.2f}")
