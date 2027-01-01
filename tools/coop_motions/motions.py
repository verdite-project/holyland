"""motions.py: the co-op figure's motions, as solve.py takes them.

Ways and places are (to its right, up, ahead), the figure's own lengths (its arm is 65 from shoulder to palm), places from the middle of its
shoulders. A turn is (yaw to its right, pitch forwards, roll to its left) in degrees; weight is how far the hips go (left, down,
ahead); a foot is (ahead, left, yaw, heel up). `when`: 0 it begins, 1 it strikes, 2 it has struck, 3 it is back in its stance."""
from kit import AIM, LOOSE

def key(when, **k):
    return dict(when=when, **k)

# butt (z), half as broad as it is, and for one with a broad end how far that goes along the edge
SHAPE = (14., 2.5, None)
SHAPES = {1018: (20., 2.5, (-39, 45)), 1042: (20., 3., (-40, 26)), 1025: (20., 2.5, (-13, 24)), 1024: (20., 2.5, (-13, 24)), 1026: (20., 2.5, (-2, 36)), 1013: (28., 3., None), 1039: (28., 3., None),
          1015: (24., 3., None), 1032: (9., 2., None), 1006: (28., 4., None), 1021: (14., 4., None), 1022: (14., 9., None)}

MOTIONS = {}

MOTIONS['cut'] = dict(about='One hand, from over the right shoulder down to the left; the right foot passes the left with it',
    weapons=[1, 5, 7, 11, 36, 37, 39, 41, 43, 45, 46, 47, 49], solve=[1, 11, 45], recovers=14, keys=[
    key(.34, hips=(16, -1, 0), chest=(26, -3, -2), weight=(-2, 2, -4), right_foot=(0, 0, 8, 0), hand=(27, 2, 20), blade=(.25, .95, -.05), left=(-22, -18, 26)),
    key(.68, hips=(28, -4, 0), chest=(46, -9, -5), weight=(-3, 4, -8), right_foot=(0, 0, 14, 0), hand=(30, 24, -2), blade=(.05, .5, -.87), elbow=(.75, .35, .2), left=(-14, -6, 38)),
    key(.89, hips=(2, 2, 0), chest=(18, 1, -4), weight=(0, 5, 6), right_foot=(20, 0, 6, 0), hand=(26, 27, 20), blade=(.15, .95, -.2), left=(-26, -22, 22)),
    key(1.1, hips=(-20, 7, 0), chest=(-18, 13, 2), weight=(0, 9, 17), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 20), hand=(6, 2, 58), blade=(-.12, .42, .9), edge=(-.3, -.9, .4), left=(-30, -34, 6)),
    key(1.9, hips=(-30, 10, 0), chest=(-40, 20, 5), weight=(1, 11, 20), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 34), hand=(-12, -26, 40), blade=(-.62, -.3, .7), edge=(-.5, -.8, -.3), left=(-32, -36, -16)),
    key(2.25, hips=(-31, 10, 0), chest=(-44, 20, 5), weight=(1, 11, 19), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 32), hand=(-18, -32, 28), blade=(-.85, -.2, .45), left=(-32, -38, -16)),
])

MOTIONS['cut_back'] = dict(about="One hand, from over the left shoulder down to the right: the knights' swords",
    weapons=[14, 18], recovers=13, keys=[
    key(.3, hips=(4, 0, 0), chest=(4, -2, 0), weight=(0, 2, -3), hand=(16, 10, 32), blade=(-.15, .97, -.1), left=(-26, -28, 18)),
    key(.66, hips=(-14, -3, 0), chest=(-32, -7, 4), weight=(2, 4, -8), left_foot=(0, 0, -10, 0), hand=(0, 26, 24), blade=(-.35, .5, -.8), left=(-30, -34, 2)),
    key(.88, hips=(-8, 2, 0), chest=(-16, 1, 2), weight=(0, 6, 5), right_foot=(18, 0, 0, 0), hand=(6, 27, 34), blade=(-.25, .95, -.15), left=(-32, -32, 0)),
    key(1.1, hips=(4, 7, 0), chest=(6, 12, -2), weight=(-1, 9, 15), right_foot=(34, 0, 4, 0), left_foot=(0, 0, 0, 16), hand=(18, 2, 56), blade=(.1, .4, .9), edge=(.3, -.9, .4), left=(-32, -22, -6)),
    key(1.95, hips=(16, 9, 0), chest=(30, 17, -5), weight=(-2, 11, 17), right_foot=(34, 0, 8, 0), left_foot=(0, 0, 0, 26), hand=(38, -28, 34), blade=(.6, -.3, .74), edge=(.5, -.8, -.3), left=(-26, -10, 20)),
    key(2.3, hips=(17, 9, 0), chest=(34, 17, -5), weight=(-2, 11, 16), right_foot=(34, 0, 8, 0), left_foot=(0, 0, 0, 24), hand=(42, -32, 20), blade=(.85, -.25, .45), left=(-25, -10, 22)),
])

