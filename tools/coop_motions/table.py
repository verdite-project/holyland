"""table.py: writes the keys as game/coop_motions.c has them."""
import os, re
import numpy as np
from kit import *
import motions as M

HEAD = open(os.path.join(HERE, 'table_head.c')).read()
TAIL = open(os.path.join(HERE, 'table_tail.c')).read()
NAMES = {**{i: 'COOP_' + n.upper() for i, n in enumerate(CHANNELS)}}

def number(v):
    t = f'{v:.2f}'.rstrip('0').rstrip('.') if abs(v) < 2 else f'{v:.0f}'
    return '0' if t in ('-0', '') else t + ('f' if '.' in t else '')

def when(v):
    t = f'{v:.2f}'.rstrip('0')  # (a time's hundredths count, however late it is)
    return t + ('0f' if t.endswith('.') else 'f')

def rows(v):
    g = lambda *n: '{' * 0 + ', '.join(number(v[AT[x]]) for x in n)
    hips = g('hips_yaw', 'hips_pitch', 'hips_roll'); chest = g('chest_yaw', 'chest_pitch', 'chest_roll'); weight = g('hips_left', 'hips_down', 'hips_ahead')
    foot = lambda s: g(*[f'{s}_foot_{k}' for k in ('ahead', 'left', 'yaw', 'heel')])
    arm = lambda s: g(*[f'{s}_{j}' for j in JOINTS])
    return (f'TRUNK({hips}, {chest}), WEIGHT({weight}), FEET({foot("right")}, {foot("left")}),\n'
            f'         ARMS({arm("right")}, {arm("left")}), {g("tilt", "right_slide", "left_slide", "looks", "draw")}')

def write(kept):
    import solve
    out = HEAD
    for name, m in M.MOTIONS.items():
        if name not in kept: continue
        s = solve.Solver(name); t = s.table(np.array(kept[name]))
        out += f'/* {m["about"]} */\n' if 'about' in m else ''
        out += f'static const CoopKey {name}_keys[] = {{\n' + ''.join(f'    {{{when(r[0])}, {{{rows(r[1:])}}}}},\n' for r in t) + '};\n'
        out += f'static const CoopMotion {name} = {{{m.get("recovers", 12)}, {len(t)}, {name}_keys}};\n\n'
    out += TAIL
    open(os.path.join(GAME, 'coop_motions.c'), 'w').write(out)
