"""Smart cow collar enclosure v4.4, CadQuery. Units mm. v4.4 CASE VERDICT: NOT
NEEDED - the case is the v4.3 case, UNCHANGED (see FIT_REPORT.md for the
v4.4 fit measurements over C8/Q3/R15). The STEP/STL files in this folder are
the v4.3 case files, copied unchanged; the lid text still reads
"SMART COLLAR v4.3" deliberately (changing it would be a style change, not a
fit change). Do NOT regenerate the case for v4.4 unless a fit failure demands
it. If a future revision does need a case change, OUT below already points
at THIS pack's cad folder (v4.3's cad.py pointed at v4.3-pcb/cad - a run of
the v4.4 copy with the old path would silently overwrite the v4.3 pack).
Pod origin: centre of base footprint, z=0 at base underside. Adapted from
v4.1 cad.py, but v4.3 is a NEW 2-part case (base + lid ONLY): NO hatch, NO
printed buckle, NO breakaway link, NO printed strap, NO counterweight, NO
tag, NO piezo disc seat, NO NFC recess. The strap is bought webbing + a POM
side-release buckle (the buckle doubles as the breakaway link) - the case
only provides two strap bars for the webbing to thread through.
Fits: 36x30 board + 5 mm PB-03F overhang, ER14505 cell in its own bay.
Board coords: KiCad 3D, x right, y up = antenna side. Pod = board coords
shifted by BOARD_C (board centre in pod coords) with y FLIPPED:
  pod_x = design_x - 18, pod_y = 22 - design_y   (board 36x30, centre (18,15))
J1 design (2.2,7.2)/(2.2,11.4) -> pod (-15.8,14.8)/(-15.8,10.6);
D1 LED design (33.5,21.5) -> pod (15.5,0.5);
PCB holes design (3,3),(33,3),(3,27),(33,27) -> pod (-15,19),(15,19),(-15,-5),(15,-5).
Outer 58x68 (not 54): the 54-wide cell bay needs 2 mm end walls.
Lid screws are M2 self-tappers (brief S6.4: 4x M2, no extra screws).
Material: UV-stable ASA FDM, 30% infill. IP67 untested."""
import cadquery as cq, os, json, math
OUT=os.path.expanduser('~/workspace/goals/koratla-100-cow-dairy-farm-planning/files/koratla-smart-cow-collar/v4.4-pcb/cad')
os.makedirs(OUT, exist_ok=True)
# --- pod / cavity dims (fit arithmetic in FIT_REPORT.md) ---
OW, OH, OR = 58.0, 68.0, 9.0      # outer footprint (v4.1: 60x68)
BOARD_C = (0.0, 7.0)              # board centre in pod coords
CW, CH, CR = 39.0, 38.0, 3.0     # board cavity, centre (0, 9.5)
CAV_C = (0.0, 9.5)
CELL_L, CELL_D = 50.5, 14.5       # ER14505 wired cell
BAY_W, BAY_D = 54.0, 16.5         # cell bay, centre (0, -21.75)
BAY_C = (0.0, -21.75)
DIV_T = 4.0                       # divider wall board cavity / cell bay (cavity S -9.5, bay N -13.5)
FLOOR = 3.0; BASE_H = 20.0; LID_T = 3.0
PCB_Z = 9.5                       # board bottom
CELL_TOP = FLOOR + CELL_D         # 17.5
J1_POD = (-15.8, 12.7)            # J1 centre (pads at (-15.8,14.8) / (-15.8,10.6))
LED_WIN = (15.5, 0.5)             # D1 red LED
VENT = (0.0, -6.5)                # vent, over the cavity (see note in FIT_REPORT)
SCREWS = [(24.0, 30.0), (-24.0, 30.0), (24.0, -31.5), (-24.0, -31.5)]  # M2 self-tap
PCB_HOLES = [(-15.0, 19.0), (15.0, 19.0), (-15.0, -5.0), (15.0, -5.0)]
STRAP_X = 23.5                    # strap bars at x +/-23.5 (bought 38 mm webbing)
def rrect(w, h, r, t, z0=0, c=(0, 0)):
    return (cq.Workplane('XY').workplane(offset=z0).center(*c)
            .rect(w, h).extrude(t).edges('|Z').fillet(r))
