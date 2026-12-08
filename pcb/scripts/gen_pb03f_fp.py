# Generate kicad/cow_collar_v4.pretty/PB-03F.kicad_mod from the Ai-Thinker datasheet.
# Source: Ai-Thinker PB-03F Specification V1.0.0 (2021-11-23), Figure 4 (module size diagram)
# and Figure 5 / Table 6 (pin definition). Datasheet copy: ../research/PB-03F-datasheet.pdf
#
# Geometry read off Figure 4 (rendered at 400 dpi, research/pb03f_p8-08.png):
#   module outline 24.00 x 16.00 mm (+/-0.2); castellated pads, pitch 2.00 (+/-0.1),
#   pad width 1.00 (+/-0.1), castellation hole dia 0.60 (+/-0.1), pad depth 0.50 (+/-0.1).
#   First side-pad centre 8.50 (+/-0.1) from the antenna end; first bottom-pad centre
#   3.00 (+/-0.1) from the left edge.
# Pin order read off Figure 5 (back view) + Table 6, mirrored to front view:
#   front view, antenna end at top: left edge top->bottom pins 1..8 (P15,P11,P31,P7,P32,P33,P14,VDD),
#   bottom edge left->right pins 9..14 (P16,P17,P18,P0,P34,NC),
#   right edge top->bottom pins 22..15 (P9/TXD,P10/RXD,P24,P23,P20,P3,P2,GND).
#   Perimeter numbering 1..22 is sequential, which corroborates the mirroring.
# Motherboard pads: 1.0 mm wide (along the edge) x 2.0 mm long, centred on the module edge
# (1.0 mm under the module, 1.0 mm out for the solder fillet). The 2.0 mm length and the
# 1.0 mm outward extension are DESIGN CHOICES (the datasheet gives only the 0.50 pad depth
# on the module itself), not datasheet values.
#
# STATUS: UNVERIFIED against a physical module. Before ordering: lay a real PB-03F on a
# 1:1 print of this footprint and check pin 9 (P16) is at the bottom-edge end nearest VDD
# (pin 8), and that all 22 castellations land on pads. See ../research/FOOTPRINT_NOTES.md.
import os, uuid

OUT = os.path.join(os.path.dirname(__file__), '..', 'kicad', 'cow_collar_v4.pretty')
os.makedirs(OUT, exist_ok=True)

def U():
    return str(uuid.uuid4())

def pad(num, x, y, w, h):
    return ('\t(pad "%s" smd rect\n'
            '\t\t(at %.2f %.2f)\n'
            '\t\t(size %.2f %.2f)\n'
            '\t\t(layers "F.Cu" "F.Paste" "F.Mask")\n'
            '\t\t(uuid "%s")\n'
            '\t)\n' % (num, x, y, w, h, U()))

# side-pad centres: 8.50 from the antenna end (y=-12), pitch 2.00
side_y = [-12 + 8.5 + 2.0 * i for i in range(8)]   # -3.5 .. 10.5
# bottom-pad centres: 3.00 from the left edge (x=-8), pitch 2.00
bot_x = [-8 + 3.0 + 2.0 * i for i in range(6)]     # -5 .. 5

pads = ''
for i, y in enumerate(side_y):
    pads += pad(str(i + 1), -8, y, 2.0, 1.0)          # left edge, pins 1..8 top->bottom
for i, y in enumerate(side_y):
    pads += pad(str(22 - i), 8, y, 2.0, 1.0)          # right edge, pins 22..15 top->bottom
for i, x in enumerate(bot_x):
    pads += pad(str(9 + i), x, 12, 1.0, 2.0)          # bottom edge, pins 9..14 left->right

def line(x1, y1, x2, y2, layer, w):
    return ('\t(fp_line\n\t\t(start %.2f %.2f)\n\t\t(end %.2f %.2f)\n'
            '\t\t(stroke (width %.2f) (type solid))\n\t\t(layer "%s")\n\t\t(uuid "%s")\n\t)\n'
            % (x1, y1, x2, y2, w, layer, U()))

def rect(x1, y1, x2, y2, layer, w):
    return (line(x1, y1, x2, y1, layer, w) + line(x2, y1, x2, y2, layer, w)
            + line(x2, y2, x1, y2, layer, w) + line(x1, y2, x1, y1, layer, w))

# silk corner marks just outside the body (+0.6 mm), 1.0 mm legs (kept clear of the pads)
silk = ''
for sx, sy in [(-1, -1), (1, -1), (-1, 1), (1, 1)]:
    cx, cy = sx * 8.6, sy * 12.6
    silk += line(cx, cy - sy * 1.0, cx, cy, 'F.SilkS', 0.12)
    silk += line(cx - sx * 1.0, cy, cx, cy, 'F.SilkS', 0.12)
# pin-1 marker: small filled triangle on silk left of pin 1, clear of the pad (pad edge x=-9)
tri = ('\t(fp_poly\n\t\t(pts (xy -10.8 -4.6) (xy -10.8 -2.4) (xy -10.1 -3.5) (xy -10.8 -4.6))\n'
       '\t\t(stroke (width 0.12) (type solid))\n\t\t(fill yes)\n\t\t(layer "F.SilkS")\n\t\t(uuid "%s")\n\t)\n' % U())

def prop(name, value, x, y, layer, hide=False):
    h = '\n\t\t(hide yes)' if hide else ''
    return ('\t(property "%s" "%s"\n\t\t(at %.2f %.2f 0)\n\t\t(layer "%s")%s\n'
            '\t\t(uuid "%s")\n\t\t(effects (font (size 1 1) (thickness 0.15)))\n\t)\n'
            % (name, value, x, y, layer, h, U()))

fp = ('(footprint "PB-03F"\n'
      '\t(version 20241229)\n'
      '\t(generator "cow_collar_v4_gen")\n'
      '\t(generator_version "1.0")\n'
      '\t(layer "F.Cu")\n'
      '\t(descr "Ai-Thinker PB-03F BLE module 24x16mm SMD-22. Footprint derived from datasheet Fig.4, UNVERIFIED against physical module - verify before ordering.")\n'
      '\t(tags "PB-03F Ai-Thinker PHY6252 BLE")\n'
      + prop('Reference', 'REF**', 0, -13.5, 'F.SilkS')
      + prop('Value', 'PB-03F', 0, 13.5, 'F.Fab')
      + prop('Datasheet', 'https://docs.aithinker.com (PB-03F Specification V1.0.0, 2021-11-23)', 0, 0, 'F.Fab', hide=True)
      + prop('Description', '', 0, 0, 'F.Fab', hide=True)
      + '\t(attr smd)\n'
      + silk + tri
      + rect(-8.25, -12.25, 8.25, 12.25, 'F.CrtYd', 0.05)
      + rect(-8, -12, 8, 12, 'F.Fab', 0.1)
      + pads
      + ')\n')

path = os.path.join(OUT, 'PB-03F.kicad_mod')
open(path, 'w').write(fp)
print('wrote', path, 'pads:', 22)
