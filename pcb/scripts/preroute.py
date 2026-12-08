# Pre-route the R9 GND fanout BEFORE Freerouting (v4.1 pattern, 30 Nov 2026;
# v4.3: U5 is GONE, so only the R9 fanout remains):
# R9 pad 2 (GND) needs a 0.6/0.3 mm via + 0.2 mm F.Cu track, but the track is
# drawn as a straight line that Freerouting cannot move - so if the fanout is
# added AFTER routing (as v4's fixup.py did), the straight track can CROSS a
# routed track of another net. First v4.1 build proved it: the R9 GND track
# crossed the routed Q2_G diagonal (crossing + 0.0455 mm clearance).
# Fix: place the fanout BEFORE routing, as a fixed obstacle. Freerouting
# then routes Q2_G around it.
# v4.3 geometry: R9 is now 0402 at (33.5, 12.5, rot 90); pad 2 (GND) sits at
# (33.5, 12.0). Via at (33.8, 10.5), track pad 2 -> via (diagonal). Spots
# verified pad-clear 30 Nov 2026 (probe: 0.3 mm via clearance, 0.15 mm track
# clearance vs other-net pads) - and re-checked at runtime below against the
# actual pads before anything is written. The via clears Q2 pin 2 (VBAT_RAW)
# by 0.90 mm centre-to-corner and Q2 pin 3 (VBAT_SW) by 1.70 mm; the track
# clears Q2 pin 2 by 0.80 mm (nearest corner to segment, less half-width).
import pcbnew, os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import design
KD = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', 'kicad'))
path = f'{KD}/cow_collar_v4.kicad_pcb'
b = pcbnew.LoadBoard(path)
mm = pcbnew.FromMM
gnd = b.FindNet('/GND')
gc = gnd.GetNetCode()

def pad(ref, num):
    fp = b.FindFootprintByReference(ref)
    assert fp is not None, ref
    for p in fp.Pads():
        if p.GetNumber() == num:
            return p
    raise AssertionError((ref, num))

def check_via(x, y, cl=0.3):
    # 0.6 mm via must clear every other-net pad (and keepout) by cl.
    pt = pcbnew.VECTOR2I(mm(design.OX + x), mm(design.OY + y))
    c = pcbnew.SHAPE_CIRCLE(pt, mm(0.3))
    for fp in b.GetFootprints():
        for p in fp.Pads():
            if p.GetNetname() == '/GND':
                continue
            for L in (pcbnew.F_Cu, pcbnew.B_Cu):
                if not p.IsOnLayer(L) and p.GetAttribute() != pcbnew.PAD_ATTRIB_PTH:
                    continue
                if p.GetEffectiveShape(L).Collide(c, mm(cl)):
                    raise AssertionError(f'preroute via ({x},{y}) too close to {fp.GetReference()} pad {p.GetNumber()} {p.GetNetname()}')
    for z in b.Zones():
        if z.GetIsRuleArea() and (z.Outline().Contains(pt) or z.Outline().Collide(pt, mm(0.6))):
            raise AssertionError(f'preroute via ({x},{y}) inside keepout {z.GetZoneName()}')

def check_track(x1, y1, x2, y2, cl=0.15):
    # 0.2 mm track must clear every other-net F.Cu pad by cl.
    t = pcbnew.PCB_TRACK(b)
    t.SetStart(pcbnew.VECTOR2I(mm(design.OX + x1), mm(design.OY + y1)))
    t.SetEnd(pcbnew.VECTOR2I(mm(design.OX + x2), mm(design.OY + y2)))
    t.SetWidth(mm(0.2)); t.SetLayer(pcbnew.F_Cu)
    sh = t.GetEffectiveShape()
    for fp in b.GetFootprints():
        for p in fp.Pads():
            if p.GetNetname() == '/GND' or not p.IsOnLayer(pcbnew.F_Cu):
                continue
            if p.GetEffectiveShape(pcbnew.F_Cu).Collide(sh, mm(cl)):
                raise AssertionError(f'preroute track ({x1},{y1})->({x2},{y2}) too close to {fp.GetReference()} pad {p.GetNumber()} {p.GetNetname()}')

