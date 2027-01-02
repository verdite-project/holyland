"""motions.py: the co-op figure's motions, as solve.py takes them.

Ways and places are (to its right, up, ahead), the figure's own lengths (its arm is 65 from shoulder to palm), places from the middle of its
shoulders. A turn is (yaw to its right, pitch forwards, roll to its left) in degrees; weight is how far the hips go (left, down,
ahead); a foot is (ahead, left, yaw, heel up). `when`: 0 it begins, 1 it strikes, 2 it has struck, 3 it is back in its stance.

A blow has power by what comes before it. The weapon is raised unhurried and all but rests, cocked, for some frames; then the foot comes down,
the hips open, the chest follows and the arm last, each while the one before is already on its way, and the blade is still laid back when the
hand sets off. So it gathers speed all the way into the strike.

A blow does not end where it strikes. The weapon goes on, and the body with it, for as long as so much weight takes to run
out, and is then brought back by a way that is easy on the arms, not by the way it came. `settles` is how many frames all that takes."""
from kit import AIM, LOOSE
import math

def key(when, **k):
    return dict(when=when, **k)

def by_chest(when, **k):
    """A key whose ways and places are the turned chest's: hands that stay before it are where both arms reach"""
    yaw = math.radians(k['chest'][0]); s, c = math.sin(yaw), math.cos(yaw)
    for name in ('hand', 'left', 'blade', 'edge', 'elbow', 'left_elbow'):
        if name in k:
            right, up, ahead = k[name]; k[name] = (right * c + ahead * s, up, ahead * c - right * s)
    return dict(when=when, **k)

def strike(settles, keys, **m):
    """A blow. Keys after it say so many frames after it, as -frames"""
    return dict(settles=settles, keys=[{'sure': .7, **k, 'when': 2 - k['when'] / settles} if k['when'] < 0 else k for k in keys], **m)

# butt (z), half as broad as it is, and for one with a broad end how far that goes along the edge
SHAPE = (14., 2.5, None)
SHAPES = {1018: (20., 2.5, (-39, 45)), 1042: (20., 3., (-40, 26)), 1025: (20., 2.5, (-13, 24)), 1024: (20., 2.5, (-13, 24)), 1026: (20., 2.5, (-2, 36)), 1013: (28., 3., None), 1039: (28., 3., None),
          1015: (24., 3., None), 1032: (9., 2., None), 1006: (28., 4., None), 1021: (14., 4., None), 1022: (14., 9., None)}

MOTIONS = {}

MOTIONS['cut'] = strike(27, about='One hand, from over the right shoulder down to the left and on past the hip; the right foot passes the left with it',
    edge_on=3., weapons=[1, 5, 7, 11, 36, 37, 39, 41, 43, 45, 46, 47, 49], solve=[1, 11, 36, 45], keys=[
    by_chest(.35, hips=(16, -1, 0), chest=(26, -3, -2), weight=(-2, 2, -4), right_foot=(0, 0, 8, 0), hand=(26, -2, 28), blade=(.2, .95, 0), left=(-22, -18, 30)),
    by_chest(.61, hips=(28, -4, 0), chest=(48, -8, -4), weight=(-3, 4, -8), right_foot=(0, 0, 14, 0), hand=(32, 14, 16), blade=(.2, .6, -.75), elbow=(.8, -.05, .5), left=(-18, -14, 38)),
    by_chest(.74, hips=(28, -4, 0), chest=(53, -11, -4), weight=(-3, 6, -10), right_foot=(0, 0, 14, 0), hand=(32, 14, 16), blade=(.2, .6, -.75), elbow=(.8, -.05, .5), left=(-18, -14, 38)),
    by_chest(.94, hips=(-4, 4, 0), chest=(36, 1, -3), weight=(0, 6, 10), right_foot=(38, 0, 6, 0), hand=(26, 14, 38), blade=(.2, .9, -.35), left=(-26, -24, 26)),
    by_chest(1.25, hips=(-25, 7, 0), chest=(-12, 13, 2), weight=(0, 11, 18), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 20), hand=(14, -4, 60), blade=(.1, .5, .85), left=(-36, -34, 12)),
    by_chest(2, hips=(-36, 10, 0), chest=(-44, 22, 5), weight=(1, 14, 22), right_foot=(38, 0, 0, 0), left_foot=(0, 0, -8, 34), hand=(5, -26, 52), blade=(-.2, -.25, .95), left=(-42, -36, 2)),
    by_chest(-3, hips=(-46, 11, 0), chest=(-64, 25, 6), weight=(1, 16, 23), right_foot=(38, 0, 0, 0), left_foot=(0, 0, -14, 40), hand=(-7, -36, 40), blade=(-.45, -.55, .7), left=(-42, -36, -4)),
    by_chest(-8, hips=(-50, 10, 0), chest=(-72, 21, 6), weight=(1, 13, 20), right_foot=(38, 0, 0, 0), left_foot=(0, 0, -16, 40), hand=(-12, -40, 32), blade=(-.5, -.65, .57), left=(-41, -38, -4)),
    by_chest(-17, hips=(-20, 5, 0), chest=(-26, 11, 2), weight=(0, 8, 12), right_foot=(38, 0, 0, 0), left_foot=(0, 0, -6, 16), hand=(12, -46, 34), blade=(-.15, -.3, .94), left=(-36, -46, 2)),
])

