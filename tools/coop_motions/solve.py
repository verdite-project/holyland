"""solve.py [MOTION...]: works out the joints of game/coop_motions.c from where motions.py puts the hands and the blade, and writes it.

A key gives the trunk and the feet as they are, and the hands and the weapon by where they are to be. The joints follow from
that, for all the stances and weapons that share the motion at once: as near to it as arms go that bend no further than a
person's, pass through nothing, and do not jerk. What is solved is kept in solved.json, which is also where each begins."""
import json, os, sys
import numpy as np
from concurrent.futures import ProcessPoolExecutor
from kit import *
import motions as M

KEPT = os.path.join(HERE, 'solved.json')
# degrees: raise, across, turn, bend, roll, wrist up, wrist in
LEAST = np.array([-95., -95, -95, 8, -80, -32, -45])
MOST = np.array([95., 62, 75, 138, 88, 24, 45])
EASY = np.array([0., -15, -15, 60, 10, -3, 0])
EASE = np.array([.10, .10, .16, .05, .22, .75, .75])
OWN = ['right', 'left']
SLANT = 30.  # degrees from straight through a fist that a handle may lie, and the hand still be closed on it

def least_squares(residuals, x, rounds, step=.05):
    """Levenberg and Marquardt's way down, with a Jacobian by differences"""
    r = residuals(x); cost = r @ r; damp = 1e-2
    for _ in range(rounds):
        J = np.stack([(residuals(x + step * e) - r) / step for e in np.eye(len(x))], 1)
        A, g, was = J.T @ J, J.T @ r, cost
        for _ in range(8):
            to = x - np.linalg.solve(A + damp * np.diag(np.diag(A) + 1e-6), g); new = residuals(to)
            if new @ new < cost:
                x, r, cost, damp = to, new, new @ new, max(damp / 4, 1e-7)
                break
            damp *= 5
        if was - cost < 2e-4 * was: break
    return x, cost

def unit(v):
    return v / (np.linalg.norm(v, axis=-1, keepdims=True) + 1e-9)

def point(b, bone, p):
    return np.einsum('j,fjk->fk', np.asarray(p, float), b[:, bone, :3, :3]) + b[:, bone, 3, :3]

def segments(b):
    """the body as rounded rods: from, to, radius, and the parts of an arm they are not held against"""
    c = lambda x, y, z=0.: point(b, CHEST, (x, y, z))
    h = lambda x, y, z=0.: point(b, HIPS, (x, y, z))
    o = lambda i: b[:, i, 3, :3]
    return dict(chest_r=(c(-7, -4), c(-8, -32), 10.5), chest_l=(c(7, -4), c(8, -32), 10.5), belly_r=(h(-7, 2), c(-5, -4), 9.5), belly_l=(h(7, 2), c(5, -4), 9.5),
                head=(point(b, HEAD, (0, -3, -3)), point(b, HEAD, (0, -11, -3)), 10.0), neck=(o(NECK), o(HEAD), 7.0),
                thigh_r=(o(RTH), o(RSH), 9.0), thigh_l=(o(LTH), o(LSH), 9.0), shin_r=(o(RSH), o(RFT), 6.5), shin_l=(o(LSH), o(LFT), 6.5),
                upper_r=(point(b, RARM, (0, -8, 2)), o(RFOR), 5.5), upper_l=(point(b, LARM, (0, -8, 2)), o(LFOR), 5.5),
                fore_r=(o(RFOR), o(RHAND), 4.6), fore_l=(o(LFOR), o(LHAND), 4.6), hand_r=(o(RHAND), point(b, RHAND, (1, 15, 0)), 4.5), hand_l=(o(LHAND), point(b, LHAND, (-1, 15, 0)), 4.5))

def apart(a, b, c, d, n=14):
    """how near two rods come, by points along the first"""
    t = np.linspace(0, 1, n)[None, :, None]
    p = a[:, None] + (b - a)[:, None] * t
    v = (d - c)[:, None]
    u = np.clip(((p - c[:, None]) * v).sum(-1) / ((v * v).sum(-1) + 1e-9), 0, 1)[..., None]
    return np.sqrt(((p - c[:, None] - u * v) ** 2).sum(-1)).min(1)

