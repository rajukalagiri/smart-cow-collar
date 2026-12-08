# Routing for cow collar v4 via Freerouting (same approach as v1/v2/v2.1).
# Requires java + fr-2.6.0.jar in ../tools/ (copied from v2-pcb/tools, 30 Nov 2026).
# Run: python3 route.py   (from scripts/)
import pcbnew, os, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
KD = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', 'kicad'))
# v4 has its own tools/ (Freerouting jar + bundled Temurin JRE 25 copy).
TOOLS = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', 'tools'))
path = f'{KD}/cow_collar_v4.kicad_pcb'
b = pcbnew.LoadBoard(path)
dsn = f'{KD}/route/cow_collar_v4.dsn'
ses = f'{KD}/route/cow_collar_v4.ses'
os.makedirs(f'{KD}/route', exist_ok=True)
assert pcbnew.ExportSpecctraDSN(b, dsn)
r = subprocess.run(
    [os.path.join(TOOLS, 'jdk-25.0.5.1+2-jre', 'bin', 'java'), '-Xmx1g', '-jar', os.path.join(TOOLS, 'fr-2.6.0.jar'),
     '-de', dsn, '-do', ses, '-mp', '100', '--gui.enabled=false'],
    capture_output=True, text=True, timeout=740)
open(f'{KD}/route/fr.log', 'w').write(r.stdout + r.stderr)
assert os.path.exists(ses), 'Freerouting produced no .ses file; see route/fr.log'
assert pcbnew.ImportSpecctraSES(b, ses)
pcbnew.SaveBoard(path, b)
print('routed saved')
sys.exit(0)
