# v4.1 (30 Nov 2026): a stitch via must sit inside FILLED GND pour on BOTH
# layers - ok() used to check clearance only, not pour coverage. Build 3
# placed a via at (16.5,13.5) where the F.Cu pour is only a sliver: DRC
# flagged it dangling + unconnected on F.Cu. The check below requires the
# via centre AND a 0.35 mm cross around it to be inside a filled GND
# polygon on each layer (0.35 mm > via radius 0.3 mm, so the barrel is
# surrounded by pour and thermal spokes fit).
# v2 differences: no coin-cell contact pad to keep clear of (v1's 10.8 mm exclusion
# around (21, 20.6) removed); antenna keep-out rule areas are board-level zones
# (not footprint zones), so they are read from b.GetZones() here.
# Extra explicit fanout points may be passed as "x,y" args, e.g. U2 GND pad 3.
# Run: python3 stitch.py [x,y ...]
import pcbnew, os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import design
KD = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', 'kicad'))
path = f'{KD}/cow_collar_v4.kicad_pcb'
b = pcbnew.LoadBoard(path)
mm = pcbnew.FromMM
gnd = b.FindNet('/GND')
gc = gnd.GetNetCode()
R = 0.3
CL = 0.3
objs = []
pth = []  # v4: (x, y, drill) of every PTH pad - a stitch via 0.2 mm from a PTH
# hole violates hole-to-hole even when the pad is on the same (GND) net, because
# same-net pads are skipped by the shape-collision test below (v4 DRC catch).
for fp in b.GetFootprints():
    for p in fp.Pads():
        for L in (pcbnew.F_Cu, pcbnew.B_Cu):
            if p.IsOnLayer(L) or p.GetAttribute() in (pcbnew.PAD_ATTRIB_NPTH, pcbnew.PAD_ATTRIB_PTH):
                objs.append((p.GetNetCode(), p.GetEffectiveShape(L),
                             p.GetAttribute() == pcbnew.PAD_ATTRIB_NPTH or fp.GetReference().startswith('H')))
        if p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH:
            pos = p.GetPosition()
            pth.append((pcbnew.ToMM(pos.x) - design.OX, pcbnew.ToMM(pos.y) - design.OY,
                        pcbnew.ToMM(p.GetDrillSize().x)))
    for z in fp.Zones():
        objs.append(('keep', z, True))
for z in b.Zones():
    if z.GetIsRuleArea():
        objs.append(('keep', z, True))
tracks = [t for t in b.GetTracks()]
for t in tracks:
    objs.append((t.GetNetCode(), t.GetEffectiveShape(), False))
extra = [(float(a.split(',')[0]), float(a.split(',')[1])) for a in sys.argv[1:]]
cands = [(x * 1.0, y * 1.0) for x in [i * 1.5 for i in range(1, 24)] for y in [j * 1.5 for j in range(1, 20)]]
added = []
existing_vias = [(pcbnew.ToMM(t.GetPosition().x) - design.OX, pcbnew.ToMM(t.GetPosition().y) - design.OY)
                 for t in b.GetTracks() if t.GetClass() == 'PCB_VIA']


def outlines_of(zone):
    ps = zone.GetFilledPolysList(zone.GetLayer())
    res = []
    for i in range(ps.OutlineCount()):
        ol = ps.Outline(i)
        pts = []
        for j in range(ol.GetPointCount()):
            p = ol.GetPoint(j)
            pts.append((pcbnew.ToMM(p.x) - design.OX, pcbnew.ToMM(p.y) - design.OY))
        a = 0.0
        for k in range(len(pts)):
            x1, y1 = pts[k]; x2, y2 = pts[(k + 1) % len(pts)]
            a += x1 * y2 - x2 * y1
        res.append((abs(a) / 2.0, pts))
    return res

def in_poly(x, y, pts):
    inside = False
    n = len(pts)
    j = n - 1
    for i in range(n):
        xi, yi = pts[i]; xj, yj = pts[j]
        if ((yi > y) != (yj > y)) and (x < (xj - xi) * (y - yi) / (yj - yi) + xi):
            inside = not inside
        j = i
    return inside

# v4.1: fill first so the outlines below are current, then require every
# stitch via to sit inside filled GND pour on both layers.
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
zones_by_name = {}
for z in b.Zones():
    if not z.GetIsRuleArea():
        zones_by_name.setdefault(z.GetZoneName(), {})[z.GetLayer()] = z
zf = outlines_of(zones_by_name['GND_F'][pcbnew.F_Cu])
zb = outlines_of(zones_by_name['GND_B'][pcbnew.B_Cu])

def in_pour(x, y):
    # centre + 0.35 mm cross inside a filled GND polygon on BOTH layers
    for dx, dy in ((0, 0), (0.35, 0), (-0.35, 0), (0, 0.35), (0, -0.35)):
        if not any(in_poly(x + dx, y + dy, pts) for _, pts in zf):
            return False
        if not any(in_poly(x + dx, y + dy, pts) for _, pts in zb):
            return False
    return True

def ok(x, y):
    if x < 1.2 or y < 1.2 or x > design.BOARD_W - 1.2 or y > design.BOARD_H - 1.2:
        return False
    if not in_pour(x, y):
        return False
    pt = pcbnew.VECTOR2I(mm(design.OX + x), mm(design.OY + y))
    c = pcbnew.SHAPE_CIRCLE(pt, mm(R))
    for net, sh, hard in objs:
        if net == 'keep':
            if sh.GetIsRuleArea() and (sh.Outline().Contains(pt) or sh.Outline().Collide(pt, mm(0.6))):
                return False
            continue
        if (net != gc or hard) and sh.Collide(c, mm(CL)):
            return False
    for px, py, drill in pth:
        if math.hypot(px - x, py - y) < R + drill / 2 + 0.25:
            return False
    for vx, vy in existing_vias:
        if math.hypot(vx - x, vy - y) < 1.0:
            return False
    for (ax, ay) in added:
        if math.hypot(ax - x, ay - y) < 2.4:
            return False
    return True


for x, y in extra + cands:
    if ok(x, y):
        v = pcbnew.PCB_VIA(b)
        v.SetPosition(pcbnew.VECTOR2I(mm(design.OX + x), mm(design.OY + y)))
        v.SetWidth(pcbnew.F_Cu, mm(0.6))
        v.SetDrill(mm(0.3))
        v.SetNet(gnd)
        b.Add(v)
        added.append((x, y))
print('stitch vias', len(added))
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
pcbnew.SaveBoard(path, b)
