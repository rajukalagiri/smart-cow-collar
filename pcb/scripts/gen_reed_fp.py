# Generate kicad/cow_collar_v4.pretty/Reed_59170.kicad_mod from the Littelfuse datasheet.
# Source: Littelfuse 59170 Sub-miniature Overmolded Reed Switch datasheet, Rev 05/11/20,
# "Dimensions" + "Soldering Footprint" drawings (p.1). Datasheet copy: /tmp/59170.pdf
# (fetched 29 Nov 2026 for this build; not stored in the pack - see README).
#
# Geometry read off the drawings:
#   Gull Wing: body 11.43 x 2.29 x 2.29 mm; overall length with feet 16.25 mm;
#   lead dia 0.43 mm; foot flat 1.52 mm long at each end.
#   Soldering Footprint: two pads 2.03 mm (along the device long axis) x 1.14 mm
#   (across), 16.88 mm outer-edge to outer-edge -> pad centres 14.85 mm apart
#   (centres at +/-7.425 mm from the footprint centre).
#   Check: pads span x 6.41..8.44 each side, covering the 1.52 mm foot flats
#   (feet run ~6.6..8.13 from centre) with margin, and extend 0.315 mm past
#   each foot tip (16.25 overall) - consistent.
# Footprint long axis = local X; place with rot 90 for a vertical reed.
#
# STATUS: derived from the datasheet drawing, NOT verified against a physical
# part. Before ordering: lay a real 59170-1-S-00-D on a 1:1 print and check the
# feet land on the pads.
import os, uuid

OUT = os.path.join(os.path.dirname(__file__), '..', 'kicad', 'cow_collar_v4.pretty')
os.makedirs(OUT, exist_ok=True)

def U():
    return str(uuid.uuid4())

def pad(num, x, y, w, h):
    return ('\t(pad "%s" smd rect\n'
            '\t\t(at %.3f %.3f)\n'
            '\t\t(size %.2f %.2f)\n'
            '\t\t(layers "F.Cu" "F.Paste" "F.Mask")\n'
            '\t\t(uuid "%s")\n'
            '\t)\n' % (num, x, y, w, h, U()))

def line(x1, y1, x2, y2, layer, w):
    return ('\t(fp_line\n\t\t(start %.2f %.2f)\n\t\t(end %.2f %.2f)\n'
            '\t\t(stroke (width %.2f) (type solid))\n\t\t(layer "%s")\n\t\t(uuid "%s")\n\t)\n'
            % (x1, y1, x2, y2, w, layer, U()))

def rect(x1, y1, x2, y2, layer, w):
    return (line(x1, y1, x2, y1, layer, w) + line(x2, y1, x2, y2, layer, w)
            + line(x2, y2, x1, y2, layer, w) + line(x1, y2, x1, y1, layer, w))

def prop(name, value, x, y, layer, hide=False):
    h = '\n\t\t(hide yes)' if hide else ''
    return ('\t(property "%s" "%s"\n\t\t(at %.2f %.2f 0)\n\t\t(layer "%s")%s\n'
            '\t\t(uuid "%s")\n\t\t(effects (font (size 1 1) (thickness 0.15)))\n\t)\n'
            % (name, value, x, y, layer, h, U()))

pads = pad('1', -7.425, 0, 2.03, 1.14) + pad('2', 7.425, 0, 2.03, 1.14)
# silk: body outline (11.43 x 2.29) drawn 0.2 mm proud, clear of the pads (pads start x 6.41)
silk = rect(-5.72, -1.35, 5.72, 1.35, 'F.SilkS', 0.12)
# pin-1 marker: small tick on silk left of pad 1 (pad edge x -8.44)
silk += line(-8.9, -0.8, -8.9, 0.8, 'F.SilkS', 0.12)

fp = ('(footprint "Reed_59170"\n'
      '\t(version 20241229)\n'
      '\t(generator "cow_collar_v4_gen")\n'
      '\t(generator_version "1.0")\n'
      '\t(layer "F.Cu")\n'
      '\t(descr "Littelfuse 59170 sub-miniature overmolded reed switch, gull-wing SMD, 11.43x2.29mm body. Footprint per datasheet soldering footprint (pads 2.03x1.14, 16.88 outer span) - VERIFY 1:1 against a physical part before ordering.")\n'
      '\t(tags "59170 reed switch Littelfuse")\n'
      + prop('Reference', 'REF**', 0, -3.0, 'F.SilkS')
      + prop('Value', 'REED', 0, 3.0, 'F.Fab')
      + prop('Datasheet', 'Littelfuse 59170 datasheet Rev 05/11/20', 0, 0, 'F.Fab', hide=True)
      + prop('Description', '', 0, 0, 'F.Fab', hide=True)
      + '\t(attr smd)\n'
      + silk
      + rect(-8.94, -1.65, 8.94, 1.65, 'F.CrtYd', 0.05)
      + rect(-5.715, -1.145, 5.715, 1.145, 'F.Fab', 0.1)
      + pads
      + ')\n')

path = os.path.join(OUT, 'Reed_59170.kicad_mod')
open(path, 'w').write(fp)
print('wrote', path, 'pads:', 2)