MOTIONS['backhand'] = dict(about='One hand, level, from the left shoulder out to the right',
    weapons=[19, 42, 44], recovers=15, keys=[
    key(.3, hips=(-4, 1, 0), chest=(-8, 2, 0), weight=(1, 3, -2), hand=(8, -10, 38), blade=(-.45, .8, .35), left=(-20, -22, 24)),
    key(.66, hips=(-26, 2, 0), chest=(-46, 6, 3), weight=(3, 7, -6), left_foot=(0, 0, -14, 0), hand=(-14, -2, 30), blade=(-.55, .35, -.75), left=(-20, -32, 10)),
    key(.88, hips=(-12, 4, 0), chest=(-26, 6, 2), weight=(2, 8, 4), right_foot=(16, 0, 0, 0), left_foot=(0, 0, -14, 0), hand=(0, -2, 46), blade=(-.95, .2, -.2), left=(-26, -28, 4)),
    key(1.1, hips=(6, 6, 0), chest=(4, 7, 0), weight=(0, 9, 13), right_foot=(32, 0, 6, 0), left_foot=(0, 0, -10, 12), hand=(24, -2, 58), blade=(-.25, .12, .96), edge=(.95, .0, .2), left=(-34, -18, -6)),
    key(1.9, hips=(24, 6, 0), chest=(40, 6, -3), weight=(-2, 9, 13), right_foot=(32, 0, 12, 0), left_foot=(0, 0, 0, 20), hand=(54, 2, 34), blade=(.8, .12, .58), edge=(.6, 0, -.8), left=(-30, -6, 24)),
    key(2.3, hips=(27, 5, 0), chest=(48, 4, -4), weight=(-2, 8, 11), right_foot=(32, 0, 12, 0), left_foot=(0, 0, 0, 18), hand=(58, 0, 14), blade=(.9, .25, .3), left=(-28, -8, 26)),
])

MOTIONS['cut_level'] = dict(about='One hand, level, from the right to the left, the whole body round with it: the broad swords',
    weapons=[24, 26], recovers=15, keys=[
    key(.32, hips=(16, 0, 0), chest=(26, 0, 0), weight=(-2, 3, -4), right_foot=(0, 0, 10, 0), hand=(40, -8, 18), blade=(.3, .9, .3), left=(-18, -14, 30)),
    key(.68, hips=(34, 1, 0), chest=(56, 2, -2), weight=(-4, 6, -8), right_foot=(0, 0, 18, 0), hand=(46, 4, -12), blade=(.35, .6, -.72), left=(-8, -6, 40)),
    key(.89, hips=(10, 4, 0), chest=(32, 5, -1), weight=(0, 8, 4), left_foot=(12, 0, -4, 0), right_foot=(0, 0, 8, 12), hand=(44, 0, 18), blade=(.9, .25, -.35), left=(-22, -14, 28)),
    key(1.1, hips=(-18, 6, 0), chest=(-10, 8, 2), weight=(1, 10, 11), left_foot=(18, 0, -8, 0), right_foot=(0, 0, -18, 34), hand=(12, -4, 58), blade=(.4, .1, .9), edge=(-.9, 0, .4), left=(-34, -22, 4)),
    key(1.9, hips=(-40, 7, 0), chest=(-50, 9, 4), weight=(2, 10, 13), left_foot=(18, 0, -10, 0), right_foot=(0, 0, -34, 48), hand=(-26, -2, 40), blade=(-.9, .12, .42), edge=(-.4, 0, -.9), left=(-34, -26, -14)),
    key(2.3, hips=(-43, 6, 0), chest=(-58, 8, 4), weight=(2, 9, 12), left_foot=(18, 0, -10, 0), right_foot=(0, 0, -34, 46), hand=(-32, 2, 24), blade=(-.95, .3, -.05), left=(-32, -30, -16)),
])