MOTIONS['cut_back'] = strike(25, about="One hand, from over the left shoulder down to the right and on past the hip, the arm long: the knights' swords",
    weapons=[14, 18], keys=[
    by_chest(.39, hips=(-4, 0, 0), chest=(-10, -1, 0), weight=(0, 2, -3), hand=(14, -4, 38), blade=(-.15, .97, .1), left=(-28, -32, 18)),
    by_chest(.65, hips=(-22, -2, 0), chest=(-44, -5, 4), weight=(2, 4, -8), left_foot=(0, 0, -10, 0), right_foot=(0, 0, -8, 10), hand=(-6, 8, 34), blade=(-.45, .6, -.65), elbow=(-.1, -.05, 1), left=(-34, -42, 10)),
    by_chest(.78, hips=(-22, -2, 0), chest=(-48, -8, 4), weight=(2, 6, -10), left_foot=(0, 0, -10, 0), right_foot=(0, 0, -8, 10), hand=(-6, 8, 34), blade=(-.45, .6, -.65), elbow=(-.1, -.05, 1), left=(-34, -42, 10)),
    by_chest(.93, hips=(-5, 4, 0), chest=(-35, 1, 2), weight=(0, 7, 9), right_foot=(34, 0, 0, 0), hand=(4, 8, 46), blade=(-.35, .85, -.25), left=(-36, -42, 10)),
    by_chest(1.2, hips=(8, 7, 0), chest=(2, 12, -2), weight=(-1, 11, 16), right_foot=(34, 0, 4, 0), left_foot=(0, 0, 0, 16), hand=(16, -4, 61), blade=(-.05, .45, .9), left=(-38, -40, 10)),
    by_chest(2, hips=(18, 9, 0), chest=(28, 20, -5), weight=(-2, 14, 19), right_foot=(34, 0, 10, 0), left_foot=(0, 0, 4, 26), hand=(26, -28, 52), blade=(.35, -.3, .9), left=(-38, -40, 14)),
    by_chest(-3, hips=(26, 9, 0), chest=(44, 21, -6), weight=(-2, 15, 19), right_foot=(34, 0, 12, 0), left_foot=(0, 0, 8, 28), hand=(36, -42, 36), blade=(.55, -.6, .58), left=(-38, -40, 16)),
    by_chest(-8, hips=(28, 8, 0), chest=(50, 16, -6), weight=(-2, 12, 16), right_foot=(34, 0, 12, 0), left_foot=(0, 0, 8, 26), hand=(39, -46, 26), blade=(.6, -.65, .46), left=(-38, -42, 16)),
    by_chest(-16, hips=(10, 4, 0), chest=(18, 8, -2), weight=(0, 7, 9), right_foot=(34, 0, 4, 0), left_foot=(0, 0, 0, 10), hand=(33, -54, 16), blade=(.3, -.45, .84), left=(-34, -50, 10)),
])

