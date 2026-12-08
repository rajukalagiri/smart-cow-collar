import csv, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import design
M=os.path.join(os.path.dirname(__file__),'..','mfg')
# v4.3: HAND is {J1} only. U1 (PB-03F) is JLC-assembled on Standard PCBA now
# (U1/U2 are "Standard Only" on JLCPCB — Economic is not orderable for this
# BOM; verification-report §7). LINK1 (0R, no LCSC number) is hand-fit and
# is excluded from BOM_JLCPCB/CPL by the no-LCSC rule below, like J5 was.
HAND={'J1'}   # ER14505 wired cell: hand-soldered, NOT JLC SMT
# v4.3 build 8: DNP is decided PER DESIGNATOR from design.py, NOT from the
# grouped bom_raw.csv DNP flag. kicad-cli groups Q1 (DNP) + Q2 (fitted) into
# one "Q1,Q2" row (same Value/Footprint/LCSC), so the group's DNP flag is
# ambiguous - trusting it would either drop Q2 from the JLC BOM or include
# Q1 in it. design.py is the authority.
DNP_SET = {p[0] for p in design.parts if p[8]}
SAFER_DNP = {'U6', 'Q1', 'R1', 'C6', 'R8'}  # DNP footprints populated only in Safer
rows=list(csv.DictReader(open(f'{M}/bom_raw.csv')))
def refs(s):
    out=[]
    for part in s.split(','):
        if '-' in part:
            a,b=part.split('-'); pre=''.join(c for c in a if c.isalpha());
            out+= [f'{pre}{i}' for i in range(int(a[len(pre):]),int(b[len(pre):])+1)]
        else: out.append(part)
    return out
jlc_refs=set()
with open(f'{M}/BOM_JLCPCB.csv','w',newline='') as f:
    w=csv.writer(f); w.writerow(['Comment','Designator','Footprint','LCSC Part #'])
    for r in rows:
        # JLC BOM = Cheapest variant, JLC-assembled only: drop hand-fit, DNP
        # (per-designator), and no-LCSC parts. A mixed group (Q1,Q2) keeps
        # only its fitted designators.
        rs=[x for x in refs(r['Reference']) if x not in HAND and x not in DNP_SET]
        if not rs or not r['LCSC']: continue
        jlc_refs.update(rs)
        w.writerow([r['Value'],','.join(rs),r['Footprint'].split(':')[1],r['LCSC']])
with open(f'{M}/CPL_JLCPCB.csv','w',newline='') as f:
    w=csv.writer(f); w.writerow(['Designator','Mid X','Mid Y','Layer','Rotation'])
    for r in csv.DictReader(open(f'{M}/pos_raw.csv')):
        # CPL lists only JLC-assembled parts: exclude hand-fit (HAND), DNP
        # (per-designator; --exclude-dnp in export.sh also drops them) and
        # no-LCSC parts (LINK1: hand-fit 0R jumper, in BOM_full only).
        if r['Ref'] in HAND or r['Ref'] not in jlc_refs: continue
        w.writerow([r['Ref'],f"{float(r['PosX']):.4f}mm",f"{float(r['PosY']):.4f}mm",'Top' if r['Side']=='top' else 'Bottom',f"{float(r['Rot']):.0f}"])
# v4.4: SAFER variant JLC files. Same rules as Cheapest, except the Safer-DNP
# footprints (U6, Q1, R1, C6, R8) are FITTED and LINK1 stays DNP. A mixed group
# (Q1,Q2 / C3-C6 / R8/R9/R13/R14) keeps all its Safer-fitted designators.
# Positions: gen_pcb.py marks DNP footprints FP_EXCLUDE_FROM_POS_FILES, so no
# kicad-cli pos export lists them - the five Safer-DNP positions below come
# straight from design.py (same page-coord convention as the CPL: X = 100+x,
# Y = -(100+y), rotation as placed).
safer_refs=set()
with open(f'{M}/BOM_JLCPCB_Safer.csv','w',newline='') as f:
    w=csv.writer(f); w.writerow(['Comment','Designator','Footprint','LCSC Part #'])
    for r in rows:
        rs=[x for x in refs(r['Reference']) if x not in HAND and (x not in DNP_SET or x in SAFER_DNP)]
        if not rs or not r['LCSC']: continue
        safer_refs.update(rs)
        w.writerow([r['Value'],','.join(rs),r['Footprint'].split(':')[1],r['LCSC']])
with open(f'{M}/CPL_JLCPCB_Safer.csv','w',newline='') as f:
    w=csv.writer(f); w.writerow(['Designator','Mid X','Mid Y','Layer','Rotation'])
    for r in csv.DictReader(open(f'{M}/pos_all.csv')):
        if r['Ref'] in HAND or r['Ref'] not in safer_refs: continue
        w.writerow([r['Ref'],f"{float(r['PosX']):.4f}mm",f"{float(r['PosY']):.4f}mm",'Top' if r['Side']=='top' else 'Bottom',f"{float(r['Rot']):.0f}"])
    # Safer-DNP footprints are excluded from every pos export by gen_pcb.py,
    # so their CPL rows are built from design.py positions here.
    _dnp_pos = {p[0]: p[7] for p in design.parts}
    for _ref in sorted(SAFER_DNP):
        _x, _y, _rot, _side = _dnp_pos[_ref]
        w.writerow([_ref, f"{100 + _x:.4f}mm", f"{-(100 + _y):.4f}mm", 'Top' if _side == 'F' else 'Bottom', f"{_rot:.0f}"])
print('Safer JLC refs:', sorted(safer_refs))
with open(f'{M}/BOM_full.csv','w',newline='') as f:
    w=csv.writer(f); w.writerow(['Designator','Qty','Value','Footprint','LCSC','MPN / note','Fitted by'])
    for r in rows:
        # One row per designator (groups are split): a mixed group (Q1,Q2)
        # must not share one 'Fitted by' value.
        for ref in refs(r['Reference']):
            if ref in DNP_SET:
                by = 'DNP (Safer variant)' if ref in SAFER_DNP else 'DNP (option, not fitted)'
            elif ref in HAND: by='hand-fit / consigned'
            elif not r['LCSC']: by='hand-fit (no LCSC #)'
            else: by='JLCPCB SMT'
            # MPN per designator from design.py (bom_raw groups Q1+Q2, C3-C6,
            # R8/R9/R13/R14 and concatenates their different MPN notes).
            mpn = next((p[5] for p in design.parts if p[0] == ref), r['MPN'])
            w.writerow([ref, 1, r['Value'], r['Footprint'].split(':')[1], r['LCSC'], mpn, by])
print(open(f'{M}/BOM_JLCPCB.csv').read()); print(open(f'{M}/CPL_JLCPCB.csv').read())