MOTIONS['thrust'] = dict(about="One hand, a lunge: the rapiers",
    weapons=[8, 38], recovers=10, keys=[
    key(.62, hips=(24, 1, 0), chest=(40, 0, 0), weight=(-2, 6, -10), right_foot=(0, 0, 10, 0), hand=(30, -18, 4), blade=(-.16, .06, .98), elbow=(.35, -.5, -.8), left=(-16, -4, 36)),
    key(.84, hips=(4, 5, 0), chest=(12, 6, 0), weight=(-1, 9, 8), right_foot=(26, 0, 4, 0), hand=(22, -10, 34), blade=(-.1, .05, 1), left=(-28, -14, 14)),
    key(1.05, hips=(-24, 9, 0), chest=(-44, 15, 0), weight=(0, 15, 25), right_foot=(50, 0, 0, 0), left_foot=(0, 0, 14, 12), hand=(4, 0, 74), blade=(-.03, .05, 1), left=(-32, -10, -34)),
    key(1.9, hips=(-26, 10, 0), chest=(-48, 16, 0), weight=(0, 16, 27), right_foot=(50, 0, 0, 0), left_foot=(0, 0, 14, 16), hand=(3, 0, 75), blade=(-.03, .05, 1), left=(-32, -10, -36)),
    key(2.35, hips=(-4, 5, 0), chest=(-4, 7, 0), weight=(0, 9, 10), right_foot=(30, 0, 0, 0), left_foot=(0, 0, 8, 0), hand=(20, -12, 42), blade=(-.05, .15, 1), left=(-30, -22, 4)),
])

MOTIONS['sweep'] = dict(about='Two hands, level, from the right to the left, the hips round before the blade',
    weapons=[27, 30], recovers=14, keys=[
    key(.3, hips=(18, 0, 0), chest=(30, 0, 0), weight=(-2, 4, -4), right_foot=(0, 0, 12, 0), hand=(22, -14, 20), blade=(.45, .85, -.1)),
    key(.66, hips=(36, 1, 0), chest=(58, 2, -2), weight=(-4, 7, -9), right_foot=(0, 0, 20, 0), hand=(30, -4, 6), blade=(.25, .6, -.75)),
    key(.89, hips=(10, 4, 0), chest=(34, 5, -1), weight=(0, 9, 4), left_foot=(14, 0, -4, 0), right_foot=(0, 0, 8, 12), hand=(30, -12, 24), blade=(.95, .15, .1)),
    key(1.1, hips=(-22, 6, 0), chest=(-8, 9, 2), weight=(1, 11, 11), left_foot=(20, 0, -8, 0), right_foot=(0, 0, -20, 36), hand=(6, -14, 50), blade=(.3, .0, .95), edge=(-.9, 0, .3)),
    key(1.9, hips=(-44, 7, 0), chest=(-54, 10, 4), weight=(2, 11, 13), left_foot=(20, 0, -10, 0), right_foot=(0, 0, -36, 50), hand=(-22, -10, 42), blade=(-.85, .1, .5), edge=(-.5, 0, -.85)),
    key(2.3, hips=(-47, 6, 0), chest=(-62, 9, 4), weight=(2, 10, 12), left_foot=(20, 0, -10, 0), right_foot=(0, 0, -36, 48), hand=(-28, -4, 30), blade=(-.9, .4, -.05)),
])

