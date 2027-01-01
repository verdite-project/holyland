"""motions.py: the co-op figure's motions, as solve.py takes them.

Ways and places are (to its right, up, ahead), the figure's own lengths (its arm is 65 from shoulder to palm), places from the middle of its
shoulders. A turn is (yaw to its right, pitch forwards, roll to its left) in degrees; weight is how far the hips go (left, down,
ahead); a foot is (ahead, left, yaw, heel up). `when`: 0 it begins, 1 it strikes, 2 it has struck, 3 it is back in its stance.

A blow does not end where it strikes. The weapon goes on, and the body with it, for as long as so much weight takes to run
out, and is then brought back by a way that is easy on the arms, not by the way it came. `settles` is how many frames all that takes."""
from kit import AIM, LOOSE
import math

def key(when, **k):
    return dict(when=when, **k)

def by_chest(when, **k):
    """A key whose ways and places are the turned chest's: hands that stay before it are where both arms reach"""
    yaw = math.radians(k['chest'][0]); s, c = math.sin(yaw), math.cos(yaw)
    if 'arc' in k: k.update({n: tuple((v[0] * c - v[2] * s, v[1], v[2] * c + v[0] * s)) for n, v in arc(*k.pop('arc')).items()})  # (the world's, whatever the chest does)
    for name in ('hand', 'left', 'blade', 'edge', 'elbow', 'left_elbow'):
        if name in k:
            right, up, ahead = k[name]; k[name] = (right * c + ahead * s, up, ahead * c - right * s)
    return dict(when=when, **k)

def arc(ahead, on, degrees):
    """Where a blade is, and the way its edge goes, this far through a blow that is all in one plane: at 0 it points `ahead`, at 90 `on`. A
    blow whose blade leaves the plane that it goes round in strikes with the flat"""
    size = lambda v: math.sqrt(sum(x * x for x in v)); a = [x / size(ahead) for x in ahead]
    along = sum(x * y for x, y in zip(a, on)); b = [y - along * x for x, y in zip(a, on)]; b = [x / size(b) for x in b]
    c, d = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    return dict(blade=tuple(c * x + d * y for x, y in zip(a, b)), edge=tuple(c * y - d * x for x, y in zip(a, b)))

def strike(settles, keys, **m):
    """A blow. Keys after it say so many frames after it, as -frames"""
    return dict(settles=settles, keys=[{'sure': .7, **k, 'when': 2 - k['when'] / settles} if k['when'] < 0 else k for k in keys], **m)

# butt (z), half as broad as it is, and for one with a broad end how far that goes along the edge
SHAPE = (14., 2.5, None)
SHAPES = {1018: (20., 2.5, (-39, 45)), 1042: (20., 3., (-40, 26)), 1025: (20., 2.5, (-13, 24)), 1024: (20., 2.5, (-13, 24)), 1026: (20., 2.5, (-2, 36)), 1013: (28., 3., None), 1039: (28., 3., None),
          1015: (24., 3., None), 1032: (9., 2., None), 1006: (28., 4., None), 1021: (14., 4., None), 1022: (14., 9., None)}

MOTIONS = {}

DOWN_LEFT = ((.2, .5, .84), (-.78, -.55, .3))
MOTIONS['cut'] = strike(27, about='One hand, from over the right shoulder down to the left and on past the hip; the right foot passes the left with it',
    weapons=[1, 5, 7, 11, 36, 37, 39, 41, 43, 45, 46, 47, 49], solve=[1, 11, 36, 45], keys=[
    key(.34, hips=(16, -1, 0), chest=(26, -3, -2), weight=(-2, 2, -4), right_foot=(0, 0, 8, 0), hand=(27, 2, 20), blade=(.25, .95, -.05), left=(-22, -18, 26)),
    key(.68, hips=(28, -4, 0), chest=(46, -9, -5), weight=(-3, 4, -8), right_foot=(0, 0, 14, 0), hand=(30, 24, -2), blade=(.05, .5, -.87), elbow=(.75, .35, .2), left=(-14, -6, 38)),
    key(.89, hips=(2, 2, 0), chest=(18, 1, -4), weight=(0, 5, 6), right_foot=(20, 0, 6, 0), hand=(26, 27, 20), blade=(.15, .95, -.2), left=(-26, -22, 22)),
    by_chest(1.25, hips=(-20, 7, 0), chest=(-16, 13, 2), weight=(0, 9, 17), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 20), hand=(12, 0, 60), arc=(*DOWN_LEFT, 0), left=(-38, -36, 8)),
    by_chest(2, hips=(-32, 10, 0), chest=(-42, 20, 5), weight=(1, 11, 21), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 34), hand=(4, -28, 50), arc=(*DOWN_LEFT, 50), left=(-46, -28, -12), left_elbow=(-.6, -.78, -.15)),
    by_chest(-3, hips=(-37, 11, 0), chest=(-54, 23, 6), weight=(1, 13, 22), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 38), hand=(-8, -38, 38), arc=(*DOWN_LEFT, 88), left=(-46, -24, -20), left_elbow=(-.6, -.78, -.15)),
    by_chest(-8, hips=(-40, 10, 0), chest=(-60, 22, 6), weight=(1, 13, 20), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 38), hand=(-13, -38, 30), arc=(*DOWN_LEFT, 108), left=(-46, -28, -20), left_elbow=(-.6, -.78, -.15)),
    by_chest(-17, hips=(-14, 5, 0), chest=(-20, 11, 2), weight=(0, 8, 12), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 14), hand=(8, -48, 34), blade=(-.55, -.35, .75), left=(-38, -46, -6)),
])

