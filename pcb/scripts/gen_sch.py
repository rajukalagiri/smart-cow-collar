import uuid, os, sys, json
sys.path.insert(0, os.path.dirname(__file__))
from sexp import parse, dump, Q, find
import design
SYMDIR='/usr/share/kicad/symbols'
OUT=os.path.join(os.path.dirname(__file__),'..','kicad')
PROJ='cow_collar_v4'
U=lambda: Q(str(uuid.uuid4()))
def F(sz=1.27): return ['effects',['font',['size',sz,sz]]]
def Fh(): return ['effects',['font',['size',1.27,1.27]],'hide']

# ---------- custom symbols ----------
def pin(t,name,num,x,y,a,L=2.54):
    return ['pin',t,'line',['at',x,y,a],['length',L],['name',Q(name),F()],['number',Q(num),F()]]
def boxsym(name,ref,fp,w,h,left,right,top,bottom,desc=''):
    pins=[]
    def place(lst, side):
        n=len(lst)
        for i,(t,nm,num) in enumerate(lst):
            if nm is None: continue
            if side in 'LR':
                y=(n-1)*2.54/2 - i*2.54
                x=-w/2-2.54 if side=='L' else w/2+2.54
                pins.append(pin(t,nm,num,round(x,2),round(y,2),0 if side=='L' else 180))
            else:
                x=-(n-1)*2.54/2 + i*2.54
                y=h/2+2.54 if side=='T' else -h/2-2.54
                pins.append(pin(t,nm,num,round(x,2),round(y,2),270 if side=='T' else 90))
    place(left,'L');place(right,'R');place(top,'T');place(bottom,'B')
    return ['symbol',Q(name),['pin_names',['offset',1.016]],['exclude_from_sim','no'],['in_bom','yes'],['on_board','yes'],
      ['property',Q('Reference'),Q(ref),['at',0,h/2+5,0],F()],
      ['property',Q('Value'),Q(name),['at',0,-h/2-5,0],F()],
      ['property',Q('Footprint'),Q(fp),['at',0,0,0],Fh()],
      ['property',Q('Datasheet'),Q(''),['at',0,0,0],Fh()],
      ['property',Q('Description'),Q(desc),['at',0,0,0],Fh()],
      ['symbol',Q(name+'_0_1'),['rectangle',['start',-w/2,h/2],['end',w/2,-h/2],['stroke',['width',0.254],['type','default']],['fill',['type','background']]]],
      ['symbol',Q(name+'_1_1')]+pins]
