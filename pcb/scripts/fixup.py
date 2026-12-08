# Fixup after first Freerouting pass (28 Nov 2026):
# 1. Remove the west fanout (via at 19.5,25.25 + track): it crosses the F.Cu SDA
#    track at x=19.798 and shorts the B.Cu TAMPER diagonal.
# 2. Connect U2 GND pad 3 east to U2 GND pad 8 (21.763,25.25) with a 0.2 mm
#    F.Cu track at y=25.25 (clears pads 5/6/7 by 0.24 mm, SDA/VDD tracks clear).
# 3. Set solid zone connection on the 5 GND pads DRC flags as starved-thermal
#    (only 1 thermal spoke fits: U2-3, J3-4, C3-2, C5-2, R1-2). Solid GND on
#    these small pads is fine for JLC SMT; it does not weaken any global rule.
# 4. Re-fill the GND zones.
# 5. v4 (30 Nov 2026): R9 GND pad 2 fanout and U5 GND fanout use a PROBE, not a
#    fixed coordinate: v4's new VBAT_RAW branch (to R13) re-routes the top-right
#    tracks, so v2.1's fixed via at (40.15, 10.2) now nearly touches VBAT_RAW
#    (0.004 mm clearance) and v2.1's fixed fragment via at (15.0, 12.5) now
#    shorts the re-routed NTC_SENSE / LED_R tracks. The probe searches a 0.25 mm
#    grid around the target for the nearest spot a 0.6/0.3 mm via fits with
#    0.3 mm clearance to every other net (same test as stitch.py) plus
#    hole-to-hole clearance to PTH drills.
#    v4.1 (30 Nov 2026): the R9/U5 fanouts MOVED to preroute.py (run BEFORE
#    Freerouting). Adding them here, after routing, caused 3 DRC violations
#    in the first v4.1 build: the straight fanout tracks crossed the routed
#    PIEZO_REF track (U5) and the routed Q2_G diagonal (R9). See preroute.py.
# 6. v4: the fixed fragment via at (15.0, 12.5) is REMOVED - instead, every small
#    F.Cu/B.Cu GND-pour polygon with no GND via/pad inside it gets a probed via
#    placed inside it (and inside a pour polygon on the other layer). DRC after
#    this run decides whether anything is still isolated (see STATUS).
# 7. v4: new starved pads C2-2, R12-2, U5-2 get solid zone connection.
#    v4.1: U5 pad 3 is PIEZO_REF, NOT GND - it was in v4's starved list and
#    got a pad-to-pad GND track to pin 2. That track would SHORT the new
#    R15/R16 reference divider to GND. In v4.1 U5-3 is NOT in the starved
#    list, there is NO U5 2-3 track, and the probed GND via serves pin 2 only.
# NOTE: pcbnew quirk - Board.Remove() breaks the typing of later
# GetFootprints() results, so all pads are fetched FIRST via FindFootprintByReference.
import pcbnew, os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import design
KD = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', 'kicad'))
path = f'{KD}/cow_collar_v4.kicad_pcb'
b = pcbnew.LoadBoard(path)
mm = pcbnew.FromMM
gnd = b.FindNet('/GND')

def pad(ref, num):
    fp = b.FindFootprintByReference(ref)
    assert fp is not None, ref
    for p in fp.Pads():
        if p.GetNumber() == num:
            return p
    raise AssertionError((ref, num))

