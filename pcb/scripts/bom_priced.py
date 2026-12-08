# Priced v4.5 BOM: recompute per-collar totals at 30 and 200 units, BOTH variants.
# Standard PCBA for BOTH variants (verification 30 Nov 2026: U1 PB-03F and U2
# LIS2DW12TR are "Standard Only" on JLCPCB - Economic is NOT orderable for
# this BOM; Standard is required because of U1/U2 specifically - the reed
# C315909 and supervisor C96333 are Extended yet listed "Economic and
# Standard").
# The script reads the CURRENT mfg/BOM_JLCPCB.csv + BOM_full.csv (written by
# jlc_files.py from the schematic) and prices the fitted parts from the
# verified live-price table below; PCBA fixed costs, bare PCB, DHL, duty and
# the non-PCBA lines are per the brief / earlier analysis, each marked with
# its basis. FX Rs.93/US$1 dated 28 Nov 2026 (v4.5, B7 — one FX
# rate; the v4.4 files used undated Rs.92.3).
# v4.4 changes vs the v4.3 cost model (see README "Cost reconciliation"):
#  - Prices are LIVE LCSC tiers checked 30 Nov 2026 (verifier relay), NOT the
#    v4.3 secondary-source estimates: C1525 $0.0035 (was $0.0017, below LCSC's
#    lowest tier), C15195 $0.0044 (was $0.0023), C2286 $0.0078 (was $0.0036),
#    C19702 $0.0085 @200 tier used for both qtys (no @100 tier exists),
#    C26083 $0.0011, C25741 $0.0013, C96333 @200 $0.5916 (was $0.56).
#  - PCBA fee basis CORRECTED: Standard charges $1.53 per unique part (Basic
#    or Extended); the $3.07 "Extended fee" in the v4.3 model is the ECONOMIC
#    rate and was wrongly applied to Standard. v4.3 totals are RESTATED below
#    on the corrected basis so the v4.4 delta is apples-to-apples; the
#    v4.3-as-published totals (Cheapest Rs.1,452/Rs.884, Safer Rs.1,679/Rs.1,075)
#    are kept for reference in the README only.
#  - New v4.4 parts: C8 (C16780, same part/price as C1), Q3 (C8545, $0.0153
#    @50 tier used for both qtys - no @100 tier exists; @500 is $0.0116),
#    R15 (C11702, same part/price as R4). Q3 is the ONLY new unique part, so
#    the feeder count rises by 1 (+$1.53/order).
#  - ENIG surcharge: $20/order @30, $30/order @200 (brief §4, ESTIMATE -
#    confirm in the JLC quote). Added inside the JLC goods value, so duty
#    applies to it - this reproduces the brief's delta math
#    ($20 x 1.4396 x 93 / 100 = Rs.26.8; $30 x 1.4396 x 93 / 200 = Rs.20.1).
#    v4.5: FX 92.3 -> 93.0 (dated 28 Nov 2026, B7); totals move ~+Rs.5-8.
# Run: python3 bom_priced.py   (export.sh runs it after jlc_files.py)
import csv, os
M = os.path.join(os.path.dirname(__file__), '..', 'mfg')
FX = 93.0
DUTY = 0.4396   # 43.96% on the JLC goods value (brief §5 figure, UNVERIFIED)
DHL = 35.0      # $/order EST (brief figure, unverified)
BARE_PCB = 55.0 # $/order EST (brief figure, unverified)
ENIG = {30: 20.0, 200: 30.0}  # $/order EST (brief §4 - confirm in the JLC quote)
# Standard PCBA fixed fees, $/order (JLC Standard fee schedule; NOT re-verified
# against a live JLC quote today - EST):
SETUP = 25.56
STENCIL = 8.21
FEEDER_EACH = 1.53   # per unique LCSC part number (feeder slot), Basic or Extended
# (LCSC, $ @30, $ @200, basis)
# @30 tiers for U1/U2/SW1/U6/C15127 are VERIFIED 30 Nov 2026 (v4.1 BOM_priced.csv
# + verification report §6, and the verifier relay confirms the expensive parts
# match LCSC @30 tiers). @200 uses the live @100 tier as a conservative proxy
# (the @200 tier would be lower). Small passives use the LIVE @100 tiers from
# the 30 Nov 2026 verifier relay.
PRICE = {
    'C2980027': (1.0641, 0.9154, 'U1 PB-03F, VERIFIED @30/@100 30 Nov 2026'),
    'C189624':  (0.6791, 0.5967, 'U2 LIS2DW12TR, VERIFIED @30/@100'),
    'C315909':  (0.4179, 0.3772, 'SW1 reed 59170, VERIFIED @30/@100'),
    'C96333':   (0.6426, 0.5916, 'U6 TPS3839K33 (Safer only), VERIFIED @30; @200 = live @100 tier 30 Nov 2026'),
    'C15127':   (0.0653, 0.0474, 'Q1/Q2 AO3401A; @30 uses $0.0653 @50+ tier (verification §4 tier conflict), @200 uses $0.0474 @100 tier'),
    'C16780':   (0.0419, 0.0419, 'C1/C8 47uF, live @100 30 Nov 2026'),
    'C19702':   (0.0085, 0.0085, 'C2 10uF, live @200 tier used for both qty (no @100 tier exists)'),
    'C1525':    (0.0035, 0.0035, 'C3-C5/C6 100nF Samsung CL05B104KO5NNNC, live @100 30 Nov 2026'),
    'C15195':   (0.0044, 0.0044, 'C7 10nF Samsung CL05B103KB5NNNC, live @100 30 Nov 2026'),
    'C25744':   (0.001, 0.001,   'R2/R3 10k, live @100 30 Nov 2026'),
    'C11702':   (0.001, 0.001,   'R4/R15 1k, live @100 30 Nov 2026'),
    'C26083':   (0.0011, 0.0011, 'R9/R13/R14/R8 1M, live @100 30 Nov 2026'),
    'C2286':    (0.0078, 0.0078, 'D1 red LED, live @100 30 Nov 2026'),
    'C25741':   (0.0013, 0.0013, 'R1 100k (Safer only), live @100 30 Nov 2026'),
    'C8545':    (0.0153, 0.0153, 'Q3 2N7002 (v4.4 NEW), live @50 tier used for both qty (no @100 tier; @500 is $0.0116) 30 Nov 2026'),
}
# Safer-fitted DNP parts (footprints populated only in the Safer variant):
SAFER_DNP = {'U6', 'Q1', 'R1', 'C6', 'R8'}
# Extended parts on JLCPCB (fitted): U1, U2, SW1 (+ U6 in Safer). Reported for
# the unique/extended counts; NOT charged a separate fee on Standard PCBA
# (the $3.07 Extended fee is the Economic rate - verifier relay 30 Nov 2026).
EXTENDED = {'C2980027', 'C189624', 'C315909', 'C96333'}
# v4.4-only parts (for the restated-v4.3 baseline):
V44_ONLY = {'C8', 'Q3', 'R15'}