MOTIONS['great'] = dict(about='Two hands, from high over the right shoulder down to the left, with a step: the great swords',
    weapons=[31], recovers=15, keys=[
    key(.3, hips=(12, -1, 0), chest=(18, -3, 0), weight=(-1, 3, -4), right_foot=(0, 0, 8, 0), hand=(16, 2, 32), blade=(.15, .97, -.1)),
    key(.58, hips=(24, -5, 0), chest=(34, -11, -4), weight=(-2, 3, -9), right_foot=(0, 0, 14, 0), hand=(17, 27, 12), blade=(.25, .55, -.8)),
    key(.8, hips=(26, -6, 0), chest=(36, -12, -4), weight=(-2, 6, -9), right_foot=(0, 0, 14, 0), hand=(18, 29, 8), blade=(.25, .45, -.86)),
    key(.92, hips=(2, 3, 0), chest=(14, 2, -2), weight=(0, 8, 6), right_foot=(20, 0, 4, 0), hand=(13, 28, 30), blade=(.1, .97, -.2)),
    key(1.15, hips=(-18, 10, 0), chest=(-16, 19, 3), weight=(0, 13, 18), right_foot=(40, 0, 0, 0), left_foot=(0, 0, 0, 24), hand=(2, -4, 54), blade=(-.1, .3, .95), edge=(-.3, -.9, .3)),
    key(2, hips=(-28, 13, 0), chest=(-36, 28, 5), weight=(0, 16, 20), right_foot=(40, 0, 0, 0), left_foot=(0, 0, 0, 36), hand=(-12, -30, 38), blade=(-.5, -.32, .8), edge=(-.4, -.9, -.2)),
    key(2.3, hips=(-28, 13, 0), chest=(-38, 27, 5), weight=(0, 15, 19), right_foot=(40, 0, 0, 0), left_foot=(0, 0, 0, 34), hand=(-15, -33, 32), blade=(-.65, -.25, .7)),
])

MOTIONS['straight'] = dict(about='Two hands, straight down from over the head, the right foot stamping ahead: the katanas',
    weapons=[33, 34, 35], solve=[33, 35], recovers=14, keys=[
    key(.3, hips=(8, 0, 0), chest=(8, -2, 0), weight=(0, 2, -3), hand=(4, -2, 42), blade=(0, .85, .5)),
    key(.62, hips=(8, -4, 0), chest=(8, -10, 0), weight=(0, 2, -7), hand=(5, 31, 18), blade=(.02, .6, -.8)),
    key(.86, hips=(2, 0, 0), chest=(4, -4, 0), weight=(0, 5, 6), right_foot=(22, 0, 0, 0), hand=(4, 32, 28), blade=(0, .93, -.35)),
    key(1.1, hips=(-8, 7, 0), chest=(-6, 13, 0), weight=(0, 9, 19), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 26), hand=(3, 2, 56), blade=(0, .38, .92), edge=(0, -.9, .4)),
    key(1.9, hips=(-8, 9, 0), chest=(-8, 18, 0), weight=(0, 12, 20), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 30), hand=(1, -24, 46), blade=(-.03, -.02, 1), edge=(0, -1, 0)),
    key(2.3, hips=(-6, 7, 0), chest=(-6, 14, 0), weight=(0, 10, 16), right_foot=(38, 0, 0, 0), left_foot=(0, 0, 0, 24), hand=(1, -25, 42), blade=(-.02, .1, 1)),
])

MOTIONS['axe'] = dict(about='Two hands on a long haft, from high on the right down across to the left; the right hand slides down it into the blow',
    weapons=[52, 54, 55], solve=[52, 55], recovers=15, keys=[
    key(.32, hips=(16, 0, 0), chest=(28, 0, 0), weight=(-2, 3, -4), right_foot=(0, 0, 10, 0), hand=(34, -4, 18), blade=(.4, .9, 0)),
    key(.64, hips=(34, -3, 0), chest=(54, -6, -4), weight=(-4, 5, -10), right_foot=(0, 0, 18, 0), hand=(36, 18, 2), blade=(.3, .8, -.5)),
    key(.87, hips=(12, 3, 0), chest=(30, 2, -2), weight=(0, 8, 4), left_foot=(14, 0, -4, 0), right_foot=(0, 0, 8, 12), hand=(28, 16, 26), blade=(.25, .95, .0), right_slide=16),
    key(1.1, hips=(-20, 9, 0), chest=(-10, 16, 2), weight=(1, 12, 12), left_foot=(20, 0, -8, 0), right_foot=(0, 0, -18, 36), hand=(6, -6, 54), blade=(0, .3, .95), edge=(-.4, -.9, .3), right_slide=34),
    key(1.9, hips=(-34, 15, 0), chest=(-36, 32, 4), weight=(2, 19, 14), left_foot=(22, 0, -8, 0), right_foot=(0, 0, -28, 50), hand=(-8, -40, 42), blade=(-.45, -.35, .82), edge=(-.4, -.85, -.35), right_slide=38, sure=1.5),
    key(2.25, hips=(-35, 14, 0), chest=(-38, 31, 4), weight=(2, 18, 13), left_foot=(22, 0, -8, 0), right_foot=(0, 0, -28, 48), hand=(-9, -39, 41), blade=(-.5, -.3, .82), right_slide=36, sure=1.3),
    key(2.62, hips=(-14, 5, 0), chest=(-10, 12, 2), weight=(0, 9, 6), left_foot=(20, 0, -6, 0), right_foot=(0, 0, -6, 16), hand=(10, -6, 48), blade=(.15, .93, -.3), right_slide=14),
])

