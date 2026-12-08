set -e
cd "$(dirname "$0")"
python3 gen_pb03f_fp.py
python3 gen_reed_fp.py
# v4.3: gen_tlv3691_fp.py and gen_j5_fp.py REMOVED with U5/J5 (piezo path gone).
python3 gen_sch.py
cd ../kicad && kicad-cli sch erc -o ../mfg/ERC_report.txt cow_collar_v4.kicad_sch | grep Found
kicad-cli sch export netlist -o cow_collar_v4.net cow_collar_v4.kicad_sch >/dev/null
cd ../scripts && python3 gen_pcb.py
# routing: zones.py (GND pours) -> preroute.py (R9 GND fanout as a fixed
# obstacle, BEFORE Freerouting - v4.1: adding it after routing crossed
# the routed Q2_G diagonal; U5 fanout is gone with U5 in v4.3) -> route.py (Freerouting) -> fixup.py (U2 pad-3 fanout +
# solid GND pads) -> stitch.py
python3 zones.py
python3 preroute.py
python3 route.py
python3 fixup.py
python3 stitch.py
cd ../kicad && kicad-cli pcb drc -o ../mfg/DRC_report.txt --schematic-parity cow_collar_v4.kicad_pcb 2>&1 | grep Found
