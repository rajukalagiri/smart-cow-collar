# Single source of truth for the cow collar v4.4 circuit: parts, footprints, LCSC numbers, nets, PCB placement.
# PCB coordinates in mm, board origin at top-left corner (100,100) in KiCad page coords.
# v4.4 changes vs v4.3 (spec ../v4.4-brief/MUSE_v4.4_change_list.md, 30 Nov 2026;
# verification relay from parent, 30 Nov 2026):
# - ADDED C8: second 47 uF 0805 on VDD (same part as C1, Samsung CL21A476MQYNNNE,
#   LCSC C16780, Basic, VERIFIED live $0.0419 @100), beside C1 at (14.5,21.5).
#   Total VDD bulk = C1 47 + C2 10 + C8 47 = 104 uF nominal. C8 pad 2 (GND) gets
#   TWO GND vias in preroute.py (brief H1). VDD trace to U1 pin 8 is short (~4 mm).
# - ADDED Q3: 2N7002 N-MOSFET SOT-23 (LCSC C8545, VERIFIED Basic on JLCPCB 30 Nov
#   2026; pinout 1=G, 2=S, 3=D confirmed against Vishay/ON Semi/NXP/Diodes Inc
#   2N7002 datasheets - the JSCJ PDF itself could not be text-fetched, so the
#   JSCJ-specific drawing is still unconfirmed; the stock KiCad SOT-23 footprint
#   pad numbering matches the industry-standard assignment) + R15 1k 0402
#   (LCSC C11702, same part as R4). Q3 gate -> /Q2_G, source -> GND, drain ->
#   new net /VDD_BLEED; R15: /VDD -> /VDD_BLEED. With the reed open R9 holds
#   /Q2_G at 0 V, Q3 is OFF (IDSS nA), so Q3/R15 add 0 uA. With the reed closed
#   /Q2_G is at VBAT_RAW, Q2 turns OFF and Q3 turns ON, discharging VDD through
#   R15 (sim ~46 ms to below UVLO). Placement: Q3 (29.0,5.5) / R15 (27.3,8.5)
#   - the only top-side spot that clears the U1 courtyard, the H2 mounting-hole
#   courtyard (r 2.45), Q2/LINK1/Q1 courtyards and the U1 right-edge pads
#   (min pad clearance 0.36 mm after the 2 Dec 2026 east move, DRC-verified -
#   see STATUS). Q3 was (28.7,5.5) at v4.4 release with 0.15 mm clearance,
#   exactly at the DRC rule; fix round v4.4-fw-3 moved it +0.3 mm east
#   (a north move was tried first and FAILED DRC: the 1.9 mm SOT-23 pad
#   pitch vs U1's 2.0 mm pitch caps any y-shift at ~0.20 mm, and pad 3
#   lands on the /Q2_G diagonal to Q2).
# - LINK1: KEPT as a 0R 0402 hand-fit footprint (Cheapest fitted, Safer DNP).
#   The brief's preferred copper trace bridge was NOT used: a copper bridge is
#   permanent, so it cannot be DNP in Safer, and fitting it alongside Q1 would
#   bypass the reverse-polarity protection. One PCB serves both variants, so the
#   0R footprint is the only implementation that keeps Safer's Q1+R1 meaningful.
# - H4 ENIG: the Gerber job file Finish is set to ENIG in export.sh (the
#   v4.3 job file said "None"); see mfg/JOB_NOTE_JLCPCB.txt.
# - H6: C7 = C15195, C3-C5 (C6 DNP) = C1525 - kept, NOT reverted to C1524/C60474.
# - Pin map UNCHANGED from v4.3. Board stays 36 x 30 mm, 2-layer, 1.0 mm FR-4,
#   4 x M2 holes, PB-03F antenna overhang 5 mm + keep-out.
# v4.3 changes vs v4.1 (spec ../v4.3-brief/MUSE_v4.3_change_list.md, 30 Nov 2026;
# verification corrections in ../v4.3-brief/verification-report.md, 30 Nov 2026):
# - REMOVED: U4 piezo disc + J5, U5 TLV3691, R11/R12/R15/R16 (LIS2DW12 wake-up
#   interrupt on INT1/P7 replaces the piezo wake; datasheet DS11811 Table 10,
#   NOT "Table 3" as the brief cites — LP1 1 uA @12.5 Hz, 1.5 uA @25 Hz, typ
#   at 1.8 V, LOW_NOISE=0 in CTRL6; see README firmware note).
# - REMOVED: TH1 NTC + R7 (LIS2DW12 embedded temp sensor OUT_T_L 0Dh/OUT_T_H 0Eh;
#   +-15 degC offset, die temperature not ambient — coarse/trend-only, see README).
# - REMOVED: D2/D3 + R5/R6 (one status LED: D1 red + R4).
# - U6 TPS3839: REMOVED from Cheapest (firmware brown-out guard, brief §3.3),
#   footprint KEPT as DNP for Safer. TRADE-OFF (verification §2): the supervisor
#   warned at 2.93 V typ; the PHY6252 UVLO only resets at ~1.63-1.69 V
#   (PHY6252 chip spec §3.6.1.5 Table 9 — NOT the PB-03F module datasheet, as
#   the brief cites), so 2.7-1.7 V is out-of-spec-but-running with no hardware
#   protection. Safer keeps U6.
# - Q1 + R1: REMOVED from Cheapest, footprints KEPT as DNP for Safer. Replaced
#   by LINK1, a 0R 0402 hand-fit jumper (Yageo RC0402JR-070RL; LCSC C-number
#   NOT found in the jlcsearch index or web search 30 Nov 2026 — hand-fit,
#   buy any 0R 0402, re-check LCSC at order time; see README open item).
#   LINK1 is DNP in Safer (Q1+R1 populated instead).
# - R8 + C6: DNP (J2 tamper loop already DNP). Footprints kept.
# - R9: 10M 0603 (hand-fit) -> 1M 0402, LCSC C26083 (same part as R13/R14).
#   Draws 3.6 uA only while the magnet is held on the reed.
# - ADDED: C7 10 nF 0402 on VBAT_ADC (P23) -> GND, at the R13/R14 midpoint
#   (the S1 sim fix). LCSC C15195 (Samsung CL05B103KB5NNNC, 10 nF +-10%
#   50 V X7R 0402, VERIFIED Basic on JLCPCB 30 Nov 2026) — NOT the brief's
#   C1524 (Extended) and NOT v4.2's C60133 (also Extended).
# - C3-C5 (and DNP C6): 100 nF 0402 LCSC C1525 (Samsung CL05B104KO5NNNC,
#   100 nF +-10% 16 V X7R 0402, VERIFIED Basic 30 Nov 2026) — NOT the
#   brief's C60474 (Extended). 16 V is ample on a 3.6 V rail.
# - With those two swaps the fitted extended unique parts are 3 Cheapest
#   (U1, U2, SW1) and 4 Safer (+U6) — but JLC Economic PCBA is NOT orderable
#   for this BOM anyway: U1 PB-03F and U2 LIS2DW12TR are "Standard Only" on
#   JLCPCB (verification §7). Both variants price on Standard PCBA.
# - P31 is now VBAT_EN (drives R14 only; the NTC divider is gone). P0, P33,
#   P20, P15 are NC. P34 stays SUP_OUT (U6 DNP footprint, Safer only).
# - BOARD: 36 x 30 mm (was 42 x 34). 4 x M2 holes kept. PB-03F antenna
#   overhang 5 mm + keep-out rule kept.
# - U1 (PB-03F) is now JLC-assembled (Standard tier), NOT hand-fit: jlc_files
#   HAND is {J1} only in v4.3. U1 rotation/polarity must be checked in the
#   JLCPCB preview at order time (footprint UNVERIFIED vs a physical module).
# I2C is BIT-BANGED on P11 (SCL) / P14 (SDA): the PHY6252 I2C peripheral is GPIO-muxed and no
# hardware-I2C pin pair could be verified from the PHY6252 datasheet/SDK, so no hardware-I2C
# assignment is claimed. LIS2DW12 in I2C mode: CS tied to VDD, SA0 tied to GND -> 7-bit addr 0x18.
# PB-03F footprint: derived from Ai-Thinker PB-03F Specification V1.0.0 (2021-11-23) Figure 4
# (module 24.00x16.00 mm, side-pad pitch 2.00, first side pad 8.50 from antenna end, bottom-pad
# pitch 2.00, first bottom pad 3.00 from left edge, pad width 1.00, castellation dia 0.60) and
# Figure 5 / Table 6 for the pin order. Status UNVERIFIED against a physical module: check pad 9
# (P16) sits at the bottom-edge end nearest VDD (pin 8) before ordering. See research/notes.
BOARD_W, BOARD_H = 36.0, 30.0
OX, OY = 100.0, 100.0