DOWN_RIGHT = ((-.2, .5, .84), (.78, -.55, .3))
MOTIONS['cut_back'] = strike(25, about="One hand, from over the left shoulder down to the right and on behind: the knights' swords",
    weapons=[14, 18], keys=[
    key(.3, hips=(4, 0, 0), chest=(4, -2, 0), weight=(0, 2, -3), hand=(16, 10, 32), blade=(-.15, .97, -.1), left=(-26, -28, 18)),
    key(.66, hips=(-14, -3, 0), chest=(-32, -7, 4), weight=(2, 4, -8), left_foot=(0, 0, -10, 0), hand=(0, 26, 24), blade=(-.35, .5, -.8), left=(-34, -38, 12)),
    key(.88, hips=(-8, 2, 0), chest=(-16, 1, 2), weight=(0, 6, 5), right_foot=(18, 0, 0, 0), hand=(6, 27, 34), blade=(-.25, .95, -.15), left=(-38, -40, 10)),
    by_chest(1.2, hips=(4, 7, 0), chest=(6, 12, -2), weight=(-1, 9, 15), right_foot=(34, 0, 4, 0), left_foot=(0, 0, 0, 16), hand=(18, 2, 58), arc=(*DOWN_RIGHT, 0), left=(-42, -38, 10)),
    by_chest(2, hips=(16, 9, 0), chest=(30, 17, -5), weight=(-2, 11, 18), right_foot=(34, 0, 8, 0), left_foot=(0, 0, 0, 26), hand=(18, -30, 48), arc=(*DOWN_RIGHT, 50), left=(-42, -36, 18)),
    by_chest(-3, hips=(22, 9, 0), chest=(42, 18, -6), weight=(-2, 12, 18), right_foot=(34, 0, 8, 0), left_foot=(0, 0, 0, 28), hand=(28, -42, 28), arc=(*DOWN_RIGHT, 88), left=(-42, -36, 20)),
    by_chest(-8, hips=(24, 8, 0), chest=(47, 16, -6), weight=(-2, 12, 16), right_foot=(34, 0, 8, 0), left_foot=(0, 0, 0, 26), hand=(32, -44, 8), arc=(*DOWN_RIGHT, 108), left=(-42, -38, 20)),
    by_chest(-16, hips=(10, 4, 0), chest=(20, 8, -2), weight=(0, 7, 9), right_foot=(34, 0, 4, 0), left_foot=(0, 0, 0, 10), hand=(32, -54, -2), blade=(.5, -.5, .7), left=(-36, -52, 10)),
])

