# U2 GND pad 3 fanout: pad 3 cannot reach the GND pour by thermal relief alone
# (0.5 mm pitch neighbours block the zone), so add an explicit 0.2 mm track west
# to a 0.6/0.3 mm GND via at board (19.5, 25.25). Track at y=25.25 clears pads 2/4
# (0.375x0.35 mm pads, 0.5 mm pitch) by 0.225 mm each side.
import pcbnew, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import design
KD = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', 'kicad'))
path = f'{KD}/cow_collar_v4.kicad_pcb'
b = pcbnew.LoadBoard(path)
mm = pcbnew.FromMM
V = lambda x, y: pcbnew.VECTOR2I(mm(design.OX + x), mm(design.OY + y))
gnd = b.FindNet('/GND')
pad3 = None
for fp in b.GetFootprints():
    if fp.GetReference() == 'U2':
        for p in fp.Pads():
            if p.GetNumber() == '3':
                pad3 = p
assert pad3 is not None
vx, vy = 19.5, 25.25
v = pcbnew.PCB_VIA(b)
v.SetPosition(V(vx, vy))
v.SetWidth(pcbnew.F_Cu, mm(0.6))
v.SetDrill(mm(0.3))
v.SetNet(gnd)
b.Add(v)
t = pcbnew.PCB_TRACK(b)
t.SetStart(pad3.GetPosition())
t.SetEnd(V(vx, vy))
t.SetWidth(mm(0.2))
t.SetNet(gnd)
t.SetLayer(pcbnew.F_Cu)
b.Add(t)
pcbnew.SaveBoard(path, b)
print('U2 pad3 fanout added: via at', vx, vy)