def refs(s):
    out = []
    for part in s.split(','):
        if '-' in part:
            a, b = part.split('-')
            pre = ''.join(c for c in a if c.isalpha())
            out += [f'{pre}{i}' for i in range(int(a[len(pre):]), int(b[len(pre):]) + 1)]
        else:
            out.append(part)
    return out

full = list(csv.DictReader(open(f'{M}/BOM_full.csv')))
# fitted parts per variant, from BOM_full.csv (DNP column is 'option' for DNP):
# BOM_full 'Fitted by' is 'DNP (option)' for DNP parts.
cheapest, safer = [], []
for r in full:
    rs = refs(r['Designator'])
    if r['Fitted by'].startswith('DNP'):
        if set(rs) & SAFER_DNP:
            safer.append(r)
        continue  # other DNP parts (J2, J3, TP1-TP4) are fitted in NEITHER variant
    cheapest.append(r)
    safer.append(r)
# LINK1 (0R, no LCSC) is hand-fit in Cheapest only; J1 cell is hand-fit in both.
link1 = [r for r in cheapest if r['Designator'] == 'LINK1']
assert len(link1) == 1, 'LINK1 missing from BOM_full'

def parts_subtotal(rows, qty_idx):
    total, lines = 0.0, []
    for r in rows:
        lcsc = r['LCSC']
        if not lcsc:
            continue  # hand-fit / no-LCSC parts are priced separately below
        n = int(r['Qty'])
        p30, p200, basis = PRICE[lcsc]
        p = p30 if qty_idx == 0 else p200
        total += n * p
        lines.append((r['Designator'], n, r['Value'], basis, n * p))
    return total, lines