u2_3 = pad('U2', '3')
u2_8 = pad('U2', '8')
# v4.3: U5 is GONE (piezo path removed) - there is no U5 pad 3 to fetch,
# solid-connect, or track to GND. The R9 GND fanout lives in preroute.py.
starved = [pad(r, n) for r, n in [('U2', '3'), ('J3', '4'), ('C3', '2'), ('C5', '2'), ('R1', '2'),
                                   ('C2', '2'), ('J1', '2'),
                                   # v4.3: C7 pad 2 (GND) added pre-emptively
                                   # (same starved-thermal risk as C3/C4/C5-2).
                                   # U5/R12/R16 are GONE in v4.3 (piezo path
                                   # removed) - do NOT re-add them here.
                                   ('C7', '2'),
                                   # v4.4: C8 pad 2 (GND) and Q3 pad 2 (GND)
                                   # added pre-emptively (same starved-thermal
                                   # risk as C3/C4/C5-2; Q3-2 sits in the
                                   # north-east corner where the pour is cut
                                   # by the Q2/LINK1 tracks).
                                   ('C8', '2'), ('Q3', '2'),
                                   # v4.3: U2 pad 5 (GND) and C6 pad 2 (GND)
                                   # starved-thermal (1 spoke) on build 1;
                                   # J2 pad 2 (GND, PTH) added pre-emptively
                                   # (its B.Cu pour fragment was an island on
                                   # build 1 - see also the J2 move to (21,21.5)).
                                   ('U2', '5'), ('C6', '2'), ('J2', '2'), ('U6', '1'),
                                   # v4.1: C4 pad 2 (GND) - third build DRC
                                   # flagged it starved-thermal (1 spoke).
                                   # Freerouting's optimizer is non-deterministic
                                   # run to run, so the pour fragments (and
                                   # which pad starves) vary; the list grows
                                   # until a build passes DRC (v4 needed 4 runs).
                                   ('C4', '2')]]

# 1. remove west fanout via + track
removed = 0
for t in list(b.GetTracks()):
    if t.GetClass() == 'PCB_VIA':
        if abs(pcbnew.ToMM(t.GetPosition().x) - 119.5) < 0.01 and abs(pcbnew.ToMM(t.GetPosition().y) - 125.25) < 0.01:
            b.Remove(t); removed += 1
    else:
        s, e = t.GetStart(), t.GetEnd()
        pts = {(round(pcbnew.ToMM(s.x), 2), round(pcbnew.ToMM(s.y), 2)),
               (round(pcbnew.ToMM(e.x), 2), round(pcbnew.ToMM(e.y), 2))}
        if pts == {(120.24, 125.25), (119.5, 125.25)} and t.GetNetname() == '/GND':
            b.Remove(t); removed += 1
print('removed west fanout items:', removed)

# 2. pad3 -> pad8 track
t = pcbnew.PCB_TRACK(b)
t.SetStart(u2_3.GetPosition())
t.SetEnd(u2_8.GetPosition())
t.SetWidth(mm(0.2)); t.SetNet(gnd); t.SetLayer(pcbnew.F_Cu)
b.Add(t)
print('pad3->pad8 track added')

# 2b. v4.3 build 3/4: U2 GND pad 5 fanout. Build 3 used a DIAGONAL pad5->pad3
# which shorted SDA pad 4 (0.035 mm at its south edge - the diagonal closes
# on pad 4 as it goes south). Build 4 drops VERTICALLY from pad 5 at x=17.75
# to the pad3->pad8 row at y=24.25: clears SDA pad 4 by 0.22 mm, joins the
# pad3->pad8 GND track (same net) and passes THROUGH the 0.15 mm2 orphan
# sliver (x 17.47..18.04), connecting both. Horizontal track pad5->pad6
# joins U2-6/7/8 in the connected 20.9 mm2 fragment (kept from build 3).
u2_5 = pad('U2', '5')
u2_6 = pad('U2', '6')
_u2_5_pos = u2_5.GetPosition()
_u2_3_y = u2_3.GetPosition().y
for _a, _b in ((u2_5, pcbnew.VECTOR2I(_u2_5_pos.x, _u2_3_y)), (u2_5, u2_6)):
    _t = pcbnew.PCB_TRACK(b)
    _t.SetStart(_a.GetPosition() if hasattr(_a, 'GetPosition') else _a)
    _t.SetEnd(_b.GetPosition() if hasattr(_b, 'GetPosition') else _b)
    _t.SetWidth(mm(0.2)); _t.SetNet(gnd); _t.SetLayer(pcbnew.F_Cu)
    b.Add(_t)
