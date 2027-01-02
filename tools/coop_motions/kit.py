"""kit.py: the co-op figure's code (kit.c) from Python, and the disc's weapons as it needs them.

The folder of files from the disc (KF4_COOP_FILES) holds menu/equip/'s members in eq/, and item_arm/'s and the item tables in arm/."""
import ctypes as C, os, struct, subprocess, tempfile
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = os.path.join(HERE, '..', '..', 'game')
FILES = os.environ.get('KF4_COOP_FILES', '.')
JOINTS = ['raise', 'across', 'turn', 'bend', 'roll', 'wrist_up', 'wrist_in']
CHANNELS = (['hips_yaw', 'hips_pitch', 'hips_roll', 'chest_yaw', 'chest_pitch', 'chest_roll', 'hips_left', 'hips_down', 'hips_ahead'] +
            [f'{s}_foot_{k}' for s in ('right', 'left') for k in ('ahead', 'left', 'yaw', 'heel')] +
            [f'{s}_{j}' for s in ('right', 'left') for j in JOINTS] + ['tilt', 'right_slide', 'left_slide', 'looks', 'draw'])
AT = {n: i for i, n in enumerate(CHANNELS)}
KEY, ALL = len(CHANNELS), len(CHANNELS) + 4
HIPS, RTH, RSH, RFT, LTH, LSH, LFT, WAIST, CHEST, NECK, HEAD, RSHO, RARM, RFOR, RHAND, RHELD, LSHO, LARM, LFOR, LHAND, LHELD = range(21)
STRIKE, AIM, LOOSE = range(3)

def build():
    out = os.path.join(tempfile.gettempdir(), f'coop_kit_{os.getuid()}.so')
    units = ['gait', 'leg', 'sway', 'pose', 'swing', 'arm', 'turn', 'trunk', 'joints', 'motions', 'clear', 'figure', 'hand']
    source = [os.path.join(HERE, 'kit.c')] + [os.path.join(GAME, f'coop_{u}.c') for u in units]
    if not os.path.exists(out) or any(os.path.getmtime(s) > os.path.getmtime(out) for s in source):
        made = f'{out}.{os.getpid()}'
        subprocess.run(['clang', '-O2', '-fPIC', '-shared', '-I' + GAME, *source, '-lm', '-o', made], check=True)
        os.replace(made, out)
    lib = C.CDLL(out)
    lib.kit_open.restype = C.c_void_p
    lib.kit_open.argtypes = [C.c_char_p, C.c_char_p, C.c_int, C.c_int] + [C.c_float] * 4
    lib.kit_length.restype = lib.kit_when.restype = C.c_float
    return lib

LIB = build()

def _table(name):
    return open(f'{FILES}/arm/{name}.prm', 'rb').read()

class Weapon:
    """a weapon by its number in weapon_defs (0 to 62)"""
    def __init__(self, index):
        r = _table('item_wpn')[index * 0x90:]
        self.index, self.hands, self.stance = index, r[0x63], r[0x7c]
        self.hit = struct.unpack_from('<2H', r, 0x78)
        self.number = struct.unpack_from('<H', _table('item_nam'), (150 + index) * 64 + 0x30)[0]
        self.arm = f'{FILES}/arm/i{self.number:04d}.arm'

def _floats(a):
    return a.ctypes.data_as(C.POINTER(C.c_float))

class Figure:
    def __init__(self, weapon, ahead=0.0, aside=0.0, stance=None):
        self.weapon = weapon
        self.kit = C.c_void_p(LIB.kit_open(f'{FILES}/eq/a{weapon.stance if stance is None else stance:03d}.mi2'.encode(), weapon.arm.encode(), weapon.number,
                                           weapon.hands, *weapon.hit, ahead, aside))
        tip = np.zeros(3, np.float32)
        LIB.kit_tip(self.kit, _floats(tip))
        self.tip = tip
        handle = np.zeros(4, np.float32)
        LIB.kit_handle(self.kit, _floats(handle))
        self.middle, self.radius, angle = handle[:2], handle[2], handle[3]
        self.cuts = np.array([-np.sin(angle), np.cos(angle), 0.])  # the way its edge is, in the bone that is held
    def set(self, part, settles, keys):
        """keys: rows of when and KEY channels"""
        k = np.ascontiguousarray(keys, np.float32)
        LIB.kit_set(self.kit, part, C.c_float(settles), len(k), _floats(k))
    def length(self, part=STRIKE):
        return LIB.kit_length(self.kit, part)
    def when(self, key, part=STRIKE):
        return LIB.kit_when(self.kit, part, key)
    def play(self, part, first, step, count, look=0.0):
        """bones (frames, 21, 4, 4), joints in degrees (frames, 2, 7), poses"""
        b, j, p = np.zeros((count, 21, 4, 4), np.float32), np.zeros((count, 2, 7), np.float32), np.zeros((count, ALL), np.float32)
        LIB.kit_play(self.kit, part, C.c_float(look), C.c_float(first), C.c_float(step), count, _floats(b), _floats(j), _floats(p))
        return b, np.degrees(j), p