def variant_total(rows, qty, qty_idx, cell_inr, gasket_inr, fit_inr, link1_inr, enig_usd):
    parts_usd, plines = parts_subtotal(rows, qty_idx)
    uniq = {r['LCSC'] for r in rows if r['LCSC']}
    ext = {r['LCSC'] for r in rows if r['LCSC'] in EXTENDED}
    fixed = SETUP + STENCIL + FEEDER_EACH * len(uniq)
    jlc_goods = parts_usd * qty + fixed + BARE_PCB + enig_usd
    jlc_landed = jlc_goods * (1 + DUTY) + DHL
    jlc_per_collar_inr = jlc_landed * FX / qty
    # case: MEASURED 25.4 g (cad/fit.json: base+lid 25.0 g @30% infill + gasket/lens
    # 0.4 g) at the brief's Rs.7/g + 18% GST. The brief's Rs.289/Rs.372 assumed
    # ~35 g / ~45 g and differed by variant; the v4.3/v4.4 case is ONE case for
    # both variants, so both use the same measured-grams line.
    case_inr = round(25.4 * 7 * 1.18)
    total = jlc_per_collar_inr + case_inr + cell_inr + 102 + gasket_inr + fit_inr + link1_inr
    return {
        'parts_usd_per_board': parts_usd, 'unique_parts': len(uniq),
        'extended_parts': len(ext), 'fixed_usd': fixed,
        'jlc_goods_usd': jlc_goods, 'jlc_landed_usd': jlc_landed,
        'jlc_per_collar_inr': jlc_per_collar_inr,
        'case_inr': case_inr, 'cell_inr': cell_inr, 'strap_inr': 102,
        'gasket_inr': gasket_inr, 'fit_inr': fit_inr, 'link1_inr': link1_inr,
        'enig_usd': enig_usd,
        'total_inr': total, 'part_lines': plines,
    }

# Non-PCBA lines from brief §5 (UNVERIFIED by the verification agent):
# cell: IndiaMART Rs.100+GST+tabs = Rs.133 (Cheapest) / branded Rs.219 (Safer);
# strap 38 mm webbing 1.6 m + POM buckle Rs.102; gasket/vent/M2 screws
# Rs.54/Rs.59 EST; fit cell + flash + test Rs.25/Rs.40 EST.
results = {}
for name, rows, cell, gasket, fit, link1 in (
        ('Cheapest', cheapest, 133, 54, 25, 1),
        ('Safer', safer, 219, 59, 40, 0)):
    for qty, qi in ((30, 0), (200, 1)):
        results[(name, qty)] = variant_total(rows, qty, qi, cell, gasket, fit, link1, ENIG[qty])

# v4.3 RESTATED on the same corrected basis (same live prices, same $1.53/unique
# fee, NO ENIG, v4.4-only parts removed) - the apples-to-apples baseline for
# the v4.4 delta. The v4.3-as-published totals (old prices + $3.07 Extended fee,
# no ENIG) were Cheapest Rs.1,452 @30 / Rs.884 @200, Safer Rs.1,679 @30 /
# Rs.1,075 @200; they are NOT reused here.
restated = {}
for name, rows, cell, gasket, fit, link1 in (
        ('Cheapest', [r for r in cheapest if r['Designator'] not in V44_ONLY], 133, 54, 25, 1),
        ('Safer', [r for r in safer if r['Designator'] not in V44_ONLY], 219, 59, 40, 0)):
    for qty, qi in ((30, 0), (200, 1)):
        restated[(name, qty)] = variant_total(rows, qty, qi, cell, gasket, fit, link1, 0.0)