def add_gnd_via(x, y):
    v = pcbnew.PCB_VIA(b)
    v.SetPosition(pcbnew.VECTOR2I(mm(design.OX + x), mm(design.OY + y)))
    v.SetWidth(pcbnew.F_Cu, mm(0.6))
    v.SetDrill(mm(0.3))
    v.SetNet(gnd)
    b.Add(v)

def add_track(p1, p2):
    t = pcbnew.PCB_TRACK(b)
    t.SetStart(p1); t.SetEnd(p2)
    t.SetWidth(mm(0.2)); t.SetNet(gnd); t.SetLayer(pcbnew.F_Cu)
    b.Add(t)

# v4.3 build 6: C7 GND fanout. C7-2 (GND) is the NORTH pad at (7.8,13.52)
# (rot 90 swaps the pads vs the schematic order). Build 4's west detour
# (x 7.5) worked but BLOCKED the VBAT_EN route (Freerouting left R14-2
# unconnected in build 5) - the detour's west+south legs form a wall across
# the only west corridor. Build 6 moves the whole stack west to x 7.8, which
# re-opens the ORIGINAL diagonal: C7-2 -> (9.2,14.5) passes U1 pad 6's SW
# corner (9.0,14.0) with 0.195 mm edge clearance (hand-computed; the runtime
# check below verifies it against the real pads), then east at y 14.5
# (clears U1-6/7 by 0.40) to a via at (11.8,14.5), inside the B GND pour
# (probed) and clear of the VDD B-track by 0.28 and SCL B by 0.90.
# The stack move also frees the west corridor for the VBAT_EN preroute below.
c7_2 = pad('C7', '2')
cx, cy = pcbnew.ToMM(c7_2.GetPosition().x) - design.OX, pcbnew.ToMM(c7_2.GetPosition().y) - design.OY
assert abs(cx - 7.8) < 0.05 and abs(cy - 13.52) < 0.05, f'C7 pad 2 moved: ({cx},{cy})'
check_via(11.8, 14.5)
check_track(cx, cy, 9.2, 14.5)
check_track(9.2, 14.5, 11.8, 14.5)
add_gnd_via(11.8, 14.5)
add_track(c7_2.GetPosition(), pcbnew.VECTOR2I(mm(design.OX + 9.2), mm(design.OY + 14.5)))
add_track(pcbnew.VECTOR2I(mm(design.OX + 9.2), mm(design.OY + 14.5)),
          pcbnew.VECTOR2I(mm(design.OX + 11.8), mm(design.OY + 14.5)))
print('preroute: C7 GND fanout added: via at (11.8, 14.5)')

# v4.4: C8 GND fanout (brief H1: 2 GND vias). C8-2 (GND) is the EAST pad at
# (15.45,21.5) (0805 rot 0). Via 1 at (16.2,21.5) (east, short horizontal
# track); via 2 at (15.45,23.0) (south, vertical track). Both clear U2's pads
# (x >= 17, y >= 23: via 1 clears by 0.8, via 2 by 1.25) and C3's pads
# (x <= 13.75: via 2 clears by 1.4). Same-net (GND) pads are skipped by the
# checks below, as in the C7 fanout.
c8_2 = pad('C8', '2')
_c8x, _c8y = pcbnew.ToMM(c8_2.GetPosition().x) - design.OX, pcbnew.ToMM(c8_2.GetPosition().y) - design.OY
assert abs(_c8x - 15.45) < 0.05 and abs(_c8y - 21.5) < 0.05, f'C8 pad 2 moved: ({_c8x},{_c8y})'
check_via(16.2, 21.5)
check_via(15.45, 23.0)
check_track(_c8x, _c8y, 16.2, 21.5)
check_track(_c8x, _c8y, 15.45, 23.0)
add_gnd_via(16.2, 21.5)
add_gnd_via(15.45, 23.0)
add_track(c8_2.GetPosition(), pcbnew.VECTOR2I(mm(design.OX + 16.2), mm(design.OY + 21.5)))
add_track(c8_2.GetPosition(), pcbnew.VECTOR2I(mm(design.OX + 15.45), mm(design.OY + 23.0)))
print('preroute: C8 GND fanout added: vias at (16.2, 21.5) and (15.45, 23.0)')

