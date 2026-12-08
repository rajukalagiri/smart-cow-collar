import pcbnew, os, sys, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import design
PROJ='cow_collar_v4'
KD=os.path.abspath(os.path.join(os.path.dirname(__file__),'..','kicad'))
FPD='/usr/share/kicad/footprints'
ids=json.load(open(f'{KD}/uuids.json'))
from sexp import parse, find
_nl=parse(open(f'{KD}/{PROJ}.net').read())
PADNET={}
for _n in find(find(_nl,'nets')[0],'net'):
    for _nd in find(_n,'node'): PADNET[(str(find(_nd,'ref')[0][1]),str(find(_nd,'pin')[0][1]))]=str(find(_n,'name')[0][1])
path=f'{KD}/{PROJ}.kicad_pcb'
if os.path.exists(path): os.remove(path)
b=pcbnew.NewBoard(path)
mm=pcbnew.FromMM
V=lambda x,y: pcbnew.VECTOR2I(mm(design.OX+x),mm(design.OY+y))
ds=b.GetDesignSettings()
ds.SetCopperLayerCount(2); ds.SetBoardThickness(mm(1.0))
# design rules: 0.2 mm tracks (0.3 mm power), 0.15 mm clearance, 0.6/0.3 mm vias
nc=b.GetAllNetClasses()['Default']
nc.SetTrackWidth(mm(0.2)); nc.SetClearance(mm(0.15))
nc.SetViaDiameter(mm(0.6)); nc.SetViaDrill(mm(0.3))
nets={}
def net(n):
    if n is None: return None
    if n not in nets:
        ni=pcbnew.NETINFO_ITEM(b,n); b.Add(ni); nets[n]=ni
    return nets[n]
def load_fp(lib, name):
    # project pretty dir first (PB-03F), then stock KiCad footprints
    for base in (os.path.join(KD,'cow_collar_v4.pretty'), f'{FPD}/{lib}.pretty'):
        p=os.path.join(base, name+'.kicad_mod') if base.endswith('.pretty') and not base.startswith(FPD) else f'{FPD}/{lib}.pretty/{name}.kicad_mod'
        if os.path.exists(p):
            f=pcbnew.FootprintLoad(os.path.dirname(p), name)
            assert f, (lib,name)
            return f
    raise AssertionError('footprint not found: %s:%s' % (lib,name))
for ref,lib_id,val,fp,lcsc,mpn,pinnets,(x,y,rot,side),dnp in design.parts:
    lib,name=fp.split(':')
    f=load_fp(lib,name)
    f.SetReference(ref); f.SetValue(val)
    f.SetFPIDAsString(fp)
    f.SetPath(pcbnew.KIID_PATH('/'+ids['refs'][ref]))
    f.SetSheetname('Root'); f.SetSheetfile(PROJ+'.kicad_sch')
    if lcsc:
        f.SetField('LCSC', lcsc); f.GetFieldByName('LCSC').SetVisible(False); f.GetFieldByName('LCSC').SetLayer(pcbnew.F_Fab)
    b.Add(f)
    f.SetPosition(V(x,y))
    if side=='B': f.Flip(f.GetPosition(), pcbnew.FLIP_DIRECTION_LEFT_RIGHT)
    f.SetOrientationDegrees(rot)
    if ref.startswith('TP') or ref=='J3':
        f.SetAttributes(f.GetAttributes() | pcbnew.FP_EXCLUDE_FROM_BOM | pcbnew.FP_EXCLUDE_FROM_POS_FILES)
    elif dnp:
        f.SetAttributes((f.GetAttributes() & ~pcbnew.FP_EXCLUDE_FROM_BOM) | pcbnew.FP_EXCLUDE_FROM_POS_FILES)
        f.SetDNP(True)
    else:
        # stock library footprints (e.g. SolderWire) may ship with exclude_from_bom set;
        # fitted parts must be in the BOM. J1 stays out of POS files (hand-fit).
        # LINK1 has no LCSC number (hand-fit 0R jumper) - it stays in BOM_full
        # only; jlc_files.py excludes no-LCSC parts from BOM_JLCPCB/CPL.
        a=f.GetAttributes() & ~pcbnew.FP_EXCLUDE_FROM_BOM
        if ref in ('J1',): a|=pcbnew.FP_EXCLUDE_FROM_POS_FILES
        f.SetAttributes(a)
    for p in f.Pads():
        num=p.GetNumber()
        if num=='' : continue
        n=PADNET.get((ref,num))
        if n: p.SetNet(net(n))
    if ref in ('U1','J3','J1','J2','U6'): f.Reference().SetLayer(pcbnew.F_Fab)
    if ref=='C1': f.Reference().SetPosition(V(11.0,23.0))  # default pos overlaps its own pads / title text
    # v4.4: C8 (14.5,21.5) - ref south-west at (11.0,24.5): clears C1's ref (11,23.0)
    # by 0.9, C3's ref (~14.66,24) by ~3, and all pads (C3 pads start x 13.25).
    if ref=='C8': f.Reference().SetPosition(V(11.0,24.5))
    # v4.4: Q3 (29.0,5.5) - ref east at (31.8,5.5): clears Q2's pads (y >= 7.25),
    # the H2 pad and LINK1 (nearest ref corner still >1 mm from the H2 pad edge).
    # (Dec 2 2026: Q3 moved +0.3 mm east from (28.7,5.5) for pad clearance;
    # the ref moved with it, offset (2.8, 0) unchanged.)
    if ref=='Q3': f.Reference().SetPosition(V(31.8,5.5))
    # v4.4: R15 (27.3,8.5) - ref west at (24.5,8.5): clears U1 right-edge pads
    # 20 (y ends 8.0) and 19 (y starts 9.0) by 0.2 each.
    if ref=='R15': f.Reference().SetPosition(V(24.5,8.5))
    # v4.3 west column (R13/C7/R14 at x=7.8, build 6): default refs sit on the next part's
    # pads (R14's ref landed on C7) and on U1's left pads (x>=9) - move them west.
    if ref=='R13': f.Reference().SetPosition(V(5.4,12.0))
    if ref=='C7': f.Reference().SetPosition(V(5.4,14.0))
    if ref=='R14': f.Reference().SetPosition(V(5.4,16.0))
    # v4.3 build 2: C2's default ref crossed the SW1 silk line and R4's pad 2
    # sits under C5's default ref - both moved explicitly (see STATUS).
    if ref=='C2': f.Reference().SetPosition(V(5.4,18.7))
    if ref=='C5': f.Reference().SetPosition(V(28.0,23.5))
    # v4.3 build 6: C6's default ref (31,18.84) sat under the TAMPER text
    # (build 5 DRC silk_overlap) - move it south, clear of D1/U6 pads.
    if ref=='C6': f.Reference().SetPosition(V(31.0,21.5))
    if ref=='TP3': f.Reference().SetPosition(V(12.5,28.0))
    # SW1's own ref overlapped the MAGNET text at (2.5,15.7) - move it north
    # of the reed (y 26.5, clear of TP row at y 28.5 and H3's keepout).
    if ref=='SW1': f.Reference().SetPosition(V(5.4,26.5))
    f.Reference().SetTextSize(pcbnew.VECTOR2I(mm(0.6),mm(0.6))); f.Reference().SetTextThickness(mm(0.1))