OUT_RIGHT = ((-.3, .1, .95), (.95, -.05, .3))
MOTIONS['backhand'] = strike(25, about='One hand, level, from the left shoulder out to the right, until the arm is open',
    weapons=[19, 42, 44], keys=[
    key(.3, hips=(-4, 1, 0), chest=(-8, 2, 0), weight=(1, 3, -2), hand=(8, -10, 38), blade=(-.45, .8, .35), left=(-20, -22, 24)),
    key(.66, hips=(-26, 2, 0), chest=(-46, 6, 3), weight=(3, 7, -6), left_foot=(0, 0, -14, 0), hand=(-14, -2, 30), blade=(-.55, .35, -.75), left=(-20, -32, 10)),
    key(.88, hips=(-12, 4, 0), chest=(-26, 6, 2), weight=(2, 8, 4), right_foot=(16, 0, 0, 0), left_foot=(0, 0, -14, 0), hand=(0, -2, 46), blade=(-.95, .2, -.2), left=(-34, -38, 14)),
    by_chest(1.2, hips=(6, 6, 0), chest=(2, 7, 0), weight=(0, 9, 13), right_foot=(32, 0, 6, 0), left_foot=(0, 0, -10, 12), hand=(20, -2, 60), arc=(*OUT_RIGHT, 0), left=(-42, -36, 10)),
    by_chest(2, hips=(20, 6, 0), chest=(32, 6, -3), weight=(-2, 9, 14), right_foot=(32, 0, 12, 0), left_foot=(0, 0, 0, 20), hand=(32, -2, 52), arc=(*OUT_RIGHT, 52), left=(-43, -34, 18), elbow=(.75, -.5, .45)),
    by_chest(-3, hips=(29, 6, 0), chest=(48, 5, -4), weight=(-2, 9, 13), right_foot=(32, 0, 12, 0), left_foot=(0, 0, 0, 22), hand=(46, -10, 34), arc=(*OUT_RIGHT, 92), left=(-44, -34, 20), elbow=(.85, -.5, .15)),
    by_chest(-8, hips=(32, 5, 0), chest=(55, 4, -4), weight=(-2, 9, 11), right_foot=(32, 0, 12, 0), left_foot=(0, 0, 0, 20), hand=(47, -18, 20), arc=(*OUT_RIGHT, 112), left=(-43, -36, 20), elbow=(.8, -.6, 0)),
    by_chest(-16, hips=(12, 3, 0), chest=(20, 4, -1), weight=(0, 6, 7), right_foot=(32, 0, 6, 0), left_foot=(0, 0, 0, 8), hand=(40, -42, 8), blade=(.55, -.35, .75), left=(-36, -52, 10)),
])

ROUND_LEFT = ((.6, .1, .8), (-.8, -.02, .6))
MOTIONS['cut_level'] = strike(35, about='One hand, level, from the right to the left: the broad swords, whose weight takes the whole body round and the blade behind the left shoulder',
    weapons=[24, 26], keys=[
    key(.32, hips=(16, 0, 0), chest=(26, 0, 0), weight=(-2, 3, -4), right_foot=(0, 0, 10, 0), hand=(42, -18, 14), blade=(.6, .75, .2), left=(-18, -14, 30)),
    key(.7, hips=(34, 1, 0), chest=(56, 2, -2), weight=(-4, 6, -8), right_foot=(0, 0, 18, 0), hand=(46, 2, -12), blade=(.4, .5, -.77), left=(-8, -6, 40)),
    key(.89, hips=(12, 4, 0), chest=(38, 5, -1), weight=(0, 8, 4), left_foot=(12, 0, -4, 0), right_foot=(0, 0, 8, 12), hand=(48, 0, 12), blade=(.75, .25, -.6), left=(-20, -12, 30)),
    by_chest(1.2, hips=(-14, 6, 0), chest=(2, 8, 1), weight=(1, 10, 11), left_foot=(18, 0, -8, 0), right_foot=(0, 0, -18, 34), hand=(24, -2, 56), arc=(*ROUND_LEFT, 0), left=(-38, -32, 14)),
    by_chest(2, hips=(-36, 7, 0), chest=(-38, 9, 4), weight=(2, 10, 14), left_foot=(18, 0, -10, 0), right_foot=(0, 0, -32, 46), hand=(2, -4, 58), arc=(*ROUND_LEFT, 78), left=(-44, -36, 4)),
    by_chest(-4, hips=(-48, 7, 0), chest=(-62, 9, 5), weight=(3, 11, 15), left_foot=(18, 0, -10, 0), right_foot=(0, 0, -38, 52), hand=(-13, 4, 42), arc=(*ROUND_LEFT, 135), left=(-40, -44, 2)),
    by_chest(-10, hips=(-54, 6, 0), chest=(-74, 8, 5), weight=(3, 11, 14), left_foot=(18, 0, -10, 0), right_foot=(0, 0, -40, 54), hand=(-18, 5, 34), arc=(*ROUND_LEFT, 160), left=(-40, -46, 2)),
    by_chest(-19, hips=(-34, 5, 0), chest=(-42, 9, 4), weight=(2, 10, 11), left_foot=(18, 0, -8, 0), right_foot=(0, 0, -26, 34), hand=(-8, -32, 36), blade=(-.85, -.45, .3), left=(-38, -52, -4)),
    by_chest(-27, hips=(-8, 2, 0), chest=(-6, 7, 1), weight=(0, 6, 6), left_foot=(18, 0, -4, 0), right_foot=(0, 0, -6, 10), hand=(16, -52, 22), blade=(-.1, -.6, .8), left=(-34, -56, 4)),
])