print('u2-5 fanout tracks added: to pad3 row and to pad6')

# 2c. v4.3 build 6/8: J3 GND pad 4 fanout. J3-4 (18.0,26.865) sits in a
# pour-free pocket (TC2030 pads + SWDIO/SWDCLK/UART tracks cut the pour
# around it) and a leftover stitch via at (18.17,29.3) dangled in the same
# pocket (build 5 DRC: via_dangling + unconnected via<->J3-4). Build 6 tried
# a straight north track to (18.0,25.5) - it CROSSED the SDA horizontal at
# y 25.859 (build 7 DRC tracks_crossing; the SDA route from U2-4 runs south
# to (17.059,25.39), diagonal to (17.528,25.859), then east at y 25.859).
# Build 8 goes WEST then NORTH instead: J3-4 west to (17.4,26.865) (clears
# J3-2 by 0.18), north to (17.4,26.5), landing in the connected 3.1 mm2 F
# fragment (probed: contains GND via (17.469,26.412) to the main B pour).
# The north leg touches that via (same net) and clears the SDA horizontal
# by 0.54 and the SDA diagonal by 0.67. The dangling via is deleted by the
# cleanup in section 6b below.
j3_4 = pad('J3', '4')
_j34 = j3_4.GetPosition()
assert abs(pcbnew.ToMM(_j34.x) - design.OX - 18.0) < 0.05 and abs(pcbnew.ToMM(_j34.y) - design.OY - 26.865) < 0.05, f'J3 pad 4 moved: {pcbnew.ToMM(_j34.x) - design.OX},{pcbnew.ToMM(_j34.y) - design.OY}'
for _s, _e in (((18.0, 26.865), (17.4, 26.865)), ((17.4, 26.865), (17.4, 26.5))):
    _t = pcbnew.PCB_TRACK(b)
    _t.SetStart(pcbnew.VECTOR2I(mm(design.OX + _s[0]), mm(design.OY + _s[1])))
    _t.SetEnd(pcbnew.VECTOR2I(mm(design.OX + _e[0]), mm(design.OY + _e[1])))
    _t.SetWidth(mm(0.2)); _t.SetNet(gnd); _t.SetLayer(pcbnew.F_Cu)
    b.Add(_t)
print('j3-4 fanout track added: west to (17.4, 26.865), north to (17.4, 26.5)')

# 3. solid zone connection on starved pads
solid = getattr(pcbnew, 'ZONE_CONNECTION_FULL', None)
if solid is None:
    solid = getattr(pcbnew, 'ZONE_CONNECTION_SOLID', None)
print('solid connection enum:', solid)
for p in starved:
    p.SetLocalZoneConnection(solid)
print('solid set on', len(starved), 'pads')
# 5. v4.1: R9/U5 GND fanouts are in preroute.py now (see header note 5) -
#    the probe + straight-track code that used to live here crossed routed
#    tracks (3 DRC violations, first v4.1 build). Only build_objs/via_ok/
#    add_gnd_via remain here, for the island-via section below.
def build_objs():
    objs = []
    pth = []
    for fp in b.GetFootprints():
        for p in fp.Pads():
            for L in (pcbnew.F_Cu, pcbnew.B_Cu):
                if p.IsOnLayer(L) or p.GetAttribute() in (pcbnew.PAD_ATTRIB_NPTH, pcbnew.PAD_ATTRIB_PTH):
                    objs.append((p.GetNetCode(), p.GetEffectiveShape(L),
                                 p.GetAttribute() == pcbnew.PAD_ATTRIB_NPTH or fp.GetReference().startswith('H')))
            if p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH:
                pos = p.GetPosition()
                pth.append((pcbnew.ToMM(pos.x) - design.OX, pcbnew.ToMM(pos.y) - design.OY, pcbnew.ToMM(p.GetDrillSize().x)))
        for z in fp.Zones():
            objs.append(('keep', z, True))
    for z in b.Zones():
        if z.GetIsRuleArea():
            objs.append(('keep', z, True))
    for t in b.GetTracks():
        objs.append((t.GetNetCode(), t.GetEffectiveShape(), False))
    return objs, pth

