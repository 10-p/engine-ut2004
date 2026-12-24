#!/usr/bin/env python3
"""Compare GLTest's PPM files of two devices.

  compare.py <reference folder> <folder> [known scene...]      exit 1 if a scene differs or is missing

A pixel differs when a channel is more than 8 levels off; a scene may have 1.5% of such pixels (edges, filtering, a cube
map's seams).
A scene named diff_* is one OpenGL4Drv draws as D3D9Drv does and OpenGLDrv does not: it is reported only,
as the known scenes are.
"""
import os, sys
import numpy as np

def load(path):
    data = open(path, 'rb').read()
    magic, size, _, pixels = data.split(b'\n', 3)
    w, h = map(int, size.split())
    return np.frombuffer(pixels, np.uint8).reshape(h, w, 3).astype(int)

ref, new = sys.argv[1:3]
known = sys.argv[3:]
names = sorted(set(os.listdir(ref)) | set(os.listdir(new)))
bad = 0
pictures = [0, 0]  # of ref and new: the scenes with something in them
for name in (n for n in names if n.endswith('.ppm')):
    try:
        a, b = load(os.path.join(ref, name)), load(os.path.join(new, name))
    except OSError as e:
        print('MISSING  %s' % e); bad += 1; continue
    d = np.abs(a - b).max(axis=2)
    share = 100.0 * (d > 8).mean()
    drawn, drawn_new = (100.0 * (np.abs(i - i[0, 0]).max(axis=2) > 0).mean() for i in (a, b))
    pictures[0] += drawn > 5; pictures[1] += drawn_new > 5
    state = 'ok' if share <= 1.5 else 'known' if name.startswith('diff_') or name[:-4] in known else 'DIFFERS'
    bad += state == 'DIFFERS'
    print('%-8s %-32s %6.2f%% differ, max %3d, %5.1f%% drawn' % (state, name[:-4], share, d.max(), drawn))
# A texture that draws while a material is set leaves the draw around it alone.
try:
    a, b = (load(os.path.join(new, n + '.ppm')) for n in ('nested_draw_reference', 'diff_nested_draw'))
    same = (a == b).all()
    print('%-8s nested draw equals its reference in %s' % ('ok' if same else 'DIFFERS', os.path.basename(new.rstrip('/'))))
    bad += not same
except OSError:
    pass
# Two devices that draw nothing agree with each other.
if min(pictures) < len(names) / 2:
    print('BLANK    only %d and %d scenes have a picture' % tuple(pictures)); bad += 1
print('%d scenes differ' % bad)
sys.exit(1 if bad else 0)