custom=[
 # PB-03F: 22 pins. Left = pins 1-8, right = pins 22-15, bottom = pins 9-14.
 # I2C is BIT-BANGED on P11 (SCL) / P14 (SDA) - no hardware-I2C pair verified for PHY6252.
 # v4.3: P15 (pin 1) is NC (NTC gone); P31 is VBAT_EN (drives R14 only).
 # P23 is the ADC pin used for VBAT_ADC (Table 6: GPIO23/ADC input 1);
 # ACC_INT1 is on P7 (pin 4). P0 (pin 12), P33 (pin 6), P20 (pin 18) NC.
 # SUP_OUT -> P34 (pin 13, U6 DNP in Cheapest). TPS3839 RESET is ACTIVE-LOW:
 # LOW = VDD < 2.93 V.
 # v4.1: TAMPER moved P16 -> P32 (pin 5) - P16/P17 (pins 9/10) are the
 # 32.768 kHz crystal pins (Table 6), left unconnected; LED_R moved P32 ->
 # P18 (pin 11, GPIO18/ADC7, used here as a plain LED output).
 boxsym('PB-03F','U','cow_collar_v4:PB-03F',17.78,22.86,
   [('input','P15','1'),('bidirectional','P11/SCL_BB','2'),('output','P31/VBAT_EN','3'),('input','P7/ACC_INT1','4'),
    ('input','P32/TAMPER','5'),('output','P33','6'),('bidirectional','P14/SDA_BB','7'),('power_in','VDD','8')],
   [('output','P9/UART_TX','22'),('input','P10/UART_RX','21'),('input','P24/INT2','20'),('input','P23/VBAT_ADC','19'),
    ('output','P20','18'),('input','P3/SWDCLK','17'),('bidirectional','P2/SWDIO','16'),('power_in','GND','15')],
   [],
   [('input','P16','9'),('input','P17','10'),('input','P18/LED_R','11'),('input','P0','12'),('input','P34/SUP_OUT','13'),('passive','NC','14')],
   'Ai-Thinker PB-03F BLE module (PHY6252). Footprint UNVERIFIED - see research/FOOTPRINT_NOTES.md'),
 boxsym('LIS2DW12TR','U','Package_LGA:LGA-12_2x2mm_P0.5mm',15.24,15.24,
   [('input','SCL/SPC','1'),('bidirectional','SDA/SDI','4'),('passive','CS','2'),('passive','SDO/SA0','3')],
   [('output','INT1','12'),('output','INT2','11')],
   [('power_in','VDD','9'),('power_in','VDD_IO','10')],
   # DW12 (DS11811): pin 5 NC (may tie to GND - tied to GND as v2), pin 7 RES (to GND).
   # Do NOT label pin 5 RES: that was the DH12 pinout.
   [('passive','NC','5'),('power_in','GND','6'),('passive','RES','7'),('power_in','GND','8')],'ST 3-axis accelerometer LIS2DW12TR'),
 boxsym('REED_59170','SW','cow_collar_v4:Reed_59170',7.62,5.08,[('passive','1','1')],[('passive','2','2')],[],[],'Littelfuse 59170 reed switch, normally open'),
 boxsym('AO3401A_GSD','Q','Package_TO_SOT_SMD:SOT-23',7.62,5.08,[('input','G','1')],[],[('passive','S','2')],[('passive','D','3')],'P-channel MOSFET, reverse-polarity'),
 # v4.4: 2N7002 bleed FET Q3. Same SOT-23 G/S/D pin numbers as AO3401A (1=G, 2=S,
 # 3=D - industry-standard 2N7002 SOT-23 assignment, Vishay/ON Semi/NXP/Diodes Inc;
 # JSCJ PDF itself not text-fetched). N-channel: gate -> /Q2_G, source -> GND,
 # drain -> /VDD_BLEED.
 boxsym('2N7002_GSD','Q','Package_TO_SOT_SMD:SOT-23',7.62,5.08,[('input','G','1')],[],[('passive','S','2')],[('passive','D','3')],'N-channel MOSFET, magnet-reset bleed'),
 # v4.3: TLV3691 piezo comparator REMOVED (LIS2DW12 wake-up interrupt replaces
 # the piezo wake). Symbol deleted with the part; do not re-add without a respin.
 # TPS3839 DBZ SOT-23-3 (TI SBVS193B §6): 1 GND, 2 RESET (active-LOW push-pull),
 # 3 VDD. K33 threshold 2.93 V nom (2.857-2.974 V). Stock SOT-23 footprint.
 # v4.3: U6 is DNP in Cheapest (firmware brown-out guard), fitted in Safer.
 boxsym('TPS3839_DBZ','U','Package_TO_SOT_SMD:SOT-23',10.16,7.62,
   [('power_in','GND','1')],
   [('output','RESET','2'),('power_in','VDD','3')],[],[],
   'TI TPS3839K33DBZR supervisor, SOT-23-3, active-low RESET'),
 # TC2030 for PB-03F: no NRST pin exists on the module, so pins 5-6 carry UART for debug.
 boxsym('TC2030_SWD_V2','J','Connector:Tag-Connect_TC2030-IDC-NL_2x03_P1.27mm_Vertical',10.16,12.7,
   [('passive','VCC','1'),('passive','SWDIO','2'),('passive','SWCLK','3'),('passive','GND','4'),('passive','UART_TX','5'),('passive','UART_RX','6')],[],[],[],'Tag-Connect SWD + UART (no NRST on PB-03F)'),
]
lib=['kicad_symbol_lib',['version',20231120],['generator',Q('cow_collar_v4_gen')],['generator_version',Q('9.0')]]+custom
open(os.path.join(OUT,PROJ+'.kicad_sym'),'w').write(dump(lib)+'\n')
open(os.path.join(OUT,'sym-lib-table'),'w').write('(sym_lib_table\n  (version 7)\n  (lib (name "cow_collar_v4")(type "KiCad")(uri "${KIPRJMOD}/cow_collar_v4.kicad_sym")(options "")(descr "Cow collar v2 custom"))\n)\n')
open(os.path.join(OUT,'fp-lib-table'),'w').write('(fp_lib_table\n  (version 7)\n  (lib (name "cow_collar_v4")(type "KiCad")(uri "${KIPRJMOD}/cow_collar_v4.pretty")(options "")(descr "Cow collar v2 custom footprints"))\n)\n')

_cache={}
def libsym_q(lib_id):
    libname,name=lib_id.split(':')
    if libname=='cow_collar_v4':
        s=[c for c in custom if c[1]==name][0]
    else:
        if libname not in _cache: _cache[libname]=parse(open(f'{SYMDIR}/{libname}.kicad_sym').read())
        s=[c for c in find(_cache[libname],'symbol') if c[1]==name][0]
        assert not find(s,'extends'), lib_id
    s=parse(dump(s))
    s[1]=Q(lib_id)
    return s