MOTIONS['slam'] = dict(about='Two hands, straight down onto the ground with all the weight: the pickaxes and Earthquake',
    weapons=[3, 40], recovers=16, keys=[
    key(.28, hips=(10, 0, 0), chest=(16, -2, 0), weight=(0, 4, -3), right_foot=(0, 0, 6, 0), hand=(18, -2, 42), blade=(.35, .9, -.2), right_slide=8),
    key(.56, hips=(10, -6, 0), chest=(14, -12, -2), weight=(0, 2, -8), right_foot=(0, 0, 6, 0), hand=(10, 30, 16), blade=(.05, .75, -.65), right_slide=20),
    key(.78, hips=(8, -8, 0), chest=(12, -15, -2), weight=(0, 3, -9), right_foot=(0, 0, 6, 0), left_foot=(8, 0, 0, 0), hand=(8, 33, 10), blade=(.05, .6, -.8), right_slide=24),
    key(.91, hips=(2, 4, 0), chest=(4, 4, 0), weight=(0, 9, 4), right_foot=(0, 0, 4, 14), left_foot=(22, 0, 0, 0), hand=(5, 31, 32), blade=(0, .97, -.1), right_slide=34),
    key(1.1, hips=(-8, 15, 0), chest=(-6, 30, 0), weight=(0, 20, 13), right_foot=(0, 0, 2, 40), left_foot=(26, 0, 0, 0), hand=(2, -10, 54), blade=(0, .05, 1), edge=(0, -1, .1), right_slide=38),
    key(1.8, hips=(-10, 20, 0), chest=(-8, 42, 0), weight=(0, 26, 15), right_foot=(0, 0, 0, 48), left_foot=(26, 0, 0, 0), hand=(0, -46, 40), blade=(0, -.5, .86), edge=(0, -.9, -.4), right_slide=38, sure=1.6),
    key(2.25, hips=(-8, 20, 0), chest=(-6, 43, 0), weight=(0, 25, 14), right_foot=(0, 0, 0, 46), left_foot=(26, 0, 0, 0), hand=(0, -46, 39), blade=(0, -.47, .88), right_slide=37, sure=1.4),
    key(2.6, hips=(2, 8, 0), chest=(6, 16, 0), weight=(0, 11, 5), right_foot=(0, 0, 2, 12), left_foot=(16, 0, 0, 0), hand=(14, -8, 48), blade=(.3, .92, -.2), right_slide=12),
])

MOTIONS['punch'] = dict(about='The right fist straight out, off the back foot; the left one guards',
    weapons=[0], recovers=4, armed=False, keys=[
    key(.38, hips=(16, 3, 0), chest=(24, 6, 0), weight=(-1, 6, -3), right_foot=(0, 0, 10, 0), hand=(14, -2, 24), thumb=(-.5, .8, -.3), elbow=(.3, -.9, .1), left=(-9, 4, 32), left_thumb=(.5, .8, -.3), left_elbow=(-.2, -.8, .5)),
    key(.7, hips=(32, 3, 0), chest=(48, 5, 0), weight=(-3, 9, -8), right_foot=(0, 0, 16, 0), hand=(16, -6, 12), thumb=(-.5, .8, -.2), elbow=(.5, -.8, -.4), left=(-6, 6, 38), left_thumb=(.5, .8, -.3), left_elbow=(-.1, -.7, .7)),
    key(1, hips=(-30, 9, 0), chest=(-48, 15, 3), weight=(1, 12, 13), left_foot=(18, 0, -4, 0), right_foot=(0, 0, -30, 46), hand=(4, 4, 70), thumb=(-.9, .4, 0), left=(-13, 2, 22), left_thumb=(.4, .8, -.3), left_elbow=(-.5, -.85, 0)),
    key(1.5, hips=(-33, 9, 0), chest=(-54, 16, 3), weight=(1, 12, 14), left_foot=(18, 0, -4, 0), right_foot=(0, 0, -32, 48), hand=(2, 4, 72), thumb=(-.95, .3, 0), left=(-13, 2, 22), left_thumb=(.4, .8, -.3), left_elbow=(-.5, -.85, 0)),
    key(2.2, hips=(-2, 5, 0), chest=(0, 8, 0), weight=(0, 8, 3), left_foot=(18, 0, -4, 0), right_foot=(0, 0, 0, 8), hand=(13, 0, 28), thumb=(-.5, .8, -.3), elbow=(.3, -.9, .2), left=(-10, 3, 30), left_thumb=(.5, .8, -.3), left_elbow=(-.3, -.8, .4)),
])

