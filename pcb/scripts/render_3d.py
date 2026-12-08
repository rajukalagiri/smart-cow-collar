#!/usr/bin/env python3
"""Render pcb_3d_top.png / pcb_3d_bottom.png from mfg/cow_collar_v4_pcb.step.

Headless two-stage render (no raytracer available in this VM):
  stage 1: CadQuery (user-site, needs PYTHONPATH) tessellates the STEP into a
           mesh CSV with GLOBAL triangle indices (per-solid local indices
           would join vertices across parts and draw phantom triangles).
  stage 2: system python (numpy 1.26 + matplotlib 3.6) plots the mesh as one
           Poly3DCollection so mplot3d depth-sorts all faces together, with
           the board green and components dark grey (Lambert shading).
U1 PB-03F and SW1 reed have no 3D model in their footprints (v4.1
inheritance), so they correctly appear as empty pads in the render.
Usage: python3 scripts/render_3d.py   (run from the v4.3-pcb root or anywhere)
"""
import os, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STEP = os.path.join(ROOT, 'mfg', 'cow_collar_v4_pcb.step')
IMG = os.path.join(ROOT, 'images')
MESH = '/tmp/pcb_mesh3.csv'
CQ = '/home/hatch/.local/lib/python3.12/site-packages'

STAGE1 = f"""
import cadquery as cq
shape = cq.importers.importStep({STEP!r}).val()
solids = shape.Solids()
def xy_area(s):
    bb = s.BoundingBox()
    return (bb.xmax-bb.xmin)*(bb.ymax-bb.ymin)
board_i = max(range(len(solids)), key=lambda i: xy_area(solids[i]))
offset = 0
with open({MESH!r}, 'w') as f:
    for i, s in enumerate(solids):
        kind = 'B' if i == board_i else 'C'
        verts, tris = s.tessellate(0.15)
        for v in verts:
            f.write(f"v,{{kind}},{{v.x:.4f}},{{v.y:.4f}},{{v.z:.4f}}\\n")
        for t in tris:
            f.write(f"t,{{kind}},{{t[0]+offset}},{{t[1]+offset}},{{t[2]+offset}}\\n")
        offset += len(verts)
print('mesh:', offset, 'verts,', len(solids), 'solids')
"""

def main():
    env = dict(os.environ, PYTHONPATH=CQ)
    r = subprocess.run([sys.executable, '-c', STAGE1], env=env,
                       capture_output=True, text=True)
    print(r.stdout.strip())
    if r.returncode:
        print(r.stderr[-2000:], file=sys.stderr)
        sys.exit(1)
    import matplotlib
    matplotlib.use('Agg')
    import matplotlib.pyplot as plt
    from mpl_toolkits.mplot3d.art3d import Poly3DCollection
    import numpy as np
    V, T, K = [], [], []
    for line in open(MESH):
        p = line.strip().split(',')
        if p[0] == 'v':
            V.append([float(x) for x in p[2:5]])
        else:
            T.append([int(x) for x in p[2:5]])
            K.append(p[1])
    V = np.array(V); T = np.array(T)
    centre = V.mean(axis=0)
    faces = V[T] - centre
    n = np.cross(faces[:, 1] - faces[:, 0], faces[:, 2] - faces[:, 0])
    n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    light = np.array([0.4, -0.5, 0.75])
    light /= np.linalg.norm(light)
    shade = 0.35 + 0.65 * np.abs(n @ light)
    base = np.array([[0.05, 0.45, 0.18] if k == 'B' else [0.10, 0.10, 0.11]
                     for k in K])
    cols = np.clip(base * shade[:, None], 0, 1)
    Vc = V - centre
    for name, elev, azim in (('pcb_3d_top', 55, -60), ('pcb_3d_bottom', -55, -60)):
        fig = plt.figure(figsize=(8, 6), dpi=150)
        ax = fig.add_subplot(111, projection='3d')
        ax.add_collection3d(Poly3DCollection(faces, facecolors=cols,
                                              edgecolors='none', linewidths=0))
        ax.set_xlim(Vc[:, 0].min(), Vc[:, 0].max())
        ax.set_ylim(Vc[:, 1].min(), Vc[:, 1].max())
        ax.set_zlim(Vc[:, 2].min(), Vc[:, 2].max())
        ax.set_box_aspect((Vc[:, 0].ptp(), Vc[:, 1].ptp(),
                           max(Vc[:, 2].ptp(), 1)))
        ax.view_init(elev=elev, azim=azim)
        ax.set_axis_off()
        plt.tight_layout()
        plt.savefig(os.path.join(IMG, name + '.png'), dpi=150)
        plt.close()
        print('wrote', name + '.png')

if __name__ == '__main__':
    main()