def rrect_cut(s, w, h, r, t, z0, c=(0, 0)):
    return s.cut(rrect(w, h, r, t, z0, c))
# ---------------- base ----------------
base = rrect(OW, OH, OR, BASE_H)
base = rrect_cut(base, CW, CH, CR, BASE_H, FLOOR, CAV_C)          # board cavity
base = rrect_cut(base, BAY_W, BAY_D, 2.0, BASE_H, FLOOR, BAY_C)   # cell bay
# wire channel through the divider wall (west of J1): cell bay -> cavity,
# under the board. 4 wide (x) x 4 through the wall (y -13.5..-9.5) x 3 high
# (z 3..6). Wires route north under the board to J1, around the (-15,-5)
# standoff in assembly (flexible leads, 6.5 mm under-board gap).
base = base.cut(cq.Workplane('XY').box(4.0, 4.0, 3.0).translate((J1_POD[0], -11.5, FLOOR + 1.5)))
# gasket groove on rim, 1.6 wide x 0.8 deep, centreline 2.4 outside board cavity
# (v4.1: 1.7 deep for a 2.0 gasket; v4.3: 0.8 deep for the 1.0 mm gasket)
g_out = rrect(CW+2*3.2, CH+2*3.2, CR+3.2, 0.8, BASE_H-0.8, CAV_C)
g_in = rrect(CW+2*1.6, CH+2*1.6, CR+1.6, 0.8, BASE_H-0.8, CAV_C)
base = base.cut(g_out.cut(g_in))
# lid screw pilot holes (M2 self-tap, 1.6 pilot, 10 deep)
for x, y in SCREWS:
    base = base.cut(cq.Workplane('XY').workplane(offset=BASE_H-10).center(x, y).circle(0.8).extrude(10))
# PCB standoffs with M2 pilot
for x, y in PCB_HOLES:
    base = base.union(cq.Workplane('XY').workplane(offset=FLOOR).center(x, y).circle(2.6).extrude(PCB_Z-FLOOR))
    base = base.cut(cq.Workplane('XY').workplane(offset=PCB_Z-5).center(x, y).circle(0.8).extrude(5))
# strap bars under the base (2 bridges + 1 bar each side, tunnel 4.5 high,
# for bought 38 mm webbing; bar runs along Y, across the strap's width)
for sx in (-1, 1):
    xc = sx*STRAP_X
    for sy in (-1, 1):
        base = base.union(cq.Workplane('XY').workplane(offset=-4.5).center(xc, sy*30.0).rect(7, 3.5).extrude(4.5))
    bar = cq.Workplane('XY').workplane(offset=-7.0).center(xc, 0).rect(7, 64).extrude(2.5).edges('|X').fillet(1.0)
    base = base.union(bar)
# ---------------- lid ----------------
lid = rrect(OW, OH, OR, LID_T, BASE_H)
# inner plug rim dipping 1.5 mm into the cavity (centres the lid, compresses gasket)
lid = lid.union(rrect(CW-0.6, CH-0.6, CR-0.3, 1.5, BASE_H-1.5, CAV_C)).cut(rrect(CW-3.6, CH-3.6, CR-1.5, 1.5, BASE_H-1.5, CAV_C))
for x, y in SCREWS:
    lid = lid.cut(cq.Workplane('XY').workplane(offset=BASE_H).center(x, y).circle(1.1).extrude(LID_T))
    lid = lid.cut(cq.Workplane('XY').workplane(offset=BASE_H+LID_T-1.6).center(x, y).circle(2.1).extrude(1.6))
lx, ly = LED_WIN
lid = lid.cut(cq.Workplane('XY').workplane(offset=BASE_H).center(lx, ly).slot2D(5, 3, 0).extrude(LID_T))
vx, vy = VENT
lid = lid.cut(cq.Workplane('XY').workplane(offset=BASE_H).center(vx, vy).circle(1.0).extrude(LID_T))       # vent hole
lid = lid.cut(cq.Workplane('XY').workplane(offset=BASE_H+LID_T-0.4).center(vx, vy).circle(4.0).extrude(0.4))  # vent membrane seat
try:
    txt = cq.Workplane('XY').workplane(offset=BASE_H+LID_T-0.4).center(0, -4).text('SMART COLLAR v4.3', 3.2, 0.4, kind='bold', halign='center', valign='center')
    lid = lid.cut(txt)
