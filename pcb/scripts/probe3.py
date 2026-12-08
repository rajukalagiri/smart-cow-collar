# Probe 3 (30 Nov 2026, read-only): verify the SUP_OUT B-preroute corridor and
# TAMPER text candidates against the ACTUAL routed tracks.
# 1. All F tracks crossing x=27.4, y 20.6..22.0 (island/11.71 boundary).
# 2. All B tracks in window x 20..28, y 19..25 (SUP_OUT B path corridor).
# 3. All F tracks in rects: (10..14, 19..21), (25..30, 18..20), (17..20, 18..23).
# 4. F fragment containing points just north of the U6-1 island.
import pcbnew, os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import design
KD = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', 'kicad'))
b = pcbnew.LoadBoard(f'{KD}/cow_collar_v4.kicad_pcb')
def XY(v):
    return (round(pcbnew.ToMM(v.x) - design.OX, 2), round(pcbnew.ToMM(v.y) - design.OY, 2))

print('--- 1. F tracks crossing x=27.4, y 20.6..22.0 ---')
for t in b.GetTracks():
    if t.GetLayer() != pcbnew.F_Cu or t.GetClass() == 'PCB_VIA':
        continue
    s, e = XY(t.GetStart()), XY(t.GetEnd())
    if (s[0] - 27.4) * (e[0] - 27.4) <= 0 and min(s[1], e[1]) <= 22.0 and max(s[1], e[1]) >= 20.6:
        print(f'  {t.GetNetname()} {s} -> {e}')
print('--- 1b. F pads overlapping x 27.0..27.8, y 20.6..22.0 ---')
for f in b.GetFootprints():
    for p in f.Pads():
        x, y = XY(p.GetPosition())
        w, h = pcbnew.ToMM(p.GetSize().x) / 2, pcbnew.ToMM(p.GetSize().y) / 2
        if x + w >= 27.0 and x - w <= 27.8 and y + h >= 20.6 and y - h <= 22.0:
            print(f'  {f.GetReference()}-{p.GetNumber()} {p.GetNetname()} ({x},{y}) {w*2:.2f}x{h*2:.2f}')

print('--- 2. B tracks in window x 20..28, y 19..25 ---')
for t in b.GetTracks():
    if t.GetLayer() != pcbnew.B_Cu:
        continue
    s, e = XY(t.GetStart()), XY(t.GetEnd())
    if t.GetClass() == 'PCB_VIA':
        x, y = s
        if 20 <= x <= 28 and 19 <= y <= 25:
            print(f'  VIA {t.GetNetname()} ({x},{y})')
        continue
    if max(min(s[0], e[0]), 20) <= min(max(s[0], e[0]), 28) and max(min(s[1], e[1]), 19) <= min(max(s[1], e[1]), 25):
        print(f'  {t.GetNetname()} {s} -> {e}')

print('--- 3a. F tracks in rect x 10..14, y 19..21 ---')
for t in b.GetTracks():
    if t.GetLayer() != pcbnew.F_Cu or t.GetClass() == 'PCB_VIA':
        continue
    s, e = XY(t.GetStart()), XY(t.GetEnd())
    if max(min(s[0], e[0]), 10) <= min(max(s[0], e[0]), 14) and max(min(s[1], e[1]), 19) <= min(max(s[1], e[1]), 21):
        print(f'  {t.GetNetname()} {s} -> {e}')
print('--- 3b. F tracks in rect x 25..30, y 18..20 ---')
for t in b.GetTracks():
    if t.GetLayer() != pcbnew.F_Cu or t.GetClass() == 'PCB_VIA':
        continue
    s, e = XY(t.GetStart()), XY(t.GetEnd())
    if max(min(s[0], e[0]), 25) <= min(max(s[0], e[0]), 30) and max(min(s[1], e[1]), 18) <= min(max(s[1], e[1]), 20):
        print(f'  {t.GetNetname()} {s} -> {e}')
print('--- 3c. F tracks in rect x 17..20, y 18..23 ---')
for t in b.GetTracks():
    if t.GetLayer() != pcbnew.F_Cu or t.GetClass() == 'PCB_VIA':
        continue
    s, e = XY(t.GetStart()), XY(t.GetEnd())
    if max(min(s[0], e[0]), 17) <= min(max(s[0], e[0]), 20) and max(min(s[1], e[1]), 18) <= min(max(s[1], e[1]), 23):
        print(f'  {t.GetNetname()} {s} -> {e}')

print('--- 4. F fragment at points north of U6-1 island ---')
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
for z in b.Zones():
    if z.GetZoneName() == 'GND_F' and z.GetLayer() == pcbnew.F_Cu:
        polys = outlines_of(z)
        for (px, py) in [(28.0, 20.4), (28.0, 20.2), (28.0, 19.9), (27.6, 20.4), (25.5, 20.25), (25.0, 20.5), (26.0, 20.0), (25.56, 17.25), (32.06, 16.05)]:
            hit = [round(a, 1) for a, pts in polys if in_poly(px, py, pts)]
            print(f'  ({px},{py}) in F fragment area {hit if hit else "NONE"}')
print('--- B fragment at SUP_OUT via/path points ---')
for z in b.Zones():
    if z.GetZoneName() == 'GND_B' and z.GetLayer() == pcbnew.B_Cu:
        polys = outlines_of(z)
        for (px, py) in [(26.5, 23.0), (26.5, 24.3), (21.3, 24.3), (21.3, 19.9), (21.45, 22.45)]:
            hit = [round(a, 1) for a, pts in polys if in_poly(px, py, pts)]
            print(f'  ({px},{py}) in B fragment area {hit if hit else "NONE"}')
print('--- clearance rule: zone clearance + track clearance from board setup ---')
print('  track min width / clearance:', pcbnew.ToMM(b.GetDesignSettings().GetTrackWidth(0)), pcbnew.ToMM(b.GetDesignSettings().m_MinClearance))
for z in b.Zones():
    if z.GetZoneName() == 'GND_F':
        print('  GND_F zone clearance:', pcbnew.ToMM(z.GetLocalClearance()), 'min width:', pcbnew.ToMM(z.GetMinThickness()))
        break