def via_ok(objs, pth, gc, x, y, extra_vias=(), cl=0.3):
    R = 0.3
    if x < 1.2 or y < 1.2 or x > design.BOARD_W - 1.2 or y > design.BOARD_H - 1.2:
        return False
    pt = pcbnew.VECTOR2I(mm(design.OX + x), mm(design.OY + y))
    c = pcbnew.SHAPE_CIRCLE(pt, mm(R))
    for net, sh, hard in objs:
        if net == 'keep':
            if sh.GetIsRuleArea() and (sh.Outline().Contains(pt) or sh.Outline().Collide(pt, mm(0.6))):
                return False
            continue
        if (net != gc or hard) and sh.Collide(c, mm(cl)):
            return False
    for px, py, drill in pth:
        if math.hypot(px - x, py - y) < R + drill / 2 + 0.25:
            return False
    for vx, vy in extra_vias:
        if math.hypot(vx - x, vy - y) < 1.0:
            return False
    return True

def add_gnd_via(x, y):
    v = pcbnew.PCB_VIA(b)
    v.SetPosition(pcbnew.VECTOR2I(mm(design.OX + x), mm(design.OY + y)))
    v.SetWidth(pcbnew.F_Cu, mm(0.6))
    v.SetDrill(mm(0.3))
    v.SetNet(gnd)
    b.Add(v)
    return v

objs, pth = build_objs()
gc = gnd.GetNetCode()

# 6. v4: stitch isolated GND-pour islands to the other layer. Freerouting cuts the
# F.Cu pour into many polygons; any polygon with no GND via/pad inside it is an
# island that DRC reports as "zones unconnected". Probe each small polygon for a
# via spot that is inside it AND inside a pour polygon on the other layer.
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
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
zones_by_name = {}
for z in b.Zones():
    if not z.GetIsRuleArea():
        zones_by_name.setdefault(z.GetZoneName(), {})[z.GetLayer()] = z
zf = outlines_of(zones_by_name['GND_F'][pcbnew.F_Cu])
zb = outlines_of(zones_by_name['GND_B'][pcbnew.B_Cu])
connectors = []
for t in b.GetTracks():
    if t.GetClass() == 'PCB_VIA' and t.GetNetname() == '/GND':
        connectors.append((pcbnew.ToMM(t.GetPosition().x) - design.OX, pcbnew.ToMM(t.GetPosition().y) - design.OY))
    # v4.3 build 6: a GND TRACK passing through a small polygon connects it
    # too - the 0.15 mm2 sliver under U2 is joined by the U2-5 vertical fanout
    # track (its south endpoint sits inside the sliver), but the probe only
    # counted vias/pads and warned falsely. Track endpoints count as connectors.
    if t.GetClass() != 'PCB_VIA' and t.GetNetname() == '/GND':
        for _ep in (t.GetStart(), t.GetEnd()):
            connectors.append((pcbnew.ToMM(_ep.x) - design.OX, pcbnew.ToMM(_ep.y) - design.OY))
for fp in b.GetFootprints():
    for p in fp.Pads():
        # only vias and PTH pads bridge layers: an SMD GND pad inside a pour
        # polygon does NOT connect that polygon to the other layer (v4 DRC catch:
        # the C3-2 fragment's only "connector" was its own SMD pad).
        if p.GetNetname() == '/GND' and p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH:
            connectors.append((pcbnew.ToMM(p.GetPosition().x) - design.OX, pcbnew.ToMM(p.GetPosition().y) - design.OY))