def pins_of(s):
    out=[]
    def walk(x):
        for e in x:
            if isinstance(e,list):
                if e[0]=='pin':
                    at=find(e,'at')[0]; num=find(e,'number')[0][1]
                    out.append((str(num),float(at[1]),float(at[2]),int(float(at[3]))))
                elif e[0]=='symbol': walk(e)
    walk(s); return out

sch_uuid=U()
items=[]; lib_ids=[]
def add_symbol(ref,lib_id,value,fp,X,Y,netmap,extra={},dnp=False,in_bom=True,power=False):
    X=round(round(X/2.54)*2.54,2); Y=round(round(Y/2.54)*2.54,2)
    if lib_id not in lib_ids: lib_ids.append(lib_id)
    s=libsym_q(lib_id)
    pins=pins_of(s)
    props=[['property',Q('Reference'),Q(ref),['at',X,Y-14 if not power else Y-4,0],F() if not power else Fh()],
           ['property',Q('Value'),Q(value),['at',X,Y+14 if not power else Y+4,0],F()],
           ['property',Q('Footprint'),Q(fp),['at',X,Y,0],Fh()],
           ['property',Q('Datasheet'),Q(''),['at',X,Y,0],Fh()]]
    for k,v in extra.items(): props.append(['property',Q(k),Q(v),['at',X,Y,0],Fh()])
    sym=['symbol',['lib_id',Q(lib_id)],['at',X,Y,0],['unit',1],['exclude_from_sim','no'],['in_bom','yes' if in_bom else 'no'],['on_board','yes'],['dnp','yes' if dnp else 'no'],['uuid',U()]]+props
    seen=set()
    for num,px,py,a in pins:
        sym.append(['pin',Q(num),['uuid',U()]])
        x,y=round(X+px,2),round(Y-py,2)
        net=netmap.get(num,'__missing__')
        assert net!='__missing__', (ref,num)
        if (x,y) in seen: continue
        seen.add((x,y))
        if net is None:
            items.append(['no_connect',['at',x,y],['uuid',U()]]); continue
        d={0:(-1,0,180),180:(1,0,0),90:(0,1,270),270:(0,-1,90)}[a]
        x2,y2=round(x+d[0]*2.54,2),round(y+d[1]*2.54,2)
        items.append(['wire',['pts',['xy',x,y],['xy',x2,y2]],['stroke',['width',0],['type','default']],['uuid',U()]])
        just={180:['justify','right','bottom'],0:['justify','left','bottom'],270:['justify','right','bottom'],90:['justify','left','bottom']}[d[2]]
        items.append(['label',Q(net),['at',x2,y2,d[2]],['fields_autoplaced','yes'],['effects',['font',['size',1.27,1.27]],just],['uuid',U()]])
    sym.append(['instances',['project',Q(PROJ),['path',Q('/'+sch_uuid),['reference',Q(ref)],['unit',1]]]])
    items.append(sym)
    return sym