MOTIONS['backhand'] = strike(25, about='One hand, from the left shoulder out to the right and a little down, until the arm is open',
    weapons=[19, 42, 44], keys=[
    by_chest(.30, hips=(-4, 1, 0), chest=(-10, 2, 0), weight=(1, 3, -2), hand=(12, -16, 40), blade=(-.35, .75, .55), left=(-22, -28, 26)),
    by_chest(.56, hips=(-26, 2, 0), chest=(-50, 6, 3), weight=(3, 7, -6), left_foot=(0, 0, -14, 0), right_foot=(0, 0, -10, 12), hand=(-8, -6, 36), blade=(-.75, .45, -.35), elbow=(0, -.35, .95), left=(-28, -42, 14)),
    by_chest(.69, hips=(-26, 2, 0), chest=(-55, 7, 3), weight=(3, 9, -8), left_foot=(0, 0, -14, 0), right_foot=(0, 0, -10, 12), hand=(-8, -6, 36), blade=(-.75, .45, -.35), elbow=(0, -.35, .95), left=(-28, -42, 14)),
    by_chest(.92, hips=(-5, 6, 0), chest=(-41, 6, 2), weight=(2, 9, 8), right_foot=(32, 0, 0, 0), left_foot=(0, 0, -14, 0), hand=(2, -4, 48), blade=(-.7, .45, .4), left=(-36, -42, 14)),
    by_chest(1.2, hips=(11, 6, 0), chest=(-2, 7, 0), weight=(0, 11, 14), right_foot=(32, 0, 6, 0), left_foot=(0, 0, -10, 12), hand=(20, -6, 60), blade=(-.15, .2, .96), left=(-38, -40, 12)),
    by_chest(2, hips=(22, 6, 0), chest=(30, 9, -3), weight=(-2, 12, 15), right_foot=(32, 0, 12, 0), left_foot=(0, 0, 0, 20), hand=(38, -14, 54), blade=(.5, -.05, .86), left=(-39, -40, 14)),
    by_chest(-3, hips=(31, 6, 0), chest=(48, 8, -4), weight=(-2, 12, 14), right_foot=(32, 0, 14, 0), left_foot=(0, 0, 6, 24), hand=(51, -22, 40), blade=(.75, -.15, .64), left=(-40, -40, 14)),
    by_chest(-8, hips=(34, 5, 0), chest=(54, 4, -4), weight=(-2, 9, 11), right_foot=(32, 0, 14, 0), left_foot=(0, 0, 8, 22), hand=(54, -28, 30), blade=(.8, -.25, .54), left=(-39, -42, 14)),
    by_chest(-16, hips=(12, 3, 0), chest=(20, 4, -1), weight=(0, 6, 7), right_foot=(32, 0, 6, 0), left_foot=(0, 0, 0, 8), hand=(40, -46, 22), blade=(.35, -.25, .9), left=(-34, -50, 10)),
])

MOTIONS['cut_level'] = strike(35, about='One hand, from the right round to the left and a little down: the broad swords, whose weight takes the whole body round with it',
    weapons=[24, 26], keys=[
    by_chest(.37, hips=(16, 0, 0), chest=(26, 0, 0), weight=(-2, 3, -4), right_foot=(0, 0, 10, 0), hand=(32, -16, 30), blade=(.4, .9, .1), left=(-20, -16, 32)),
    by_chest(.64, hips=(36, 1, 0), chest=(60, 1, -2), weight=(-4, 6, -8), right_foot=(0, 0, 20, 0), hand=(38, 2, 22), blade=(.55, .55, -.63), elbow=(.8, -.35, .45), left=(-18, -12, 40)),
    by_chest(.77, hips=(36, 1, 0), chest=(66, -1, -2), weight=(-4, 8, -10), right_foot=(0, 0, 20, 0), hand=(38, 2, 22), blade=(.55, .55, -.63), elbow=(.8, -.35, .45), left=(-18, -12, 40)),
    by_chest(.94, hips=(2, 6, 0), chest=(49, 5, -1), weight=(0, 9, 8), left_foot=(18, 0, -4, 0), right_foot=(0, 0, 8, 12), hand=(36, 0, 38), blade=(.75, .5, -.1), left=(-24, -18, 32)),
    by_chest(1.2, hips=(-24, 6, 0), chest=(0, 9, 1), weight=(1, 12, 12), left_foot=(18, 0, -8, 0), right_foot=(0, 0, -18, 34), hand=(22, -8, 58), blade=(.4, .25, .88), left=(-38, -32, 14)),
    by_chest(2, hips=(-42, 7, 0), chest=(-44, 14, 4), weight=(2, 13, 15), left_foot=(18, 0, -14, 0), right_foot=(0, 0, -34, 46), hand=(8, -18, 57), blade=(-.15, -.05, .98), left=(-42, -36, 4)),
    by_chest(-4, hips=(-58, 7, 0), chest=(-76, 14, 5), weight=(3, 14, 16), left_foot=(18, 0, -18, 0), right_foot=(0, 0, -46, 54), hand=(-8, -24, 46), blade=(-.5, -.15, .85), left=(-42, -38, 0)),
    by_chest(-10, hips=(-64, 6, 0), chest=(-88, 10, 5), weight=(3, 11, 14), left_foot=(18, 0, -20, 0), right_foot=(0, 0, -50, 56), hand=(-14, -26, 40), blade=(-.6, -.2, .77), left=(-41, -40, 0)),
    by_chest(-19, hips=(-40, 5, 0), chest=(-52, 9, 4), weight=(2, 10, 11), left_foot=(18, 0, -12, 0), right_foot=(0, 0, -30, 36), hand=(0, -40, 40), blade=(-.35, -.4, .85), left=(-38, -48, 0)),
    by_chest(-27, hips=(-10, 2, 0), chest=(-10, 7, 1), weight=(0, 6, 6), left_foot=(18, 0, -4, 0), right_foot=(0, 0, -8, 12), hand=(19, -50, 30), blade=(-.05, -.35, .94), left=(-34, -54, 4)),
])