island_vias = []
for layer_polys, other_polys, tag in ((zf, zb, 'F'), (zb, zf, 'B')):
    for area, pts in layer_polys:
        if area >= 12.0:
            continue
        if any(in_poly(cx, cy, pts) for cx, cy in connectors):
            continue
        xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
        ccx, ccy = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
        cands = []
        gx = min(xs)
        while gx <= max(xs):
            gy = min(ys)
            while gy <= max(ys):
                cands.append((math.hypot(gx - ccx, gy - ccy), gx, gy))
                gy += 0.1
            gx += 0.1
        cands.sort()
        for _, x, y in cands:
            if not in_poly(x, y, pts):
                continue
            if not any(in_poly(x, y, op) for _, op in other_polys):
                continue
            # island vias use 0.2 mm clearance (DRC min is 0.15 mm; the C3
            # fragment is only 0.8 mm wide, so the 0.3 mm probe used elsewhere
            # can never fit a 0.6 mm via in it). Best spot found ~0.25 mm clear.
            if not via_ok(objs, pth, gc, x, y, extra_vias=island_vias, cl=0.2):
                continue
            add_gnd_via(x, y)
            island_vias.append((x, y))
            connectors.append((x, y))
            print('island via on layer', tag, 'area', round(area, 2), 'at', (x, y))
            break
        else:
            print('WARNING no via spot for isolated pour polygon area', round(area, 2), 'layer', tag)

# 6b. v4.3 build 6: delete dangling GND vias. stitch.py never deletes old
# vias (it only avoids placing new ones near them), and gen_pcb.py preserves
# vias across builds, so a via stranded by a later re-route survives as a
# dangling via (build 5: (18.17,29.3), in no pour on either layer, no track
# attached). A GND via is kept if it has a track endpoint on it (preroute
# fanouts) or sits inside filled GND pour on BOTH layers (stitch vias); any
# other GND via is deleted. Runs after all pad fetches (Board.Remove breaks
# GetFootprints typing - see header note) and before the final refill.
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
_zf2 = outlines_of(zones_by_name['GND_F'][pcbnew.F_Cu])
_zb2 = outlines_of(zones_by_name['GND_B'][pcbnew.B_Cu])
def _in_pour(x, y):
    # v4.3 build 7: centre-only. The 0.35 mm cross test was stricter than a
    # via's real connection (the 0.3 mm barrel touches pour if its centre is
    # inside the polygon) and DELETED island vias that section 6 had just
    # placed near a fragment edge - build 6 lost the C4-2 fragment's bridge
    # that way (2 zone-unconnected). A via whose centre is inside a filled
    # GND polygon on both layers is connected; anything else is dangling.
    if not any(in_poly(x, y, _pts) for _, _pts in _zf2):
        return False
    if not any(in_poly(x, y, _pts) for _, _pts in _zb2):
        return False
    return True
_track_ends = set()
for _t in b.GetTracks():
    if _t.GetClass() != 'PCB_VIA':
        _track_ends.add((round(pcbnew.ToMM(_t.GetStart().x) - design.OX, 3), round(pcbnew.ToMM(_t.GetStart().y) - design.OY, 3)))
        _track_ends.add((round(pcbnew.ToMM(_t.GetEnd().x) - design.OX, 3), round(pcbnew.ToMM(_t.GetEnd().y) - design.OY, 3)))
_dropped = 0
for _v in [t for t in b.GetTracks() if t.GetClass() == 'PCB_VIA' and t.GetNetname() == '/GND']:
    _vx = round(pcbnew.ToMM(_v.GetPosition().x) - design.OX, 3)
    _vy = round(pcbnew.ToMM(_v.GetPosition().y) - design.OY, 3)
    if (_vx, _vy) in _track_ends:
        continue
    if _in_pour(_vx, _vy):
        continue
    b.Remove(_v)
    _dropped += 1
    print('dangling GND via removed at', (_vx, _vy))
print('dangling via cleanup dropped', _dropped)

# 7. Refill zones after all edits.
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
pcbnew.SaveBoard(path, b)
print('fixup saved')