MOTIONS['thrust'] = strike(26, about="One hand, a lunge: the rapiers",
    weapons=[8, 38], cuts=False, keys=[
    key(.62, hips=(24, 1, 0), chest=(40, 0, 0), weight=(-2, 6, -10), right_foot=(0, 0, 10, 0), hand=(30, -18, 4), blade=(-.16, .06, .98), elbow=(.35, -.5, -.8), left=(-16, -4, 36)),
    key(.84, hips=(4, 5, 0), chest=(12, 6, 0), weight=(-1, 9, 8), right_foot=(26, 0, 4, 0), hand=(22, -10, 34), blade=(-.1, .05, 1), left=(-28, -14, 14)),
    key(1.2, hips=(-20, 9, 0), chest=(-36, 14, 0), weight=(0, 14, 23), right_foot=(50, 0, 0, 0), left_foot=(0, 0, 14, 10), hand=(6, 0, 70), blade=(-.03, .05, 1), left=(-33, -10, -26)),
    key(2, hips=(-26, 10, 0), chest=(-47, 16, 0), weight=(0, 17, 28), right_foot=(50, 0, 0, 0), left_foot=(0, 0, 14, 16), hand=(3, 0, 75), blade=(-.03, .05, 1), left=(-32, -12, -36)),
    key(-4, hips=(-27, 11, 0), chest=(-49, 18, 0), weight=(0, 20, 30), right_foot=(50, 0, 0, 0), left_foot=(0, 0, 14, 20), hand=(3, -3, 75), blade=(-.05, .0, 1), left=(-32, -16, -36)),
    key(-13, hips=(-8, 6, 0), chest=(-12, 9, 0), weight=(0, 11, 15), right_foot=(50, 0, 0, 0), left_foot=(0, 0, 8, 4), hand=(18, -20, 48), blade=(-.05, .0, 1), left=(-32, -32, -6)),
])

MOTIONS['sweep'] = strike(38, about='Two hands, level, from the right to the left, the hips round before the blade, which goes on behind the back and comes home over the head',
    weapons=[27, 30], keys=[
    by_chest(.3, hips=(16, 0, 0), chest=(26, 0, 0), weight=(-2, 4, -4), right_foot=(0, 0, 12, 0), hand=(20, -30, 26), blade=(.75, .25, -.6)),
    by_chest(.68, hips=(34, 1, 0), chest=(56, 2, -2), weight=(-4, 7, -9), right_foot=(0, 0, 20, 0), hand=(14, -12, 28), blade=(.55, .4, -.73), elbow=(.85, -.45, .1), left_elbow=(.35, -.55, .75)),
    by_chest(.88, hips=(16, 4, 0), chest=(44, 5, -1), weight=(0, 9, 3), left_foot=(14, 0, -4, 0), right_foot=(0, 0, 8, 12), hand=(13, -20, 36), blade=(.8, .2, -.55), left_elbow=(-.1, -.85, .5), elbow_sure=2.5),
    by_chest(1.2, hips=(-12, 6, 0), chest=(4, 9, 1), weight=(1, 11, 11), left_foot=(20, 0, -8, 0), right_foot=(0, 0, -16, 32), hand=(7, -23, 51), blade=(.65, .08, .75), edge=(-.7, 0, .7), edge_sure=.6, left_elbow=(-.35, -.9, .3), elbow_sure=2.5),
    by_chest(2, hips=(-36, 7, 0), chest=(-40, 10, 4), weight=(2, 12, 14), left_foot=(20, 0, -10, 0), right_foot=(0, 0, -34, 48), hand=(1, -22, 50), blade=(-.4, .02, .92), edge=(-.9, 0, -.4), left_elbow=(-.35, -.9, .2)),
    by_chest(-4, hips=(-48, 7, 0), chest=(-64, 10, 5), weight=(3, 12, 14), left_foot=(20, 0, -10, 0), right_foot=(0, 0, -40, 54), hand=(-5, -24, 42), blade=(-.97, .12, .2), left_elbow=(-.45, -.9, -.1), elbow=(-.1, -.65, .75)),
    by_chest(-10, hips=(-50, 5, 0), chest=(-72, 6, 5), weight=(3, 10, 12), left_foot=(20, 0, -10, 0), right_foot=(0, 0, -40, 52), hand=(-9, -20, 36), blade=(-.88, .35, -.3), left_elbow=(-.55, -.85, -.1), elbow=(-.1, -.55, .8)),
    by_chest(-19, hips=(-24, 0, 0), chest=(-34, -2, 1), weight=(0, 6, 5), left_foot=(20, 0, -6, 0), right_foot=(0, 0, -20, 24), hand=(5, 17, 33), blade=(-.25, .6, -.75), elbow=(.6, .2, .75), left_elbow=(-.35, -.2, .9)),
    by_chest(-28, hips=(4, 0, 0), chest=(10, 0, 0), weight=(0, 5, 2), left_foot=(8, 0, 0, 0), right_foot=(0, 0, 0, 0), hand=(22, -10, 22), blade=(.6, .3, -.75)),
])