MOTIONS['thrust'] = strike(26, about="One hand, a lunge: the rapiers",
    weapons=[8, 38], cuts=False, keys=[
    key(.58, hips=(24, 1, 0), chest=(40, 0, 0), weight=(-2, 6, -10), right_foot=(0, 0, 10, 0), hand=(28, -30, 8), blade=(-.14, .1, .98), left=(-20, -16, 36)),
    key(.71, hips=(24, 1, 0), chest=(44, -2, 0), weight=(-2, 8, -12), right_foot=(0, 0, 10, 0), hand=(28, -30, 8), blade=(-.14, .1, .98), left=(-20, -16, 36)),
    key(.92, hips=(-5, 7, 0), chest=(24, 6, 0), weight=(-1, 10, 12), right_foot=(50, 0, 4, 0), hand=(22, -26, 36), blade=(-.1, .08, .99), left=(-32, -24, 18)),
    key(1.2, hips=(-22, 9, 0), chest=(-34, 14, 0), weight=(0, 16, 24), right_foot=(50, 0, 0, 0), left_foot=(0, 0, 14, 10), hand=(7, -18, 70), blade=(-.03, .06, 1), left=(-38, -28, -12)),
    key(2, hips=(-26, 10, 0), chest=(-44, 19, 0), weight=(0, 20, 29), right_foot=(50, 0, 0, 0), left_foot=(0, 0, 14, 16), hand=(4, -18, 74), blade=(-.03, .06, 1), left=(-38, -28, -18)),
    key(-4, hips=(-27, 11, 0), chest=(-46, 21, 0), weight=(0, 23, 31), right_foot=(50, 0, 0, 0), left_foot=(0, 0, 14, 20), hand=(4, -20, 74), blade=(-.04, .02, 1), left=(-38, -30, -18)),
    key(-13, hips=(-8, 6, 0), chest=(-12, 9, 0), weight=(0, 11, 15), right_foot=(50, 0, 0, 0), left_foot=(0, 0, 8, 4), hand=(20, -32, 46), blade=(-.05, .02, 1), left=(-34, -38, 0)),
])