BODY = ['chest_r', 'chest_l', 'belly_r', 'belly_l', 'head', 'neck', 'thigh_r', 'thigh_l', 'shin_r', 'shin_l']

def clearances(b, tip, butt, wide, hands, edge=None):
    """how far inside one another things are, each a row of frames: (what, depth)"""
    s = segments(b); out = []
    def add(name, a, c, other, more=0.):
        out.append((name + ' ' + other, a[2] + s[other][2] + more - apart(a[0], a[1], s[other][0], s[other][1])))
    if tip is not None:
        blade = (point(b, RHELD, (0, 0, butt)), point(b, RHELD, tip), wide)
        for o in BODY + (['upper_l', 'fore_l', 'hand_l'] if hands == 0 else ['upper_l']) + ['upper_r']:
            add('blade', blade, None, o)
        ground = -(point(b, RHELD, tip)[:, 1] + 3)
        out.append(('blade ground', -ground * 1.0 * (ground < 0)))
        if edge is not None:  # what is broad at the end of an axe
            add('head-of-it', (point(b, RHELD, (0, edge[0], tip[2] + 8)), point(b, RHELD, (0, edge[1], tip[2] + 8)), 4.), None, 'head')
            for o in ('thigh_l', 'shin_l', 'thigh_r', 'shin_r'):
                add('head-of-it', (point(b, RHELD, (0, edge[0], tip[2] + 8)), point(b, RHELD, (0, edge[1], tip[2] + 8)), 4.), None, o)
    for side in 'rl':
        for part in ('fore_', 'hand_'):
            for o in BODY:
                add(part + side, s[part + side], None, o, -2.0)
    for o in ('fore_l', 'upper_l'):
        add('fore_r', s['fore_r'], None, o, -1.0)
    add('fore_l', s['fore_l'], None, 'upper_r', -1.0)
    if hands == 0:
        add('hand_l', s['hand_l'], None, 'fore_r', -1.0); add('hand_l', s['hand_l'], None, 'hand_r', -1.0)
    for a in ('thigh_r', 'shin_r'):
        for o in ('thigh_l', 'shin_l'):
            add(a, s[a], None, o, -5.0 if a[:3] == o[:3] == 'thi' else -2.0)
    return out

PALM = {RHAND: (2.2, 11.5, -.5), LHAND: (-2.2, 11.5, -.5)}  # coop_arm_bones

def leads(f, b, step):
    """how a blow's edge goes, a row a step: (what part of its way is across the flat of the blade, along the edge, how fast of the fastest)"""
    far = point(b, RHELD, (*f.middle, f.tip[2] * .75)); went = np.diff(far, axis=0) / step; R = b[:-1, RHELD, :3, :3]
    own = np.einsum('fj,fkj->fk', went, R); speed = np.hypot(own[:, 0], own[:, 1]) + 1e-6; flat = np.array([f.cuts[1], -f.cuts[0], 0.])
    return own @ flat / speed, own @ f.cuts / speed, speed / speed.max()

def figure_way(v):
    """(to its right, up, ahead) as the figure's own axes"""
    return np.array([-v[0], -v[1], -v[2]], float)