for i,(x,y) in enumerate(design.MOUNT_HOLES):
    f=pcbnew.FootprintLoad(f'{FPD}/MountingHole.pretty','MountingHole_2.2mm_M2')
    f.SetReference(f'H{i+1}'); f.SetPosition(V(x,y))
    f.SetAttributes(pcbnew.FP_BOARD_ONLY|pcbnew.FP_EXCLUDE_FROM_BOM|pcbnew.FP_EXCLUDE_FROM_POS_FILES)
    f.Reference().SetVisible(False)
    b.Add(f)
# outline: rounded rectangle r=2
W,H,r=design.BOARD_W,design.BOARD_H,2.0
def seg(a,c):
    s=pcbnew.PCB_SHAPE(b); s.SetShape(pcbnew.SHAPE_T_SEGMENT); s.SetStart(V(*a)); s.SetEnd(V(*c)); s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(mm(0.1)); b.Add(s)
def arc(c,st,mid,en):
    s=pcbnew.PCB_SHAPE(b); s.SetShape(pcbnew.SHAPE_T_ARC); s.SetArcGeometry(V(*st),V(*mid),V(*en)); s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(mm(0.1)); b.Add(s)
import math
k=r*(1-math.sqrt(0.5))
seg((r,0),(W-r,0)); seg((W,r),(W,H-r)); seg((W-r,H),(r,H)); seg((0,H-r),(0,r))
arc(None,(W-r,0),(W-k,k),(W,r)); arc(None,(W,H-r),(W-k,H-k),(W-r,H)); arc(None,(r,H),(k,H-k),(0,H-r)); arc(None,(0,r),(k,k),(r,0))
# antenna keep-out rule areas on BOTH copper layers (no tracks/vias/zone fill under the antenna).
# Pads are NOT excluded: the module's own first pad row sits just below this rect.
x1,y1,x2,y2=design.ANT_RULE
for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
    z=pcbnew.ZONE(b); z.SetIsRuleArea(True); z.SetLayer(layer)
    ol=z.Outline(); ol.NewOutline()
    for px,py in [(x1,y1),(x2,y1),(x2,y2),(x1,y2)]:
        ol.Append(mm(design.OX+px),mm(design.OY+py))
    z.SetZoneName('ANT_KEEPOUT_'+('F' if layer==pcbnew.F_Cu else 'B'))
    for m in ('SetDoNotAllowTracks','SetDoNotAllowVias'):
        if hasattr(z,m): getattr(z,m)(True)
    if hasattr(z,'SetDoNotAllowZoneFill'): z.SetDoNotAllowZoneFill(True)
    b.Add(z)
def text(t,x,y,layer,sz=0.9,mirror=False,rot=0):
    tx=pcbnew.PCB_TEXT(b); tx.SetText(t); tx.SetPosition(V(x,y)); tx.SetLayer(layer)
    tx.SetTextSize(pcbnew.VECTOR2I(mm(sz),mm(sz))); tx.SetTextThickness(mm(0.15)); tx.SetMirrored(mirror)
    tx.SetTextAngleDegrees(rot); b.Add(tx)
# Title at the bottom (27, 29.6), size 0.6: TP4's silk circle tops out at y 29.2,
# so the text (29.3..29.9) clears it by 0.1 mm.
text('COW COLLAR v4.4',27.0,29.6,pcbnew.F_SilkS,0.6)
text('ANT KEEPOUT',18.0,1.2,pcbnew.F_SilkS,0.6)
text('ER14505',7.0,1.5,pcbnew.F_SilkS,0.6)
text('TAMPER',29.0,19.0,pcbnew.F_SilkS,0.6)
# Power-cycle actuation mark: SW1 reed runs vertically along the left edge at
# (5.4, 15.7); the text runs alongside its centre - hold a magnet here.
text('MAGNET',2.5,15.7,pcbnew.F_SilkS,0.7,rot=90)
pcbnew.SaveBoard(path,b)
print('saved',path)