MOTIONS['sweep'] = strike(46, about='Two hands, from behind the right shoulder round to the left and a little down, the hips before the blade; it comes home by the front',
    weapons=[27, 30], edge_on=7., heavy=.03, keys=[
    by_chest(.38, hips=(16, 0, 0), chest=(26, 0, 0), weight=(-2, 4, -4), right_foot=(0, 0, 12, 0), hand=(18, -18, 32), blade=(.4, .9, -.1)),
    by_chest(.66, hips=(36, 1, 0), chest=(60, 1, -2), weight=(-4, 7, -9), right_foot=(0, 0, 20, 0), hand=(22, -4, 26), blade=(.5, .65, -.57), elbow=(.75, -.55, .3)),
    by_chest(.79, hips=(36, 1, 0), chest=(66, -1, -2), weight=(-4, 9, -11), right_foot=(0, 0, 20, 0), hand=(22, -4, 26), blade=(.5, .65, -.57), elbow=(.75, -.55, .3)),
    by_chest(.96, hips=(7, 6, 0), chest=(53, 5, -1), weight=(0, 10, 7), left_foot=(20, 0, -4, 0), right_foot=(0, 0, 8, 12), hand=(18, -6, 40), blade=(.7, .55, -.2)),
    by_chest(1.2, hips=(-16, 6, 0), chest=(16, 9, 1), weight=(1, 13, 11), left_foot=(20, 0, -7, 0), right_foot=(0, 0, -14, 31), hand=(11, -14, 53), blade=(.62, .25, .74), sure=1.2),
    by_chest(2, hips=(-36, 8, 0), chest=(-32, 15, 3), weight=(2, 15, 14), left_foot=(20, 0, -11, 0), right_foot=(0, 0, -24, 40), hand=(7, -18, 54), blade=(-.04, .03, 1), sure=1),
    by_chest(-5, hips=(-50, 8, 0), chest=(-70, 17, 5), weight=(2, 15, 15), left_foot=(20, 0, -18, 0), right_foot=(0, -4, -43, 56), hand=(-6, -26, 46), blade=(-.35, -.12, .93)),
    by_chest(-11, hips=(-56, 6, 0), chest=(-84, 12, 5), weight=(2, 11, 12), left_foot=(20, 0, -20, 0), right_foot=(0, -4, -47, 56), hand=(-11, -25, 42), blade=(-.5, -.05, .86)),
    by_chest(-18, hips=(-34, 4, 0), chest=(-46, 8, 3), weight=(1, 9, 8), left_foot=(20, 0, -12, 0), right_foot=(0, 0, -28, 32), hand=(0, -24, 42), blade=(-.15, .5, .85)),
    by_chest(-29, hips=(0, 1, 0), chest=(2, 3, 0), weight=(0, 6, 3), left_foot=(10, 0, 0, 0), right_foot=(0, 0, 0, 4), hand=(12, -28, 42), blade=(0, .85, .5)),
])

MOTIONS['great'] = strike(40, about='Two hands, from high over the right shoulder down to the left, with a step, and on past the knee: the great swords',
    weapons=[31], heavy=.05, keys=[
    by_chest(.31, hips=(10, 0, 0), chest=(16, 0, 0), weight=(-1, 4, -4), right_foot=(0, 0, 8, 0), hand=(14, -14, 36), blade=(.2, .97, .1)),
    by_chest(.69, hips=(22, -3, 0), chest=(38, -5, -3), weight=(-2, 3, -9), right_foot=(0, 0, 14, 0), hand=(18, 10, 32), blade=(.25, .75, -.6)),
    by_chest(.81, hips=(28, -5, 0), chest=(48, -8, -4), weight=(-2, 6, -10), right_foot=(0, 0, 14, 0), hand=(18, 16, 28), blade=(.25, .55, -.8)),
    by_chest(.94, hips=(-1, 5, 0), chest=(33, 1, -2), weight=(0, 9, 9), right_foot=(40, 0, 4, 0), hand=(14, 14, 40), blade=(.2, .9, -.35)),
    by_chest(1.3, hips=(-19, 10, 0), chest=(-10, 17, 2), weight=(0, 15, 19), right_foot=(40, 0, 0, 0), left_foot=(0, 0, 0, 24), hand=(7, -4, 56), blade=(.05, .45, .89)),
    by_chest(2, hips=(-27, 12, 0), chest=(-25, 26, 4), weight=(0, 19, 21), right_foot=(40, 0, 0, 0), left_foot=(0, 0, -5, 31), hand=(4, -18, 53), blade=(-.05, -.02, 1), sure=.4),
    by_chest(-4, hips=(-48, 14, 0), chest=(-60, 34, 6), weight=(1, 23, 23), right_foot=(40, 0, 0, 0), left_foot=(0, 0, -16, 42), hand=(-7, -34, 42), blade=(-.35, -.55, .75)),
    by_chest(-11, hips=(-53, 12, 0), chest=(-70, 28, 6), weight=(1, 20, 19), right_foot=(40, 0, 0, 0), left_foot=(0, 0, -18, 42), hand=(-10, -34, 38), blade=(-.42, -.55, .72)),
    by_chest(-21, hips=(-28, 9, 0), chest=(-36, 19, 3), weight=(0, 15, 14), right_foot=(40, 0, 0, 0), left_foot=(0, 0, -8, 24), hand=(0, -32, 42), blade=(-.15, .1, .98)),
    by_chest(-31, hips=(-2, 3, 0), chest=(-2, 7, 0), weight=(0, 8, 5), right_foot=(20, 0, 0, 0), hand=(10, -28, 38), blade=(.1, .75, .65)),
])