with open(os.path.join(M, 'BOM_priced.csv'), 'w', newline='') as f:
    w = csv.writer(f)
    w.writerow(['Variant', 'Designator', 'Qty', 'Value', 'Basis', 'USD/board @30', 'INR @30', 'INR @200'])
    for name, rows in (('Cheapest', cheapest), ('Safer', safer)):
        for des, n, val, basis, usd in variant_total(rows, 30, 0, 0, 0, 0, 0, 0)['part_lines']:
            w.writerow([name, des, n, val, basis, f'{usd:.4f}', '', ''])
        r30, r200 = results[(name, 30)], results[(name, 200)]
        w.writerow([name, '-', '', 'PCBA fixed (Standard: setup $25.56 + stencil $8.21 + feeder $1.53 x '
                    f"{r30['unique_parts']} unique; NO separate Extended fee on Standard)",
                    'EST - JLC Standard fee schedule, not re-verified today; $3.07 Extended fee is the Economic rate (verifier 30 Nov 2026)', '', '', ''])
        w.writerow([name, '-', '', f"ENIG surcharge (EST, brief §4: ${ENIG[30]:.0f}/order @30, ${ENIG[200]:.0f}/order @200)",
                    'ESTIMATE - confirm in the JLC quote',
                    '', f"{ENIG[30] * (1 + DUTY) * FX / 30:.0f}", f"{ENIG[200] * (1 + DUTY) * FX / 200:.0f}"])
        w.writerow([name, '-', '', 'JLC landed per collar (parts + PCBA fixed + bare PCB $55/order + ENIG, '
                    '+ 43.96% duty, + DHL $35/order, FX 93.0 dated 28 Nov 2026)',
                    'duty/DHL/bare-PCB are brief figures, UNVERIFIED; ENIG is an ESTIMATE',
                    '', f"{r30['jlc_per_collar_inr']:.0f}", f"{r200['jlc_per_collar_inr']:.0f}"])
        w.writerow([name, '-', '', 'Case 2-part ASA FDM (measured 25.4 g @ Rs.7/g + 18% GST)',
                    'grams MEASURED from cad/fit.json; Rs.7/g + GST is the brief rate (unverified)',
                    '', r30['case_inr'], r30['case_inr']])
        w.writerow([name, '-', '', 'ER14505 cell', 'brief §5 (unverified)',
                    '', r30['cell_inr'], r30['cell_inr']])
        w.writerow([name, '-', '', 'Strap 38 mm webbing + POM buckle', 'brief §5 (unverified)',
                    '', 102, 102])
        w.writerow([name, '-', '', 'Lid gasket, vent, 4x M2 screws', 'brief §5 EST (unverified)',
                    '', r30['gasket_inr'], r30['gasket_inr']])
        w.writerow([name, '-', '', 'Fit cell + flash + test', 'brief §5 EST (unverified)',
                    '', r30['fit_inr'], r30['fit_inr']])
        if r30['link1_inr']:
            w.writerow([name, 'LINK1', 1, '0R 0402 jumper (hand-fit)', 'EST - no LCSC # verified',
                        '', 1, 1])
        w.writerow([f'TOTAL per collar (INR) {name} v4.5', '', '', 'Standard PCBA both variants; '
                    'live LCSC prices 30 Nov 2026; corrected Standard fee basis ($1.53/unique, no Extended fee); ENIG EST',
                    '', f"{r30['total_inr']:.0f}", f"{r200['total_inr']:.0f}"])
        v30, v200 = restated[(name, 30)], restated[(name, 200)]
        w.writerow([f'v4.3 RESTATED per collar (INR) {name}', '', '', 'Same corrected basis as v4.5 (live prices, $1.53/unique, NO ENIG, no C8/Q3/R15) - apples-to-apples baseline; v4.3-as-published was Rs.1,452/Rs.884 (Cheapest) and Rs.1,679/Rs.1,075 (Safer) on the old basis',
                    '', f"{v30['total_inr']:.0f}", f"{v200['total_inr']:.0f}"])
        w.writerow([f'DELTA v4.5 - v4.3 restated (INR) {name}', '', '', 'New parts (C8+Q3+R15) + 1 feeder slot + ENIG surcharge',
                    '', f"{r30['total_inr'] - v30['total_inr']:+.0f}", f"{r200['total_inr'] - v200['total_inr']:+.0f}"])
for (name, qty), r in sorted(results.items()):
    print(f"{name} @{qty}: parts ${r['parts_usd_per_board']:.4f}/board, unique {r['unique_parts']}, "
          f"extended {r['extended_parts']}, PCBA fixed ${r['fixed_usd']:.2f}, "
          f"JLC landed ${r['jlc_landed_usd']:.2f} (${r['jlc_landed_usd'] * FX / qty:.0f} Rs/board), "
          f"TOTAL Rs.{r['total_inr']:.0f} (v4.3 restated Rs.{restated[(name, qty)]['total_inr']:.0f}, "
          f"delta Rs.{r['total_inr'] - restated[(name, qty)]['total_inr']:+.0f})")
print('Cheapest unique LCSC parts:', sorted({r['LCSC'] for r in cheapest if r['LCSC']}))
print('Safer unique LCSC parts:', sorted({r['LCSC'] for r in safer if r['LCSC']}))
print('NOTE: Safer has 15 unique parts, not 16 - Q1 shares Q2\'s C15127 feeder slot.')
print('NOTE: v4.3-as-published totals were Cheapest Rs.1,452 @30 / Rs.884 @200, Safer Rs.1,679 @30 / Rs.1,075 @200 (old prices + $3.07 Extended fee, no ENIG).')