# U1 PB-03F pin map (front view, antenna end at top, module vertical, long axis vertical):
#  left edge top->bottom:  1 P15, 2 P11, 3 P31, 4 P7, 5 P32, 6 P33, 7 P14, 8 VDD
#  bottom edge left->right: 9 P16, 10 P17, 11 P18, 12 P0, 13 P34, 14 NC
#  right edge top->bottom: 22 P9, 21 P10, 20 P24, 19 P23, 18 P20, 17 P3, 16 P2, 15 GND
# (derived from datasheet Fig.5 back view, mirrored to front view; perimeter order 1..22.)
U1_NC = ['9', '10', '14']  # P16/P17 32.768kHz crystal pins (pins 9/10), NC pin 14.
# v4 wrongly listed P17/P18 as the crystal pins - Table 6 says P16 (pin 9)
# crystal IN, P17 (pin 10) crystal OUT, P18 (pin 11) GPIO18/ADC7.
# v4.3: pins 1 (P15), 6 (P33), 12 (P0), 18 (P20) are NC (NTC, LED_G, piezo, LED_B gone).
U1_V43_NC = ['1', '6', '12', '18']
parts = [
 # ref, lib_id, value, footprint, lcsc, mpn, {pin:net}, (x,y,rot,side), dnp
 ('U1','cow_collar_v4:PB-03F','PB-03F','cow_collar_v4:PB-03F','C2980027','Ai-Thinker PB-03F (Phyplus PHY6252, BLE Coded PHY)',
   dict({'2':'SCL','3':'VBAT_EN','4':'ACC_INT1','5':'TAMPER','7':'SDA','8':'VDD',
         '11':'LED_R','13':'SUP_OUT','15':'GND','16':'SWDIO','17':'SWDCLK','19':'VBAT_ADC',
         '20':'ACC_INT2','21':'UART_RX','22':'UART_TX'}, **{p:None for p in U1_NC + U1_V43_NC}),
   (18.0, 7.0, 0, 'F'), False),
 ('U2','cow_collar_v4:LIS2DW12TR','LIS2DW12TR','Package_LGA:LGA-12_2x2mm_P0.5mm','C189624','ST LIS2DW12TR',
   # DW12 pinout (DS11811): 1 SCL, 2 CS->VDD, 3 SDO/SA0->GND, 4 SDA, 5 NC (may tie to GND - kept GND as v2),
   # 6 GND, 7 RES->GND, 8 GND, 9 VDD, 10 VDDIO, 11 INT2, 12 INT1. Same LGA-12 footprint as DH12.
   {'1':'SCL','4':'SDA','2':'VDD','3':'GND','12':'ACC_INT1','11':'ACC_INT2','9':'VDD','10':'VDD','5':'GND','6':'GND','7':'GND','8':'GND'},
   (18.0, 24.0, 0, 'F'), False),
 ('Q1','cow_collar_v4:AO3401A_GSD','AO3401A','Package_TO_SOT_SMD:SOT-23','C15127','AOS AO3401A (reverse-polarity P-FET, SAFER variant only - DNP in Cheapest; LINK1 fitted instead)',
   {'1':'Q1_G','2':'VDD','3':'VBAT_SW'}, (30.0, 12.5, 0, 'F'), True),
 ('Q2','cow_collar_v4:AO3401A_GSD','AO3401A','Package_TO_SOT_SMD:SOT-23','C15127','AOS AO3401A (power-cycle P-FET, 2nd)',
   # SOT-23: pin 1 G = Q2_G, pin 2 S = VBAT_RAW (ER14505 side), pin 3 D = VBAT_SW (towards Q1/VDD).
   {'1':'Q2_G','2':'VBAT_RAW','3':'VBAT_SW'}, (33.5, 8.5, 0, 'F'), False),
 ('LINK1','Device:R','0R','Resistor_SMD:R_0402_1005Metric','','Yageo RC0402JR-070RL 0R jumper 0402 1/16W (copper link VBAT_SW->VDD, Cheapest only; DNP in Safer where Q1 is fitted. MPN verified via distributor listings 30 Nov 2026; LCSC C-number NOT found in jlcsearch index or web search - hand-fit any 0R 0402 or a wire link, re-check LCSC at order time. v4.4: the brief\'s preferred copper trace bridge was NOT used - a copper bridge is permanent and cannot be DNP in Safer, so it would bypass Q1\'s reverse-polarity protection on the same PCB)',
   {'1':'VBAT_SW','2':'VDD'}, (30.0, 9.0, 0, 'F'), False),
 ('Q3','cow_collar_v4:2N7002_GSD','2N7002','Package_TO_SOT_SMD:SOT-23','C8545','JSCJ 2N7002 N-MOSFET SOT-23 60V (magnet-reset bleed FET, v4.4 NEW: gate->/Q2_G, source->GND, drain->/VDD_BLEED; with reed open Q3 is OFF, 0 uA; with reed closed Q3 discharges VDD through R15, sim ~46 ms to below UVLO. LCSC C8545 VERIFIED Basic on JLCPCB 30 Nov 2026; pinout 1=G 2=S 3=D per Vishay/ON Semi/NXP/Diodes Inc datasheets - JSCJ PDF itself not text-fetched)',
   # SOT-23 (stock footprint): pin 1 (-0.94,-0.95), pin 2 (-0.94,+0.95), pin 3 (+0.94,0).
   # At (29.0,5.5) rot 0 the gate/source pads sit between U1 right-edge pads 21/22/20
   # with 0.36 mm min clearance (DRC-verified 2 Dec 2026); the courtyard clears the H2
   # mounting-hole courtyard (r 2.45 at (33,3)) by 0.39 mm (true polygon;
   # the earlier 0.05 mm was a bounding-box-corner estimate) and Q2/LINK1/Q1 courtyards.
   {'1':'Q2_G','2':'GND','3':'VDD_BLEED'}, (29.0, 5.5, 0, 'F'), False),
 ('R15','Device:R','1k','Resistor_SMD:R_0402_1005Metric','C11702','0402 1k 1% (bleed resistor /VDD -> /VDD_BLEED, v4.4 NEW; same part as R4)',
   {'1':'VDD','2':'VDD_BLEED'}, (27.3, 8.5, 0, 'F'), False),
 ('C8','Device:C','47uF','Capacitor_SMD:C_0805_2012Metric','C16780','0805 47uF 6.3V X5R (second VDD bulk cap, v4.4 NEW; same part as C1, Samsung CL21A476MQYNNNE; total VDD bulk 104 uF nominal)',
   {'1':'VDD','2':'GND'}, (14.5, 21.5, 0, 'F'), False),
 ('R9','Device:R','1M','Resistor_SMD:R_0402_1005Metric','C26083','0402 1M 1% (Q2 gate pull-down; v4.3 changed 10M 0603 -> 1M 0402, same part as R13/R14. Draws 3.6 uA only while the magnet is held on the reed)',
   {'1':'Q2_G','2':'GND'}, (33.5, 12.5, 90, 'F'), False),
 ('SW1','cow_collar_v4:REED_59170','REED','cow_collar_v4:Reed_59170','C315909','Littelfuse 59170-1-S-00-D reed switch, NO, 10-15 AT (gull-wing SMD)',
   # Footprint per Littelfuse 59170 datasheet soldering footprint: pads 2.03 x 1.14 mm,
   # 16.88 mm outer-edge to outer-edge (centres 14.85 apart). Vertical along the left
   # board edge, away from the PB-03F antenna keep-out; actuation spot marked on silk.
   {'1':'Q2_G','2':'VBAT_RAW'}, (5.4, 15.7, 90, 'F'), False),
 ('R1','Device:R','100k','Resistor_SMD:R_0402_1005Metric','C25741','0402 100k 1% (SAFER variant only - DNP in Cheapest)',{'1':'Q1_G','2':'GND'},(30.0, 16.0, 0, 'F'),True),
 ('C1','Device:C','47uF','Capacitor_SMD:C_0805_2012Metric','C16780','0805 47uF 6.3V X5R',{'1':'VDD','2':'GND'},(11.0, 21.5, 0, 'F'),False),
 ('C2','Device:C','10uF','Capacitor_SMD:C_0603_1608Metric','C19702','0603 10uF 10V X5R',{'1':'VDD','2':'GND'},(8.3, 18.7, 90, 'F'),False),
 ('C3','Device:C','100nF','Capacitor_SMD:C_0402_1005Metric','C1525','Samsung CL05B104KO5NNNC 0402 100nF +-10% 16V X7R (v4.3: replaces C60474, VERIFIED Basic on JLCPCB 30 Nov 2026)',{'1':'VDD','2':'GND'},(13.5, 24.0, 90, 'F'),False),
 ('C4','Device:C','100nF','Capacitor_SMD:C_0402_1005Metric','C1525','Samsung CL05B104KO5NNNC 0402 100nF +-10% 16V X7R (v4.3: replaces C60474, VERIFIED Basic 30 Nov 2026)',{'1':'VDD','2':'GND'},(24.5, 26.0, 90, 'F'),False),
 ('C5','Device:C','100nF','Capacitor_SMD:C_0402_1005Metric','C1525','Samsung CL05B104KO5NNNC 0402 100nF +-10% 16V X7R (v4.3: replaces C60474, VERIFIED Basic 30 Nov 2026)',{'1':'VDD','2':'GND'},(28.0, 25.0, 90, 'F'),False),
 ('C7','Device:C','10nF','Capacitor_SMD:C_0402_1005Metric','C15195','Samsung CL05B103KB5NNNC 0402 10nF +-10% 50V X7R (v4.3 NEW, S1 sim fix: VBAT_ADC filter to GND; VERIFIED Basic on JLCPCB 30 Nov 2026 - NOT the brief C1524, Extended)',{'1':'VBAT_ADC','2':'GND'},(7.8, 14.0, 90, 'F'),False),
 ('R2','Device:R','10k','Resistor_SMD:R_0402_1005Metric','C25744','0402 10k 1%',{'1':'SCL','2':'VDD'},(25.0, 28.5, 0, 'F'),False),
 ('R3','Device:R','10k','Resistor_SMD:R_0402_1005Metric','C25744','0402 10k 1%',{'1':'SDA','2':'VDD'},(28.0, 28.5, 0, 'F'),False),
 ('D1','Device:LED','RED','LED_SMD:LED_0603_1608Metric','C2286','0603 red LED',{'1':'LED_R_K','2':'VDD'},(33.5, 21.5, 90, 'F'),False),
 ('R4','Device:R','1k','Resistor_SMD:R_0402_1005Metric','C11702','0402 1k 1%',{'1':'LED_R','2':'LED_R_K'},(26.0, 24.5, 0, 'F'),False),
 ('R8','Device:R','1M','Resistor_SMD:R_0402_1005Metric','C26083','0402 1M 1% (TAMPER pull-up, DNP)',{'1':'TAMPER','2':'VDD'},(22.0, 24.0, 0, 'F'),True),
 ('C6','Device:C','100nF','Capacitor_SMD:C_0402_1005Metric','C1525','Samsung CL05B104KO5NNNC 0402 100nF +-10% 16V X7R (TAMPER filter, DNP)',{'1':'TAMPER','2':'GND'},(31.0, 20.0, 0, 'F'),True),
 ('U6','cow_collar_v4:TPS3839_DBZ','TPS3839K33','Package_TO_SOT_SMD:SOT-23','C96333','TI TPS3839K33DBZR supervisor, SOT-23-3, VIT- 2.93 V nom (2.857-2.974 V); RESET active-LOW push-pull -> P34 (SAFER variant only - DNP in Cheapest)',
   # DBZ SOT-23-3 (TI SBVS193B §6): 1 GND, 2 RESET, 3 VDD. Stock SOT-23 footprint; pinout verified from datasheet.
   {'1':'GND','2':'SUP_OUT','3':'VDD'},(33.0, 17.0, 0, 'F'),True),
 ('R13','Device:R','1M','Resistor_SMD:R_0402_1005Metric','C26083','0402 1M 1% (VBAT divider top from VDD - v4.1 moved off VBAT_RAW to kill the reed-off back-power path into P23; same part as R8)',{'1':'VDD','2':'VBAT_ADC'},(7.8, 12.0, 90, 'F'),False),
 ('R14','Device:R','1M','Resistor_SMD:R_0402_1005Metric','C26083','0402 1M 1% (VBAT divider bottom to VBAT_EN/P31 - drive P31 LOW to sample VBAT, high-Z idle; same part as R8/R13)',{'1':'VBAT_ADC','2':'VBAT_EN'},(7.8, 16.0, 90, 'F'),False),
 ('J1','Connector_Generic:Conn_01x02','ER14505','Connector_Wire:SolderWire-0.25sqmm_1x02_P4.2mm_D0.65mm_OD1.7mm','','Wire pads for ER14505 wired cell (FITTED in v2)',{'1':'VBAT_RAW','2':'GND'},(2.2, 7.2, 270, 'F'),False),
 ('J2','Connector_Generic:Conn_01x02','TAMPER LOOP','Connector_Wire:SolderWire-0.25sqmm_1x02_P4.2mm_D0.65mm_OD1.7mm','','Strap tamper wire pads',{'1':'TAMPER','2':'GND'},(21.0, 21.5, 0, 'F'),True),
 ('J3','cow_collar_v4:TC2030_SWD_V2','TC2030 SWD','Connector:Tag-Connect_TC2030-IDC-NL_2x03_P1.27mm_Vertical','','Tag-Connect TC2030-IDC-NL pads (no part; no NRST on PB-03F, pins 5-6 carry UART)',
   {'1':'VDD','2':'SWDIO','3':'SWDCLK','4':'GND','5':'UART_TX','6':'UART_RX'},(18.0, 27.5, 0, 'F'),True),
 ('TP1','Connector:TestPoint','VBAT','TestPoint:TestPoint_Pad_D1.0mm','','test pad',{'1':'VBAT_RAW'},(6.5, 28.5, 0, 'F'),True),
 ('TP2','Connector:TestPoint','VDD','TestPoint:TestPoint_Pad_D1.0mm','','test pad',{'1':'VDD'},(9.5, 28.5, 0, 'F'),True),
 ('TP3','Connector:TestPoint','GND','TestPoint:TestPoint_Pad_D1.0mm','','test pad',{'1':'GND'},(12.5, 26.0, 0, 'F'),True),
 ('TP4','Connector:TestPoint','UART_TX','TestPoint:TestPoint_Pad_D1.0mm','','test pad',{'1':'UART_TX'},(23.0, 28.5, 0, 'F'),True),
]
MOUNT_HOLES = [(3.0,3.0),(BOARD_W-3.0,3.0),(3.0,BOARD_H-3.0),(BOARD_W-3.0,BOARD_H-3.0)]
# Antenna keep-out: module antenna zone is the top 8.5 mm of the module (y -5..3.5 board coords).
# Module centre x=18 (was 21): keep-out/rule shift -3 in x vs v4.1.
# ANT_KEEPOUT is the GND-pour notch (y 0..4.5, 1 mm margin around the zone).
# ANT_RULE is the smaller rule-area rect (y 0..2.5) so it never overlaps the module's own
# first pad row (pads 1/22 span y 3.0..4.0) while still keeping tracks/vias out of the antenna zone.
ANT_KEEPOUT = (9.5, 0.0, 26.5, 4.5)
ANT_RULE = (9.5, 0.0, 26.5, 2.5)
MODULE_OVERHANG_MM = 5.0