MOTIONS['straight'] = strike(27, about='Two hands, straight down from over the head to the knee, the right foot stamping ahead: the katanas',
    weapons=[33, 34, 35], solve=[33, 35], keys=[
    key(.25, hips=(4, 0, 0), chest=(4, -2, 0), weight=(0, 2, -3), hand=(6, -6, 42), blade=(0, .97, .2)),
    key(.63, hips=(4, -4, 0), chest=(4, -7, 0), weight=(0, 2, -7), hand=(4, 24, 30), blade=(0, .75, -.66)),
    key(.76, hips=(4, -4, 0), chest=(4, -10, 0), weight=(0, 4, -9), hand=(4, 24, 30), blade=(0, .75, -.66)),
    key(.94, hips=(-3, 2, 0), chest=(1, -3, 0), weight=(0, 6, 10), right_foot=(38, 0, 0, 0), hand=(4, 24, 38), blade=(0, .95, -.3)),
    key(1.2, hips=(-6, 7, 0), chest=(-6, 13, 0), weight=(0, 11, 20), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 26), hand=(3, 0, 58), blade=(0, .5, .87)),
    key(2, hips=(-7, 10, 0), chest=(-8, 23, 0), weight=(0, 16, 22), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 32), hand=(1, -21, 53), blade=(0, .08, 1)),
    key(-4, hips=(-8, 12, 0), chest=(-9, 29, 0), weight=(0, 20, 23), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 36), hand=(0, -40, 44), blade=(0, -.35, .94)),
    key(-9, hips=(-8, 12, 0), chest=(-9, 26, 0), weight=(0, 17, 20), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 34), hand=(0, -42, 41), blade=(0, -.38, .92)),
    key(-18, hips=(-2, 5, 0), chest=(-2, 11, 0), weight=(0, 9, 11), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 12), hand=(7, -32, 40), blade=(0, .45, .89)),
])

MOTIONS['axe'] = strike(38, about='Two hands on a long haft, from over the right shoulder down across to the left, the head always out before the chest; the right hand slides down it into the blow and back after it',
    weapons=[52, 54, 55], solve=[52, 55], heavy=.05, keys=[
    by_chest(.30, hips=(16, 0, 0), chest=(28, 0, 0), weight=(-2, 3, -4), right_foot=(0, 0, 10, 0), hand=(25, -2, 30), blade=(.35, .93, 0)),
    by_chest(.64, hips=(34, -3, 0), chest=(56, -5, -4), weight=(-4, 5, -10), right_foot=(0, 0, 18, 0), hand=(27, 10, 24), blade=(.35, .75, -.55)),
    by_chest(.77, hips=(34, -3, 0), chest=(62, -8, -4), weight=(-4, 7, -12), right_foot=(0, 0, 18, 0), hand=(27, 10, 24), blade=(.35, .75, -.55)),
    by_chest(.94, hips=(-2, 5, 0), chest=(44, 2, -2), weight=(0, 9, 8), left_foot=(22, 0, -4, 0), right_foot=(0, 0, 8, 12), hand=(20, 10, 40), blade=(.3, .9, -.2), right_slide=16),
    by_chest(1.2, hips=(-23, 9, 0), chest=(-6, 16, 2), weight=(1, 14, 13), left_foot=(22, 0, -8, 0), right_foot=(0, 0, -18, 36), hand=(9, -8, 54), blade=(.1, .4, .9), right_slide=34),
    by_chest(2, hips=(-30, 13, 0), chest=(-26, 29, 3), weight=(1, 20, 15), left_foot=(22, 0, -12, 0), right_foot=(0, -3, -25, 46), hand=(5, -25, 50), blade=(0, -.05, 1), right_slide=38, sure=.5),
    by_chest(-4, hips=(-48, 16, 0), chest=(-66, 37, 5), weight=(2, 24, 16), left_foot=(22, 0, -20, 0), right_foot=(0, -6, -40, 54), hand=(-6, -34, 43), blade=(-.28, -.28, .92), right_slide=40),
    by_chest(-11, hips=(-52, 13, 0), chest=(-76, 29, 5), weight=(2, 20, 13), left_foot=(22, 0, -22, 0), right_foot=(0, -6, -42, 54), hand=(-9, -31, 42), blade=(-.35, -.15, .92), right_slide=38),
    by_chest(-21, hips=(-28, 8, 0), chest=(-38, 17, 3), weight=(1, 14, 8), left_foot=(22, 0, -12, 0), right_foot=(0, -3, -24, 32), hand=(4, -20, 48), blade=(-.05, .5, .86), right_slide=26),
    by_chest(-30, hips=(0, 2, 0), chest=(2, 5, 0), weight=(0, 4, 0), left_foot=(0, 0, 0, 0), right_foot=(0, 0, 0, 2), hand=(20, -8, 42), blade=(.3, .93, .2), right_slide=10),
])