HIGH_LEFT = ((.2, .45, .87), (-.85, -.4, .3))
MOTIONS['great'] = strike(40, about='Two hands, from high over the right shoulder down to the left, with a step, and on until the point is behind: the great swords',
    weapons=[31], keys=[
    by_chest(.26, hips=(10, 0, 0), chest=(16, 0, 0), weight=(-1, 4, -4), right_foot=(0, 0, 8, 0), hand=(14, -16, 34), blade=(.25, .95, .1)),
    by_chest(.56, hips=(22, -3, 0), chest=(38, -6, -3), weight=(-2, 3, -9), right_foot=(0, 0, 14, 0), hand=(13, 14, 24), blade=(.35, .65, -.67), elbow=(.8, -.1, .5), left_elbow=(.5, .0, .85)),
    by_chest(.82, hips=(28, -5, 0), chest=(46, -9, -4), weight=(-2, 6, -10), right_foot=(0, 0, 14, 0), hand=(13, 21, 18), blade=(.35, .35, -.87), elbow=(.8, .2, .5), left_elbow=(.5, .2, .85)),
    by_chest(.93, hips=(8, 3, 0), chest=(26, 1, -2), weight=(0, 8, 5), right_foot=(20, 0, 4, 0), hand=(9, 23, 32), blade=(.2, .8, -.55)),
    by_chest(1.3, hips=(-16, 10, 0), chest=(-10, 17, 2), weight=(0, 13, 18), right_foot=(40, 0, 0, 0), left_foot=(0, 0, 0, 24), hand=(5, 0, 54), arc=(*HIGH_LEFT, 0)),
    by_chest(2, hips=(-32, 13, 0), chest=(-36, 27, 5), weight=(0, 17, 21), right_foot=(40, 0, 0, 0), left_foot=(0, 0, 0, 36), hand=(2, -28, 48), arc=(*HIGH_LEFT, 55)),
    by_chest(-4, hips=(-40, 14, 0), chest=(-54, 31, 6), weight=(1, 20, 22), right_foot=(40, 0, 0, 0), left_foot=(0, 0, 0, 42), hand=(-6, -34, 38), arc=(*HIGH_LEFT, 95), left_elbow=(-.5, -.8, -.2)),
    by_chest(-11, hips=(-44, 12, 0), chest=(-62, 28, 6), weight=(1, 20, 19), right_foot=(40, 0, 0, 0), left_foot=(0, 0, 0, 42), hand=(-12, -32, 28), arc=(*HIGH_LEFT, 118), left_elbow=(-.6, -.7, -.4)),
    by_chest(-21, hips=(-24, 9, 0), chest=(-30, 19, 3), weight=(0, 15, 14), right_foot=(40, 0, 0, 0), left_foot=(0, 0, 0, 22), hand=(-2, -38, 38), blade=(-.75, .05, .65)),
    by_chest(-31, hips=(-2, 3, 0), chest=(-2, 7, 0), weight=(0, 8, 5), right_foot=(20, 0, 0, 0), hand=(10, -34, 38), blade=(.05, .7, .7)),
])

