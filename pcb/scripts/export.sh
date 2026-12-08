set -e
cd "$(dirname "$0")/../kicad"
export KICAD9_3DMODEL_DIR=/usr/share/kicad/3dmodels
M=../mfg; I=../images
mkdir -p $M/gerbers $I
kicad-cli pcb export gerbers -o $M/gerbers/ --layers F.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts --no-x2 --subtract-soldermask cow_collar_v4.kicad_pcb >/dev/null
# v4.4 H4: PCB finish ENIG (1 U"). kicad-cli writes "Finish": "None" into the
# Gerber job file (there is no finish setting in the board setup); the job
# file is our fabrication instruction, so set it here and verify it below.
python3 -c "
import json
p = '$M/gerbers/cow_collar_v4-job.gbrjob'
j = json.load(open(p))
assert j['GeneralSpecs'].get('Finish') == 'None', j['GeneralSpecs'].get('Finish')
j['GeneralSpecs']['Finish'] = 'ENIG'
json.dump(j, open(p, 'w'), indent=2)
print('job file Finish set to ENIG')
"
grep -q '"Finish": "ENIG"' $M/gerbers/cow_collar_v4-job.gbrjob
cat > $M/JOB_NOTE_JLCPCB.txt <<'EOF'
Smart Cow Collar v4.4 - JLCPCB job note (paste into the order notes)
-------------------------------------------------------------------
PCB FINISH: ENIG (1 U") - NOT HASL. The 2x2 mm LGA-12 (U2 LIS2DW12) and
the PB-03F castellations need a flat finish.
Board: 36 x 30 mm, 2-layer, 1.0 mm FR-4, green solder mask, white silk.
Assembly: JLCPCB Standard PCBA, TOP side only, lead-free.
BOM/CPL: BOM_JLCPCB.csv + CPL_JLCPCB.csv in this pack = CHEAPEST variant
(C8, Q3, R15 fitted; U6/Q1/R1/C6/R8 DNP; LINK1 hand-fit, NOT in the JLC BOM).
For the SAFER variant, populate the DNP footprints U6 (TPS3839), Q1 (AO3401A),
R1 (100k), C6, R8 and leave LINK1 DNP (never fit both LINK1 and Q1).
Check in the JLC preview before ordering: U2 (LGA-12) pin-1 rotation, Q2/Q3
(SOT-23) orientation, D1 cathode = pad 1, PB-03F antenna end up, overhanging
the board edge by 5 mm. U1/U2 footprints are UNVERIFIED vs physical parts -
print the 1:1 footprint check (T1) before ordering 100/200.
Stock note: TPS3839 (C96333, Safer only) was 370 units on LCSC 30 Nov 2026 -
re-check JLCPCB assembly stock at order time before committing to 200x Safer.
LIS2DW12 (C189624): MSL 3, X-ray inspection required.
Nothing in this pack has been ordered or paid. Do NOT order without Raju's OK.
EOF
echo 'job note written'
kicad-cli pcb export drill -o $M/gerbers/ --format excellon --excellon-units mm --excellon-separate-th --generate-map --map-format gerberx2 cow_collar_v4.kicad_pcb >/dev/null
kicad-cli pcb export pos -o $M/pos_raw.csv --format csv --units mm --side both --exclude-dnp cow_collar_v4.kicad_pcb >/dev/null
# v4.4: pos_all.csv keeps the DNP footprints too (Safer variant populates U6/Q1/
# R1/C6/R8) so jlc_files.py can build the Safer CPL from real positions.
kicad-cli pcb export pos -o $M/pos_all.csv --format csv --units mm --side both cow_collar_v4.kicad_pcb >/dev/null
kicad-cli sch export bom -o $M/bom_raw.csv --fields 'Reference,Value,Footprint,LCSC,MPN,${QUANTITY},${DNP}' --labels 'Reference,Value,Footprint,LCSC,MPN,Qty,DNP' --group-by 'Value,Footprint,LCSC' cow_collar_v4.kicad_sch >/dev/null
kicad-cli sch export pdf -o $M/cow_collar_v4_schematic.pdf cow_collar_v4.kicad_sch >/dev/null
kicad-cli sch erc -o $M/ERC_report.txt cow_collar_v4.kicad_sch >/dev/null
kicad-cli pcb drc -o $M/DRC_report.txt --schematic-parity cow_collar_v4.kicad_pcb >/dev/null
kicad-cli pcb export step -o $M/cow_collar_v4_pcb.step --force cow_collar_v4.kicad_pcb >/dev/null 2>&1 || true
kicad-cli pcb export glb -o $M/cow_collar_v4_pcb.glb cow_collar_v4.kicad_pcb >/dev/null 2>&1 || true
# 2D plots (top/bottom PDF + PNG via pdftoppm) and 3D renders (render_3d.py)
kicad-cli pcb export pdf -o $I/pcb_2d_top.pdf --layers F.Cu,F.SilkS,F.Mask,Edge.Cuts --subtract-soldermask cow_collar_v4.kicad_pcb >/dev/null
kicad-cli pcb export pdf -o $I/pcb_2d_bottom.pdf --layers B.Cu,B.SilkS,B.Mask,Edge.Cuts --subtract-soldermask --mirror cow_collar_v4.kicad_pcb >/dev/null
pdftoppm -png -r 200 $I/pcb_2d_top.pdf $I/pcb_2d_top >/dev/null 2>&1; mv $I/pcb_2d_top-1.png $I/pcb_2d_top.png
pdftoppm -png -r 200 $I/pcb_2d_bottom.pdf $I/pcb_2d_bottom >/dev/null 2>&1; mv $I/pcb_2d_bottom-1.png $I/pcb_2d_bottom.png
python3 ../scripts/render_3d.py
python3 ../scripts/jlc_files.py
python3 ../scripts/bom_priced.py
(cd $M/gerbers && zip -q ../cow_collar_v4_JLCPCB_gerbers.zip *)