MOTIONS['slam'] = strike(44, about='Two hands, straight down onto the ground with all the weight, where it lies until it is heaved up again: the pickaxes and Earthquake',
    weapons=[3, 40], keys=[
    key(.42, hips=(10, 0, 0), chest=(16, -2, 0), weight=(0, 4, -3), right_foot=(0, 0, 6, 0), hand=(18, -4, 40), blade=(.3, .95, 0), right_slide=8),
    key(.69, hips=(8, -5, 0), chest=(12, -8, -1), weight=(0, 2, -8), right_foot=(0, 0, 6, 0), hand=(11, 24, 30), blade=(.08, .85, -.52), right_slide=18),
    key(.81, hips=(6, -7, 0), chest=(9, -11, -1), weight=(0, 3, -9), right_foot=(0, 0, 6, 0), left_foot=(8, 0, 0, 0), hand=(8, 28, 26), blade=(.05, .72, -.7), right_slide=24),
    key(.92, hips=(-2, 6, 0), chest=(6, 3, 0), weight=(0, 10, 8), right_foot=(0, 0, 4, 14), left_foot=(28, 0, 0, 0), hand=(5, 20, 43), blade=(0, .85, -.52), right_slide=32),
    key(1.15, hips=(-7, 16, 0), chest=(-4, 31, 0), weight=(0, 23, 14), right_foot=(0, 0, 2, 40), left_foot=(28, 0, 0, 0), hand=(2, -14, 56), blade=(0, .2, .98), right_slide=38),
    key(1.9, hips=(-8, 24, 0), chest=(-6, 53, 0), weight=(0, 34, 14), right_foot=(0, 0, 0, 50), left_foot=(28, 0, 0, 0), hand=(1, -49, 37), blade=(0, -.45, .89), right_slide=38, sure=1.5),
    key(-4, hips=(-8, 25, 0), chest=(-6, 56, 0), weight=(0, 36, 14), right_foot=(0, 0, 0, 50), left_foot=(28, 0, 0, 0), hand=(1, -50, 36), blade=(0, -.45, .89), right_slide=38, sure=1.5),
    key(-12, hips=(-7, 24, 0), chest=(-5, 50, 0), weight=(0, 32, 11), right_foot=(0, 0, 0, 48), left_foot=(28, 0, 0, 0), hand=(1, -50, 36), blade=(0, -.45, .89), right_slide=36, sure=1.5),
    key(-24, hips=(-2, 11, 0), chest=(0, 22, 0), weight=(0, 17, 5), right_foot=(0, 0, 2, 26), left_foot=(26, 0, 0, 0), hand=(11, -16, 50), blade=(.15, .5, .85), right_slide=26),
    key(-34, hips=(4, 3, 0), chest=(8, 7, 0), weight=(0, 8, 1), right_foot=(0, 0, 4, 4), left_foot=(6, 0, 0, 0), hand=(18, -14, 42), blade=(.35, .88, .3), right_slide=12),
])