MOTIONS['straight'] = strike(27, about='Two hands, straight down from over the head to the knee, the right foot stamping ahead: the katanas',
    weapons=[33, 34, 35], solve=[33, 35], keys=[
    key(.3, hips=(8, 0, 0), chest=(8, -2, 0), weight=(0, 2, -3), hand=(6, -4, 42), blade=(0, .9, .4)),
    key(.62, hips=(8, -4, 0), chest=(8, -9, 0), weight=(0, 2, -7), hand=(5, 30, 24), blade=(.02, .65, -.76)),
    key(.86, hips=(2, 0, 0), chest=(4, -4, 0), weight=(0, 5, 6), right_foot=(22, 0, 0, 0), hand=(4, 31, 32), blade=(0, .93, -.35)),
    key(1.2, hips=(-8, 7, 0), chest=(-6, 13, 0), weight=(0, 9, 19), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 26), hand=(3, 2, 58), blade=(0, .38, .92), edge=(0, -.9, .4)),
    key(2, hips=(-9, 10, 0), chest=(-9, 20, 0), weight=(0, 13, 21), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 32), hand=(1, -26, 50), blade=(-.03, -.15, .98), edge=(0, -1, -.1)),
    key(-4, hips=(-10, 12, 0), chest=(-10, 26, 0), weight=(0, 17, 22), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 36), hand=(0, -42, 42), blade=(-.05, -.5, .86)),
    key(-9, hips=(-10, 12, 0), chest=(-10, 26, 0), weight=(0, 17, 20), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 34), hand=(0, -45, 38), blade=(-.05, -.55, .83)),
    key(-18, hips=(-2, 5, 0), chest=(-2, 11, 0), weight=(0, 9, 11), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 12), hand=(9, -36, 36), blade=(0, .35, .93)),
])

MOTIONS['axe'] = strike(38, about='Two hands on a long haft, from high on the right down across to the left and round; the right hand slides down it into the blow and back after it',
    weapons=[52, 54, 55], solve=[52, 55], keys=[
    key(.32, hips=(16, 0, 0), chest=(28, 0, 0), weight=(-2, 3, -4), right_foot=(0, 0, 10, 0), hand=(34, -4, 18), blade=(.4, .9, 0)),
    key(.64, hips=(34, -3, 0), chest=(54, -6, -4), weight=(-4, 5, -10), right_foot=(0, 0, 18, 0), hand=(36, 16, 2), blade=(.3, .8, -.5)),
    key(.87, hips=(12, 3, 0), chest=(30, 2, -2), weight=(0, 8, 4), left_foot=(14, 0, -4, 0), right_foot=(0, 0, 8, 12), hand=(28, 16, 26), blade=(.25, .95, .0), right_slide=16),
    by_chest(1.2, hips=(-20, 9, 0), chest=(-8, 16, 2), weight=(1, 12, 12), left_foot=(20, 0, -8, 0), right_foot=(0, 0, -18, 36), hand=(8, -6, 54), arc=(*HIGH_LEFT, 0), right_slide=34),
    by_chest(2, hips=(-36, 14, 0), chest=(-36, 28, 4), weight=(2, 18, 15), left_foot=(22, 0, -8, 0), right_foot=(0, 0, -28, 50), hand=(4, -34, 46), arc=(*HIGH_LEFT, 50), right_slide=40, sure=1.3),
    by_chest(-4, hips=(-46, 14, 0), chest=(-56, 30, 5), weight=(3, 20, 15), left_foot=(22, 0, -8, 0), right_foot=(0, 0, -36, 54), hand=(-6, -36, 38), arc=(*HIGH_LEFT, 92), right_slide=40, left_elbow=(-.6, -.7, -.3)),
    by_chest(-11, hips=(-50, 11, 0), chest=(-66, 24, 5), weight=(3, 18, 13), left_foot=(22, 0, -8, 0), right_foot=(0, 0, -38, 52), hand=(-10, -32, 32), arc=(*HIGH_LEFT, 112), right_slide=36, left_elbow=(-.6, -.7, -.4)),
    by_chest(-21, hips=(-26, 7, 0), chest=(-32, 15, 3), weight=(1, 13, 8), left_foot=(22, 0, -8, 0), right_foot=(0, 0, -20, 30), hand=(0, -26, 42), blade=(-.7, .25, .65), right_slide=26),
    by_chest(-30, hips=(0, 2, 0), chest=(2, 5, 0), weight=(0, 6, 1), left_foot=(12, 0, -4, 0), right_foot=(0, 0, 0, 4), hand=(20, -16, 36), blade=(.2, .93, .25), right_slide=10),
])