# v4.3 build 6: VBAT_EN preroute. Freerouting left R14-2 unconnected in
# build 5 (and routed nothing at all for the net): the only F corridor north
# from R14-2 runs west of the stack, between the SW1 silk line (x 6.75) and
# the stack pads (x>=7.52) - a 0.2 mm track at x 7.05 clears the silk by
# 0.20 and the pads by 0.37. Route: R14-2 (7.8,15.49) west to (7.05,15.49),
# north to (7.05,7.5), east to U1-3 (10,7.5). (R13 has no VBAT_EN pad:
# R13-1 is VDD at (7.8,12.51), R13-2 is VBAT_ADC at (7.8,11.49) - the net
# has only R14-2 and U1-3.) All checks skip VBAT_EN's own pads.
def check_track_net(netname, x1, y1, x2, y2, cl=0.15):
    t = pcbnew.PCB_TRACK(b)
    t.SetStart(pcbnew.VECTOR2I(mm(design.OX + x1), mm(design.OY + y1)))
    t.SetEnd(pcbnew.VECTOR2I(mm(design.OX + x2), mm(design.OY + y2)))
    t.SetWidth(mm(0.2)); t.SetLayer(pcbnew.F_Cu)
    sh = t.GetEffectiveShape()
    for fp in b.GetFootprints():
        for p in fp.Pads():
            if p.GetNetname() == netname or not p.IsOnLayer(pcbnew.F_Cu):
                continue
            if p.GetEffectiveShape(pcbnew.F_Cu).Collide(sh, mm(cl)):
                raise AssertionError(f'preroute {netname} track ({x1},{y1})->({x2},{y2}) too close to {fp.GetReference()} pad {p.GetNumber()} {p.GetNetname()}')
def add_track_net(net, p1, p2):
    t = pcbnew.PCB_TRACK(b)
    t.SetStart(p1); t.SetEnd(p2)
    t.SetWidth(mm(0.2)); t.SetNet(net); t.SetLayer(pcbnew.F_Cu)
    b.Add(t)
vbaten = b.FindNet('/VBAT_EN')
r14_2 = pad('R14', '2'); u1_3 = pad('U1', '3')
_rx, _ry = pcbnew.ToMM(r14_2.GetPosition().x) - design.OX, pcbnew.ToMM(r14_2.GetPosition().y) - design.OY
assert abs(_rx - 7.8) < 0.05 and abs(_ry - 15.49) < 0.05, f'R14 pad 2 moved: ({_rx},{_ry})'
for _seg in ((7.8, 15.49, 7.05, 15.49), (7.05, 15.49, 7.05, 7.5), (7.05, 7.5, 10.0, 7.5)):
    check_track_net('/VBAT_EN', *_seg)
add_track_net(vbaten, r14_2.GetPosition(), pcbnew.VECTOR2I(mm(design.OX + 7.05), mm(design.OY + 15.49)))
add_track_net(vbaten, pcbnew.VECTOR2I(mm(design.OX + 7.05), mm(design.OY + 15.49)),
              pcbnew.VECTOR2I(mm(design.OX + 7.05), mm(design.OY + 7.5)))
add_track_net(vbaten, pcbnew.VECTOR2I(mm(design.OX + 7.05), mm(design.OY + 7.5)), u1_3.GetPosition())
print('preroute: VBAT_EN added: R14-2 -> x 7.05 -> U1-3')

r9_2 = pad('R9', '2')
rx, ry = pcbnew.ToMM(r9_2.GetPosition().x) - design.OX, pcbnew.ToMM(r9_2.GetPosition().y) - design.OY
assert abs(rx - 33.5) < 0.05 and abs(ry - 12.0) < 0.05, f'R9 pad 2 moved: ({rx},{ry})'

check_via(33.8, 10.5)
check_track(rx, ry, 33.8, 10.5)
add_gnd_via(33.8, 10.5)
add_track(r9_2.GetPosition(), pcbnew.VECTOR2I(mm(design.OX + 33.8), mm(design.OY + 10.5)))
print('preroute: R9 GND fanout added: via at (33.8, 10.5)')

pcbnew.SaveBoard(path, b)
print('preroute saved')