MOTIONS['punch'] = strike(26, about='The right fist straight out, off the back foot; the left one guards',
    weapons=[0], armed=False, cuts=False, keys=[
    key(.36, hips=(16, 3, 0), chest=(24, 6, 0), weight=(-1, 6, -3), right_foot=(0, 0, 10, 0), hand=(14, -2, 24), thumb=(-.5, .8, -.3), elbow=(.3, -.9, .1), left=(-9, 4, 32), left_thumb=(.5, .8, -.3), left_elbow=(-.2, -.8, .5)),
    key(.6, hips=(32, 3, 0), chest=(48, 5, 0), weight=(-3, 9, -8), right_foot=(0, 0, 16, 0), hand=(16, -6, 12), thumb=(-.5, .8, -.2), elbow=(.5, -.8, -.4), left=(-6, 6, 38), left_thumb=(.5, .8, -.3), left_elbow=(-.1, -.7, .7)),
    key(.74, hips=(32, 3, 0), chest=(53, 6, 0), weight=(-3, 11, -10), right_foot=(0, 0, 16, 0), hand=(16, -6, 12), thumb=(-.5, .8, -.2), elbow=(.5, -.8, -.4), left=(-6, 6, 38), left_thumb=(.5, .8, -.3), left_elbow=(-.1, -.7, .7)),
    key(.92, hips=(-6, 5, 0), chest=(29, 6, 0), weight=(-3, 12, -6), right_foot=(0, 0, 16, 0), hand=(13, -4, 26), thumb=(-.5, .8, -.2), elbow=(.5, -.8, -.4), left=(-6, 6, 38), left_thumb=(.5, .8, -.3), left_elbow=(-.1, -.7, .7), left_foot=(18, 0, 0, 0)),
    key(1.1, hips=(-29, 9, 0), chest=(-40, 14, 3), weight=(1, 14, 13), left_foot=(18, 0, -4, 0), right_foot=(0, 0, -28, 44), hand=(5, 4, 66), thumb=(-.9, .4, 0), left=(-13, 2, 22), left_thumb=(.4, .8, -.3), left_elbow=(-.5, -.85, 0)),
    key(2, hips=(-35, 10, 0), chest=(-56, 20, 3), weight=(1, 16, 17), left_foot=(18, 0, -4, 0), right_foot=(0, 0, -34, 50), hand=(0, 3, 73), thumb=(-.95, .3, 0), left=(-13, 2, 22), left_thumb=(.4, .8, -.3), left_elbow=(-.5, -.85, 0)),
    key(-5, hips=(-28, 9, 0), chest=(-44, 18, 2), weight=(1, 16, 15), left_foot=(18, 0, -4, 0), right_foot=(0, 0, -28, 40), hand=(2, -2, 58), thumb=(-.8, .6, -.1), left=(-12, 2, 24), left_thumb=(.5, .8, -.3), left_elbow=(-.4, -.85, .2)),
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

SHOULDERED = dict(hips=(22, 1, 0), chest=(34, 3, 0), weight=(-1, 5, 2), left_foot=(12, 0, 4, 0), right_foot=(0, 0, 16, 0), blade=(.3, .95, 0), edge=(0, 0, 1), edge_sure=3, sure=2.5, elbow=(.6, -.75, .2))
MOTIONS['crossbow_aim'] = dict(about='A crossbow: up to the shoulder, and along it', part=AIM, settles=0,
    weapons=[60], armed=False, keys=[
    key(.45, hips=(14, 1, 0), chest=(22, 2, 0), weight=(0, 3, 0), left_foot=(12, 0, 4, 0), right_foot=(0, 0, 8, 0), blade=(.2, .97, .25), edge=(-.1, -.2, 1), edge_sure=3, sure=2.5, butt=(-3, -14, 15), elbow=(.5, -.85, .1)),
    key(1, **SHOULDERED, butt=(-4, -7, 12)),
])
MOTIONS['crossbow_loose'] = dict(about='and its kick', part=LOOSE, weapons=[60], armed=False, settles=25, keys=[
    key(0, **SHOULDERED, butt=(-4, -7, 12)),
    key(1, **{**SHOULDERED, 'sure': 8, 'chest': (37, -1, 0), 'weight': (-1, 5, 0), 'blade': (.3, .95, -.12), 'edge': (0, .12, 1)}, butt=(-3, -6, 11)),
    key(2, **{**SHOULDERED, 'sure': 8}, butt=(-4, -7, 12)),
])