MOTIONS['slam'] = strike(44, about='Two hands, straight down onto the ground with all the weight, where it lies until it is heaved up again: the pickaxes and Earthquake',
    weapons=[3, 40], keys=[
    key(.28, hips=(10, 0, 0), chest=(16, -2, 0), weight=(0, 4, -3), right_foot=(0, 0, 6, 0), hand=(18, -2, 42), blade=(.35, .9, -.2), right_slide=8),
    key(.56, hips=(10, -6, 0), chest=(14, -10, -2), weight=(0, 2, -8), right_foot=(0, 0, 6, 0), hand=(12, 28, 22), blade=(.05, .8, -.6), right_slide=20, elbow=(.7, .3, .65)),
    key(.8, hips=(8, -8, 0), chest=(12, -13, -2), weight=(0, 3, -9), right_foot=(0, 0, 6, 0), left_foot=(8, 0, 0, 0), hand=(9, 31, 17), blade=(.05, .65, -.75), right_slide=26, elbow=(.7, .4, .6)),
    key(.91, hips=(2, 4, 0), chest=(4, 4, 0), weight=(0, 9, 4), right_foot=(0, 0, 4, 14), left_foot=(22, 0, 0, 0), hand=(5, 30, 34), blade=(0, .97, -.1), right_slide=34),
    key(1.15, hips=(-8, 15, 0), chest=(-6, 30, 0), weight=(0, 20, 13), right_foot=(0, 0, 2, 40), left_foot=(26, 0, 0, 0), hand=(2, -10, 54), blade=(0, .05, 1), edge=(0, -1, .1), right_slide=38),
    key(1.9, hips=(-10, 20, 0), chest=(-8, 42, 0), weight=(0, 26, 15), right_foot=(0, 0, 0, 48), left_foot=(26, 0, 0, 0), hand=(0, -46, 40), blade=(0, -.5, .86), edge=(0, -.9, -.4), right_slide=38, sure=1.6),
    key(-4, hips=(-10, 21, 0), chest=(-8, 45, 0), weight=(0, 28, 15), right_foot=(0, 0, 0, 48), left_foot=(26, 0, 0, 0), hand=(0, -44, 40), blade=(0, -.45, .89), right_slide=38, sure=1.4),
    key(-12, hips=(-8, 20, 0), chest=(-6, 42, 0), weight=(0, 27, 13), right_foot=(0, 0, 0, 46), left_foot=(26, 0, 0, 0), hand=(0, -46, 39), blade=(0, -.48, .88), right_slide=36, sure=1.4),
    key(-24, hips=(-2, 11, 0), chest=(0, 22, 0), weight=(0, 17, 5), right_foot=(0, 0, 2, 26), left_foot=(26, 0, 0, 0), hand=(10, -24, 48), blade=(.15, .45, .87), right_slide=26),
    key(-34, hips=(4, 3, 0), chest=(8, 7, 0), weight=(0, 8, 1), right_foot=(0, 0, 4, 4), left_foot=(6, 0, 0, 0), hand=(21, -10, 44), blade=(.45, .87, .15), right_slide=12),
])

MOTIONS['punch'] = strike(26, about='The right fist straight out, off the back foot; the left one guards',
    weapons=[0], armed=False, cuts=False, keys=[
    key(.38, hips=(16, 3, 0), chest=(24, 6, 0), weight=(-1, 6, -3), right_foot=(0, 0, 10, 0), hand=(14, -2, 24), thumb=(-.5, .8, -.3), elbow=(.3, -.9, .1), left=(-9, 4, 32), left_thumb=(.5, .8, -.3), left_elbow=(-.2, -.8, .5)),
    key(.7, hips=(32, 3, 0), chest=(48, 5, 0), weight=(-3, 9, -8), right_foot=(0, 0, 16, 0), hand=(16, -6, 12), thumb=(-.5, .8, -.2), elbow=(.5, -.8, -.4), left=(-6, 6, 38), left_thumb=(.5, .8, -.3), left_elbow=(-.1, -.7, .7)),
    key(1.1, hips=(-26, 9, 0), chest=(-40, 14, 3), weight=(1, 12, 12), left_foot=(18, 0, -4, 0), right_foot=(0, 0, -28, 44), hand=(5, 4, 66), thumb=(-.9, .4, 0), left=(-13, 2, 22), left_thumb=(.4, .8, -.3), left_elbow=(-.5, -.85, 0)),
    key(2, hips=(-35, 10, 0), chest=(-56, 17, 3), weight=(1, 13, 16), left_foot=(18, 0, -4, 0), right_foot=(0, 0, -34, 50), hand=(0, 3, 73), thumb=(-.95, .3, 0), left=(-13, 2, 22), left_thumb=(.4, .8, -.3), left_elbow=(-.5, -.85, 0)),
    key(-5, hips=(-28, 9, 0), chest=(-44, 15, 2), weight=(1, 13, 14), left_foot=(18, 0, -4, 0), right_foot=(0, 0, -28, 40), hand=(2, -2, 58), thumb=(-.8, .6, -.1), left=(-12, 2, 24), left_thumb=(.5, .8, -.3), left_elbow=(-.4, -.85, .2)),
    key(-13, hips=(-4, 5, 0), chest=(-2, 9, 0), weight=(0, 8, 5), left_foot=(18, 0, -4, 0), right_foot=(0, 0, -4, 10), hand=(14, -2, 30), thumb=(-.5, .8, -.3), elbow=(.3, -.9, .2), left=(-12, -2, 30), left_thumb=(.5, .8, -.3), left_elbow=(-.3, -.8, .4)),
])