class Solver:
    def __init__(self, name, start=None):
        self.name, self.m, self.start = name, M.MOTIONS[name], start
        self.part = self.m.get('part', STRIKE)
        self.figures = [Figure(Weapon(w)) for w in self.m.get('solve', self.m['weapons'])]
        self.hands = self.figures[0].weapon.hands
        self.keys = self.m['keys']
        self.base = np.zeros((len(self.keys), 1 + KEY))
        for i, k in enumerate(self.keys):
            self.base[i, 0] = k['when']
            for c, v in zip(('hips', 'chest'), (k.get('hips', (0, 0, 0)), k.get('chest', (0, 0, 0)))):
                for a, x in zip(('yaw', 'pitch', 'roll'), v): self.base[i, 1 + AT[f'{c}_{a}']] = x
            for a, x in zip(('left', 'down', 'ahead'), k.get('weight', (0, 0, 0))): self.base[i, 1 + AT[f'hips_{a}']] = x
            for f in ('right_foot', 'left_foot'):
                for a, x in zip(('ahead', 'left', 'yaw', 'heel'), k.get(f, (0, 0, 0, 0))): self.base[i, 1 + AT[f'{f}_{a}']] = x
            for a in ('tilt', 'right_slide', 'left_slide', 'draw'): self.base[i, 1 + AT[a]] = k.get(a, 0)
            self.base[i, 1 + AT['looks']] = k.get('looks', 1. if self.part != STRIKE else .7 if 1 <= k['when'] <= 2 else .3 if 2 < k['when'] < 2.4 else 0.)
        self.free = [1 + AT[f'{s}_{j}'] for s in OWN for j in JOINTS]
        self.ease = np.concatenate([EASE, EASE]); self.easy = np.concatenate([EASY, EASY])
        self.least, self.most = np.concatenate([LEAST, LEAST]), np.concatenate([MOST, MOST])
        self.tilts = self.hands == 0 or self.hands == 1
        if self.tilts: self.free.append(1 + AT['tilt']); self.ease = np.append(self.ease, .3); self.easy = np.append(self.easy, 8); self.least = np.append(self.least, -12); self.most = np.append(self.most, max(2., SLANT - max(self.slants())))

    def slants(self):
        """degrees from straight through the fist that the stances have the handles"""
        for f in self.figures:
            b = f.play(self.part, 0., 1., 1)[0][0] if f.radius > 0 else None
            yield 0. if b is None else float(np.degrees(np.arccos(min(1., abs(b[RHAND, 2, :3] @ b[RHELD, 2, :3])))))

    def table(self, x):
        t = self.base.copy(); t[:, self.free] = x.reshape(len(self.keys), -1); return t

    def begun(self, x):
        """letting go begins exactly as the aim ended, which was solved before it"""
        x = x.reshape(len(self.keys), -1).copy()
        if self.start is not None: x[0] = self.start
        return x

    def lines(self, x, full=False):
        x = self.begun(x); t = self.table(x); r = []
        shape = self.m.get('shape', {})
        r.append(((x - self.easy) * self.ease * .06).ravel())
        r.append((np.maximum(0, x - self.most) * .8).ravel()); r.append((np.maximum(0, self.least - x) * .8).ravel())
        worst = []
        for f in self.figures:
            f.set(self.part, self.m['settles'], t)
            L = f.length(self.part); L = f.when(len(self.keys) if self.part == AIM else len(self.keys) - 1, self.part) if not np.isfinite(L) else L
            n = int(np.ceil(L)) + 1
            b, j, p = f.play(self.part, 0., L / (n - 1), n)
            offset = 0 if self.part == LOOSE else 1
            for i, k in enumerate(self.keys):
                kb, kj, _ = f.play(self.part, f.when(i + offset, self.part), 1., 1)
                mid = (kb[0, RSHO, 3, :3] + kb[0, LSHO, 3, :3]) / 2
                w = k.get('sure', 1.)
                palm = lambda s: point(kb, RHAND if s == 0 else LHAND, PALM[RHAND if s == 0 else LHAND])[0]
                if 'hand' in k: r.append((palm(0) - mid - figure_way(k['hand'])) * .16 * w)
                if 'left' in k: r.append((palm(1) - mid - figure_way(k['left'])) * .10 * w)
                if 'blade' in k: r.append((-kb[0, RHELD, 2, :3] - unit(figure_way(k['blade']))) * 3.2 * w)
                if 'edge' in k: r.append((f.cuts @ kb[0, RHELD, :3, :3] - unit(figure_way(k['edge']))) * k.get('edge_sure', .8) * w)
                if 'left_thumb' in k: r.append((-kb[0, LHAND, 2, :3] - unit(figure_way(k['left_thumb']))) * 2. * w)
                if 'thumb' in k: r.append((-kb[0, RHAND, 2, :3] - unit(figure_way(k['thumb']))) * 2. * w)
                if 'butt' in k: r.append((point(kb, RHELD, (0, -32, -10))[0] - kb[0, RSHO, 3, :3] - figure_way(k['butt'])) * .2)
                if 'elbow' in k: r.append((unit(kb[0, RFOR, 3, :3] - kb[0, RSHO, 3, :3]) - unit(figure_way(k['elbow']))) * 1.2)
                if 'left_elbow' in k: r.append((unit(kb[0, LFOR, 3, :3] - kb[0, LSHO, 3, :3]) - unit(figure_way(k['left_elbow']))) * k.get('elbow_sure', 1.2))
            away = np.minimum(1., np.minimum(np.arange(n), n - 1 - np.arange(n) if self.part != AIM else 99) / 5.)  # the stance itself is the game's
            if self.part == LOOSE: away = np.minimum(1., (n - 1 - np.arange(n)) / 5.)
            # the joints as they end up, both arms, all along the way
            over = np.maximum(0, j - MOST) + np.maximum(0, LEAST - j)
            r.append((over * away[:, None, None] * np.array([.02, .02, .02, .02, .025, .05, .05])).ravel())
            jerk = j[2:] - 2 * j[1:-1] + j[:-2]
            r.append((jerk * np.array([.012, .012, .01, .012, .008, .014, .014])).ravel())
            r.append((np.maximum(0, np.abs(np.diff(j, axis=0)) - 32) * .05).ravel())  # no joint whips round
            if self.part == STRIKE:  # nothing heavy stops at once: from the blow on, the weapon's far end slows down little by little
                end = point(b, RHELD, f.tip if self.m.get('armed', True) else (0, 0, 0)); begins = int(f.weapon.hit[0]) + 1
                r.append(((end[2:] - 2 * end[1:-1] + end[:-2])[begins:] * self.m.get('heavy', .016)).ravel())
            if self.part == STRIKE and self.m.get('cuts', True):  # it cuts with its edge, not with its flat, from before it strikes until it has lost its speed
                across, along, fast = leads(f, b, L / (n - 1)); first, last = int(f.weapon.hit[0]) - 3, min(int(f.weapon.hit[1]), int(f.weapon.hit[0]) + 5)
                much = np.clip((fast - .2) / .3, 0, 1); much[:max(first, 0)] = 0; much[last + 7:] = 0; much[max(first + 2, 0):last + 1] *= 2.
                r.append(across * much * 1.6); r.append(np.maximum(0, .3 - along) * much * 1.6)
            if self.hands == 1 or f.weapon.index in (60, 61):  # the left hand is on it: how far it had to slide
                hp = point(b, LHAND, PALM[LHAND]); stance = f.play(self.part, 0., 1., 1)[0]
                at = (point(stance, LHAND, PALM[LHAND]) - stance[:, RHELD, 3, :3]) @ stance[0, RHELD, :3, :3].T
                want = np.repeat(at, n, 0); want[:, :2] = f.middle if f.radius > 0 else want[:, :2]; want[:, 2] -= p[:, AT['left_slide']]
                gap = np.linalg.norm(np.einsum('fj,fjk->fk', want, b[:, RHELD, :3, :3]) + b[:, RHELD, 3, :3] - hp, axis=1)
                r.append(gap * .12)
            if self.hands < 2 and self.m.get('armed', True):
                spec = M.SHAPES.get(f.weapon.number, M.SHAPE)
                inside = clearances(b, f.tip, spec[0], spec[1], self.hands, spec[2])
            else:
                inside = clearances(b, None, 0, 0, self.hands)
            depth = np.array([np.maximum(0, d + .8) for _, d in inside])
            r.append((depth * away * .22).ravel())
            if full: worst.append((f, n, L, b, j, p, inside, over * away[:, None, None]))
        return (np.concatenate(r), worst) if full else np.concatenate(r)

    def solve(self, start=None, rounds=60):
        n = len(self.free)
        x = np.tile(self.easy, (len(self.keys), 1)) if start is None or np.shape(start) != (len(self.keys), n) else np.array(start, float)
        x, cost = least_squares(self.lines, x.ravel(), rounds)
        return self.begun(x), cost

    def edges(self, f, b, step):
        """degrees off its edge, from two frames before it strikes to seven after it has, for as long as it is fast"""
        if self.part != STRIKE or not self.m.get('cuts', True): return ''
        across, along, fast = leads(f, b, step); first, last = int(f.weapon.hit[0]), min(int(f.weapon.hit[1]), int(f.weapon.hit[0]) + 5)
        return '  | off edge ' + ' '.join(f'{d:.0f}' if v > .3 else '.' for d, v in list(zip(np.degrees(np.arctan2(np.abs(across), along)), fast))[first - 2:last + 8])

    def report(self, x):
        few, self.figures = self.figures, [Figure(Weapon(w)) for w in self.m['weapons']]
        _, worst = self.lines(x.ravel(), True); out = [f'{self.name}:']; self.figures = few
        for f, n, L, b, j, p, inside, over in worst:
            deep = sorted(((d.max(), name, int(d.argmax())) for name, d in inside), reverse=True)[:4]
            o = over.reshape(n, 14).max(0); names = [s[0] + '.' + q for s in OWN for q in JOINTS]
            speed = np.abs(np.diff(j, axis=0)).reshape(n - 1, 14)
            out.append(f'  w{f.weapon.index:<2} st{f.weapon.stance:<2} {L:4.1f}f  inside ' + ', '.join(f'{d:.1f} {m}@{i}' for d, m, i in deep if d > 0) +
                       '  | past limits ' + ', '.join(f'{names[i]} {o[i]:.0f}' for i in np.argsort(-o)[:4] if o[i] > 1) + f'  | fastest {speed.max():.0f} {names[speed.max(0).argmax()]}@{speed.max(1).argmax()}' + self.edges(f, b, L / (n - 1)))
        f = self.figures[0]; f.set(self.part, self.m['settles'], self.table(x)); offs = []
        for i, k in enumerate(self.keys):
            b = f.play(self.part, f.when(i + (self.part != LOOSE), self.part), 1., 1)[0]; mid = (b[0, RSHO, 3, :3] + b[0, LSHO, 3, :3]) / 2; t = f'{k["when"]}:'
            if 'hand' in k: d = figure_way((1, 1, 1)) * (point(b, RHAND, PALM[RHAND])[0] - mid) - np.array(k['hand']); t += ' hand ' + ' '.join(f'{v:+.0f}' for v in d)
            if 'blade' in k: w = -figure_way((1, 1, 1)) * b[0, RHELD, 2, :3]; t += f' blade {np.degrees(np.arccos(np.clip(w @ unit(np.array(k["blade"], float)), -1, 1))):.0f}deg ({w[0]:.1f} {w[1]:.1f} {w[2]:.1f})'
            offs.append(t)
        out.append('  off: ' + ' | '.join(offs))
        return '\n'.join(out)

def one(name):
    kept = json.load(open(KEPT)) if os.path.exists(KEPT) else {}
    aim = kept.get(name.replace('loose', 'aim')) if 'loose' in name else None
    s = Solver(name, None if aim is None else np.array(aim[-1])); x, cost = (np.array(kept[name]), 0) if '--report' in sys.argv else s.solve(kept.get(name) if '--afresh' not in sys.argv else None)
    return name, x, cost, s.report(x)

if __name__ == '__main__':
    names = [a for a in sys.argv[1:] if a[0] != '-'] or list(M.MOTIONS)
    for group in ([n for n in names if 'loose' not in n], [n for n in names if 'loose' in n]):
        if not group: continue
        with ProcessPoolExecutor(min(14, len(group))) as pool: done = list(pool.map(one, group))
        kept = json.load(open(KEPT)) if os.path.exists(KEPT) else {}
        for name, x, cost, text in done:
            kept[name] = np.round(x, 1).tolist(); print(f'{text}   cost {cost:.2f}')
        json.dump({k: kept[k] for k in kept if k in M.MOTIONS}, open(KEPT, 'w'), indent=0)
    import table; table.write(kept)