refuuid={}
slots={'U1':(80,110),'U2':(200,110)}
col=0
gx,gy=40,200
for p in design.parts:
    ref,lib_id,val,fp,lcsc,mpn,nets,pos,dnp=p
    if ref in slots: X,Y=slots[ref]
    else:
        X,Y=gx+ (col%12)*25.4, gy+(col//12)*38.1; col+=1
    extra={'LCSC':lcsc,'MPN':mpn} if lcsc else {'MPN':mpn}
    is_tp=ref.startswith('TP') or ref in('J3',)
    sym=add_symbol(ref,lib_id,val,fp,X,Y,nets,extra,dnp=dnp and not is_tp,in_bom=not is_tp)
    refuuid[ref]=str(find(sym,'uuid')[0][1])
for i,n in enumerate(['VBAT_RAW','VDD','GND']):
    add_symbol('#FLG0%d'%(i+1),'power:PWR_FLAG','PWR_FLAG','',300+i*20,60,{'1':n},in_bom=False,power=True)

items.append(['text',Q('Smart Cow Collar v4.4 - PB-03F (PHY6252, BLE Coded PHY) + LIS2DW12TR + ER14505 wired cell, potted. Cheapest variant by default; Safer variant = populate DNP U6 (TPS3839), Q1+R1 and leave LINK1 DNP. Q2 + SW1 + R9 = power-cycle provision: hold a magnet at the marked spot -> reed closes -> Q2 gate to VBAT -> collar unpowered while held; release -> clean reboot. R9 1M draws 3.6 uA only while the magnet is held. v4.4 NEW: Q3 (2N7002) + R15 (1k) bleed VDD through /VDD_BLEED while the reed is held (sim ~46 ms to below UVLO 1.63 V); with the reed open Q3 is OFF and adds 0 uA. C8 (second 47 uF, same part as C1) on VDD: total VDD bulk 104 uF nominal. J1 = ER14505 FITTED (hand-soldered). J3/TPx = programming/test, no part. I2C BIT-BANGED on P11/P14 (no HW-I2C pair verified). LINK1 0R 0402 = copper link VBAT_SW->VDD (Cheapest); in Safer, Q1 (reverse-polarity P-FET) + R1 replace it and LINK1 stays DNP. A copper trace bridge was NOT used for LINK1: it is permanent and cannot be DNP in Safer. C7 10nF (C15195, Basic) VBAT_ADC->GND: S1 sim fix, ADC sample-cap kickback on the 500k divider; firmware waits >=45 ms after VBAT_EN (P31) LOW before sampling. P31 drives R14 only (VBAT_EN): LOW = sample VBAT, high-Z idle. WAKE: LIS2DW12 wake-up/activity interrupt -> INT1 (P7), CTRL4_INT1_PAD_CTRL 23h, WAKE_UP_THS 62.5 mg (0x02), WAKE_UP_DUR 0x01 (SLEEP_DUR 1 = 42.24 s at 12.5 Hz; SLEEP_ON=0, so the duration does nothing — v4.5 B1); 0.5 s power-up wake blank. Sample CONTINUOUSLY at 12.5 Hz: FIFO watermark on INT2 -> burst read -> classification on every 10 s window. NEVER gate FIFO reads or classification on INT1 / the sleep state. TEMP: LIS2DW12 OUT_T 0x26 (8-bit, 1 degC/LSB, 0 LSB = 25 degC), +-15 degC offset, die temperature NOT ambient - trend-only or calibrate per unit (v4.5 B8). BROWN-OUT GUARD (v4.4, Cheapest): VBAT_EN LOW -> SLEEP 45 ms (not busy-wait) -> ADC read (attenuated/AUTO range) -> high-Z. Thresholds on the resting reading (>=50 ms after TX/flash): >=3.30 V normal, flash writes allowed; <3.30 V low-battery flag, NO flash writes; <3.05 V radio off, deep sleep, re-check every 60 s, resume above 3.10 V. Flash writes only at >=3.30 V, split into <=2 ms chunks with >=50 ms sleep between chunks. Ignore VBAT samples within 50 ms after TX. Safer: also read SUP_OUT (P34); a LOW within 50 ms of TX = battery-health flag, not a reset. The PHY6252 UVLO only resets at ~1.7 V (chip spec, NOT the module datasheet) - 2.7-1.7 V is out-of-spec-but-running with no hardware protection in Cheapest. PAYLOAD: 12 bytes/min (eat/rum/rest/walk seconds, posture X/Y/Z, activity byte 7 = mean VeDBA in 4 mg steps 0-1020 mg saturating at 255, temp byte 8 = OUT_T trend-only, battery, seq 2B). Adverts every 10 s (2 s option). Single LED (D1 red, P18), blink <=2 ms. PB-03F footprint UNVERIFIED - check vs datasheet Fig.4 before ordering. Reed footprint per Littelfuse 59170 datasheet soldering footprint (pads 2.03x1.14, 16.88 outer span) - verify 1:1 before ordering. PCB FINISH: ENIG (see job note). NO piezo, NO TLV3691, NO NTC, NO green/blue LEDs, NO BMI270, NO TMP117, NO external flash, NO fuel gauge.'),
   ['exclude_from_sim','no'],['at',30,40,0],['effects',['font',['size',2,2]],['justify','left','bottom']],['uuid',U()]])

libs=['lib_symbols']+[libsym_q(l) for l in lib_ids]
sch=['kicad_sch',['version',20231120],['generator',Q('eeschema')],['generator_version',Q('9.0')],['uuid',sch_uuid],['paper',Q('A3')],
     ['title_block',['title',Q('Smart Cow Collar v4.4 - BLE Coded PHY (PB-03F)')],['date',Q('2026-11-30')],['rev',Q('4.4')]],libs]+items+[['sheet_instances',['path',Q('/'),['page',Q('1')]]]]
open(os.path.join(OUT,PROJ+'.kicad_sch'),'w').write(dump(sch)+'\n')
json.dump({'sch_uuid':str(sch_uuid),'refs':refuuid},open(os.path.join(OUT,'uuids.json'),'w'),indent=1)
print('written', len(items))