DRAWN = dict(hips=(44, -2, 0), chest=(72, -3, 0), weight=(-2, 5, -1), left_foot=(12, 0, 6, 0), right_foot=(0, 0, 34, 0), left=(-3, 3, 76), left_thumb=(.1, 1, 0), draw=1)
MOTIONS['bow_aim'] = dict(about='A bow: side on, the arrow laid on, then the bow pushed out as the string comes back to the cheek', part=AIM, settles=0,
    weapons=[57, 59, 62], solve=[57], armed=False, keys=[
    key(.34, hips=(24, 0, 0), chest=(34, 2, 0), weight=(-1, 3, -2), left_foot=(12, 0, 6, 0), hand=(-2, -12, 36), thumb=(-.2, 1, 0), left=(-6, -12, 50), left_thumb=(.2, 1, 0), draw=.8),
    key(.55, hips=(36, -1, 0), chest=(52, 0, 0), weight=(-1, 4, -2), left_foot=(12, 0, 6, 0), right_foot=(0, 0, 20, 0), hand=(1, 0, 42), thumb=(-.1, 1, 0), left=(-5, 2, 60), left_thumb=(.1, 1, 0), draw=1),
    key(1, **DRAWN, hand=(8, 7, 11), thumb=(0, 1, 0), elbow=(.25, .12, -.96)),
])
MOTIONS['bow_loose'] = dict(about='and let go: the string hand flies back past the ear', part=LOOSE,
    weapons=[57, 59, 62], solve=[57], armed=False, settles=27, keys=[
    key(0, **DRAWN, hand=(8, 7, 11), thumb=(0, 1, 0), elbow=(.25, .12, -.96)),
    key(1.1, **{**DRAWN, 'left': (-5, 1, 77), 'chest': (76, -3, 0)}, hand=(16, 8, -4), thumb=(0, 1, 0), elbow=(.2, .1, -.97)),
    key(2.04, **{**DRAWN, 'left': (-6, 0, 76), 'chest': (74, -3, 0)}, hand=(18, 4, -4), thumb=(0, 1, 0), elbow=(.2, 0, -.97)),
])

SHOULDERED = dict(hips=(22, 1, 0), chest=(34, 3, 0), weight=(-1, 5, 2), left_foot=(12, 0, 4, 0), right_foot=(0, 0, 16, 0), blade=(0, 1, 0), edge=(0, 0, 1), edge_sure=3.2, elbow=(.6, -.75, .2))
MOTIONS['crossbow_aim'] = dict(about='A crossbow: up to the shoulder, and along it', part=AIM, settles=0,
    weapons=[60], armed=False, keys=[
    key(.45, hips=(14, 1, 0), chest=(22, 2, 0), weight=(0, 3, 0), left_foot=(12, 0, 4, 0), right_foot=(0, 0, 8, 0), blade=(0, 1, .25), edge=(-.1, -.2, 1), butt=(-3, -14, 15), elbow=(.5, -.85, .1)),
    key(1, **SHOULDERED, butt=(-4, -7, 12)),
])
MOTIONS['crossbow_loose'] = dict(about='and its kick', part=LOOSE, weapons=[60], armed=False, settles=25, keys=[
    key(0, **SHOULDERED, butt=(-4, -7, 12)),
    key(1, **{**SHOULDERED, 'chest': (37, -1, 0), 'weight': (-1, 5, 0), 'blade': (0, 1, -.12), 'edge': (0, .12, 1)}, butt=(-4, -6, 10)),
    key(2, **SHOULDERED, butt=(-4, -7, 12)),
])