DRAWN = dict(hips=(44, -2, 0), chest=(72, -3, 0), weight=(-2, 5, -1), left_foot=(12, 0, 6, 0), right_foot=(0, 0, 34, 0), left=(-3, 3, 76), left_thumb=(.1, 1, 0), draw=1)
MOTIONS['bow_aim'] = dict(about='A bow: side on, the arrow laid on, then the bow pushed out as the string comes back to the cheek', part=AIM,
    weapons=[57, 59, 62], solve=[57], armed=False, keys=[
    key(.34, hips=(24, 0, 0), chest=(34, 2, 0), weight=(-1, 3, -2), left_foot=(12, 0, 6, 0), hand=(-2, -12, 36), thumb=(-.2, 1, 0), left=(-6, -12, 50), left_thumb=(.2, 1, 0), draw=.8),
    key(.55, hips=(36, -1, 0), chest=(52, 0, 0), weight=(-1, 4, -2), left_foot=(12, 0, 6, 0), right_foot=(0, 0, 20, 0), hand=(1, 0, 42), thumb=(-.1, 1, 0), left=(-5, 2, 60), left_thumb=(.1, 1, 0), draw=1),
    key(1, **DRAWN, hand=(8, 7, 11), thumb=(0, 1, 0), elbow=(.25, .12, -.96)),
])
MOTIONS['bow_loose'] = dict(about='and let go: the string hand flies back past the ear', part=LOOSE,
    weapons=[57, 59, 62], solve=[57], armed=False, recovers=18, keys=[
    key(0, **DRAWN, hand=(8, 7, 11), thumb=(0, 1, 0), elbow=(.25, .12, -.96)),
    key(1.1, **{**DRAWN, 'left': (-5, 1, 77), 'chest': (76, -3, 0)}, hand=(16, 8, -4), thumb=(0, 1, 0), elbow=(.2, .1, -.97)),
    key(2.1, **{**DRAWN, 'left': (-6, 0, 76), 'chest': (74, -3, 0)}, hand=(18, 4, -4), thumb=(0, 1, 0), elbow=(.2, 0, -.97)),
])

SHOULDERED = dict(hips=(22, 1, 0), chest=(34, 3, 0), weight=(-1, 5, 2), left_foot=(12, 0, 4, 0), right_foot=(0, 0, 16, 0), blade=(0, 1, 0), edge=(0, 0, 1), edge_sure=3.2, elbow=(.6, -.75, .2))
MOTIONS['crossbow_aim'] = dict(about='A crossbow: up to the shoulder, and along it', part=AIM,
    weapons=[60], armed=False, keys=[
    key(.45, hips=(14, 1, 0), chest=(22, 2, 0), weight=(0, 3, 0), left_foot=(12, 0, 4, 0), right_foot=(0, 0, 8, 0), blade=(0, 1, .25), edge=(-.1, -.2, 1), butt=(-3, -14, 15), elbow=(.5, -.85, .1)),
    key(1, **SHOULDERED, butt=(-4, -7, 12)),
])
MOTIONS['crossbow_loose'] = dict(about='and its kick', part=LOOSE, weapons=[60], armed=False, recovers=16, keys=[
    key(0, **SHOULDERED, butt=(-4, -7, 12)),
    key(1, **{**SHOULDERED, 'chest': (37, -1, 0), 'weight': (-1, 5, 0), 'blade': (0, 1, -.12), 'edge': (0, .12, 1)}, butt=(-4, -6, 10)),
    key(2, **SHOULDERED, butt=(-4, -7, 12)),
])
