import pcbnew, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import design
PROJ='cow_collar_v4'
KD=os.path.abspath(os.path.join(os.path.dirname(__file__),'..','kicad'))
path=f'{KD}/{PROJ}.kicad_pcb'
b=pcbnew.LoadBoard(path)
mm=pcbnew.FromMM
for z in list(b.Zones()):
    if not z.GetIsRuleArea(): b.Remove(z)
gnd=b.FindNet('/GND')
# GND pour outline with a notch at the top centre for the antenna keep-out
# (ANT_KEEPOUT x 12.5..29.5, y 0..4.5): the pour goes around it.
kx1,ky1,kx2,ky2=design.ANT_KEEPOUT
W,H=design.BOARD_W,design.BOARD_H
outline=[(0,0),(kx1,0),(kx1,ky2),(kx2,ky2),(kx2,0),(W,0),(W,H),(0,H)]
for layer in (pcbnew.F_Cu,pcbnew.B_Cu):
    z=pcbnew.ZONE(b); z.SetLayer(layer); z.SetNet(gnd)
    ol=z.Outline(); ol.NewOutline()
    for x,y in outline:
        ol.Append(mm(design.OX+x),mm(design.OY+y))
    z.SetLocalClearance(mm(0.25)); z.SetMinThickness(mm(0.2))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL); z.SetThermalReliefGap(mm(0.3)); z.SetThermalReliefSpokeWidth(mm(0.3))
    z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    z.SetZoneName('GND_'+('F' if layer==pcbnew.F_Cu else 'B'))
    b.Add(z)
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
pcbnew.SaveBoard(path,b)
print('zones saved')