except Exception as e:
    print('text skipped', e)
# LED light-pipe insert (clear PC) - optical insert, NOT a third structural part
lens = cq.Workplane('XY').workplane(offset=BASE_H-1.2).center(lx, ly).slot2D(4.8, 2.8, 0).extrude(LID_T+1.2-0.1)
# ---------------- gasket (1 mm silicone or printed TPU) ----------------
gasket = rrect(CW+2*3.2, CH+2*3.2, CR+3.2, 1.0, BASE_H-0.8, CAV_C).cut(rrect(CW+2*1.6, CH+2*1.6, CR+1.6, 1.0, BASE_H-0.8, CAV_C))
# ---------------- export ----------------
pod_parts = {'base': base, 'lid': lid, 'gasket': gasket, 'led_lens': lens}
for n, s in pod_parts.items():
    cq.exporters.export(s, f'{OUT}/{n}.step')
    cq.exporters.export(s, f'{OUT}/{n}.stl', tolerance=0.02, angularTolerance=0.1)
asm = cq.Assembly(name='cow_collar_pod_v43')
cols = {'base': (0.95, 0.55, 0.1), 'lid': (0.95, 0.55, 0.1),
        'gasket': (0.1, 0.1, 0.1), 'led_lens': (0.9, 0.9, 0.95)}
for n, s in pod_parts.items():
    asm.add(s, name=n, color=cq.Color(*cols[n]))
asm.save(f'{OUT}/pod_assembly.step')
# wire route: cell west end -> divider channel -> J1 (waypoints, mm)
_WP = [(-BAY_W/2+1.75, BAY_C[1]), (J1_POD[0], -11.5), (J1_POD[0], J1_POD[1])]
_CELL_WIRE = round(sum(math.hypot(_WP[i+1][0]-_WP[i][0], _WP[i+1][1]-_WP[i][1]) for i in range(len(_WP)-1)) + (PCB_Z-FLOOR), 1)
# module tip: U1 courtyard north edge design y -5.6 -> pod y 27.6
_MOD_TIP = 22.0 - (-5.6)
fit = {
  'module_tip_pod_y': _MOD_TIP, 'cavity_north_y': CAV_C[1]+CH/2,
  'overhang_clearance': (CAV_C[1]+CH/2)-_MOD_TIP,
  'board_clear_W_E': (CW-36.0)/2, 'board_clear_S': (BOARD_C[1]-15.0)-(CAV_C[1]-CH/2),
  'board_clear_N': (CAV_C[1]+CH/2)-(BOARD_C[1]+15.0),
  'cell_bay': [BAY_W, BAY_D], 'cell_end_clear': (BAY_W-CELL_L)/2,
  'cell_radial_clear': (BAY_D-CELL_D)/2,
  'lid_to_cell_top': BASE_H-CELL_TOP,
  'lid_to_board_top': BASE_H-(PCB_Z+1.6),
  'cell_to_J1_wire_mm': _CELL_WIRE, 'outer': [OW, OH], 'base_h': BASE_H,
  'gasket_thick': 1.0, 'gasket_groove_depth': 0.8,
  'led_win': list(LED_WIN), 'vent': list(VENT), 'lid_screws': SCREWS,
  'pcb_holes_pod': PCB_HOLES, 'j1_pod': list(J1_POD),
}
json.dump(fit, open(f'{OUT}/fit.json', 'w'), indent=1)
print('FIT', json.dumps(fit))
print('vol cm3', {n: round(s.val().Volume()/1000, 2) for n, s in pod_parts.items()})
# mass estimate: ASA 1.07 g/cm3; 30% infill + shells/perimeters ~= 45% of solid
print('mass g @30pct infill (est, 0.45x solid):',
      {n: round(s.val().Volume()/1000*1.07*0.45, 1) for n, s in pod_parts.items()})
