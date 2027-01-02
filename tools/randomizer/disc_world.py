"""What the disc says about the world: every map's items, objects, creatures, links and scripts (for the randomizer's
list of places). Layouts: decomp/src/game/map/map.h, model/model.h, entity/entity.h, script/script.h.

    python3 tools/randomizer/disc_world.py --disc <image.iso> --map 99 [--scripts]
"""
import argparse
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tools"))
from make_disc_fixes import Iso  # noqa: E402

KINDS = {1: "door", 2: "door2", 6: "door6", 0x11: "door11", 3: "holder", 4: "chest", 5: "fade", 7: "toggle", 8: "switch",
         9: "light", 10: "touch", 0xB: "sign", 0xC: "symbol", 0xD: "pedestal", 0xE: "sinker", 0xF: "ladder",
         0x10: "shooter", 0x12: "pitfall", 0x13: "socket", 0x14: "save", 21: "container", 0x1D: "pulse", 0x1E: "pivot",
         0x1F: "fadeobj"}
BLOCKS = {0: "status", 1: "camera", 2: "player", 3: "view", 4: "items", 5: "trade1", 6: "trade2", 7: "trade3", 8: "trade4",
          9: "spells", 10: "mapflag", 11: "story", 12: "group", 15: "value", 16: "weapon", 46: "pad"}
COMPARE = ("==", "!=", ">", "<", ">=", "<=")
OPERATORS = "+ - * / % << >> & |".split()


def command_names():
    """number -> name, from the decomp's handler tables"""
    text = open(os.path.join(REPO, "decomp/src/game/script/script_tables.c")).read()
    names = {}
    for base, table in ((0, "general"), (100, "world"), (200, "entity")):
        body = text[text.index("script_%s_command_handlers[0x64] = {" % table):]
        body = body[:body.index("};")]
        for i, name in enumerate(re.findall(r"ScriptCmd_(\w+)", body)):
            names[base + i] = name
    return names


def glyph_text(data, at, limit=400):
    out = []
    while len(out) < limit and at + 2 <= len(data):
        code = struct.unpack_from("<H", data, at)[0]
        at += 2
        if code == 0xFFFF:
            break
        out.append(chr(code - 0x800 + 32) if 0x800 <= code < 0x860 else "/" if code >= 0x8000 else "~")
    return "".join(out)


class Map:
    """One map file, its records as plain dicts."""

    def __init__(self, number, data):
        self.number, self.data = number, data
        u16 = lambda at: struct.unpack_from("<H", data, at)[0]
        s16 = lambda at: struct.unpack_from("<h", data, at)[0]
        f4 = lambda at: struct.unpack_from("<4f", data, at)
        records, blocks, objects, spawns, items = struct.unpack_from("<5H", data, 0x3C)
        self.start = f4(0x60)
        at = 0x17C0
        self.records = [dict(low=f4(at + i * 0x80 + 0x0)[:3], raw=data[at + i * 0x80:at + i * 0x80 + 0x80],
                             flag_bit=data[at + i * 0x80 + 0x38], needs=data[at + i * 0x80 + 0x39],
                             origin=data[at + i * 0x80 + 0x3A]) for i in range(records)]
        at += records * 0x80
        self.flag_blocks = data[at:at + blocks * 0x40]
        at += blocks * 0x40
        self.origins = [struct.unpack_from("<3fH", data, at + i * 16) for i in range(32)]
        at += 0x200
        self.objects = []
        for i in range(objects):
            o = at + i * 0x80
            self.objects.append(dict(index=i, pos=f4(o)[:3], turn=f4(o + 0x10)[1], defn=u16(o + 0x30), flags=struct.unpack_from("<Q", data, o + 0x38)[0],
                                     id=data[o + 0x3A], use=u16(o + 0x40), broken=u16(o + 0x42), item_use=u16(o + 0x58),
                                     params=struct.unpack_from("<8h", data, o + 0x44), offset=o))
        at += objects * 0x80
        self.spawns = []
        for i in range(spawns):
            o = at + i * 0x60
            self.spawns.append(dict(index=i, pos=f4(o)[:3], type=u16(o + 0x30), death=u16(o + 0x36), item=u16(o + 0x38),
                                    flags=struct.unpack_from("<Q", data, o + 0x38)[0], id=data[o + 0x3C], mode=data[o + 0x40],
                                    variant=data[o + 0x41], talk=u16(o + 0x4E), chance=data[o + 0x52], item_use=u16(o + 0x58), offset=o))
        at += spawns * 0x60
        self.items = []
        for i in range(items):
            o = at + i * 0x40
            self.items.append(dict(index=i, pos=f4(o)[:3], item=u16(o + 0x30), kind=u16(o + 0x32), script=u16(o + 0x34), cap=data[o + 0x36],
                                   chance=data[o + 0x37], group=data[o + 0x38], id=data[o + 0x3F], offset=o))
        at += items * 0x40
        self.item_kinds = []
        for i in range(32):
            kind = s16(at + i * 2)
            if kind < 0:
                break
            self.item_kinds.append(kind)
        self.script_at = struct.unpack_from("<i", data, 0x4C)[0]

    def links(self):
        """map -> the origin indices of it that some record uses"""
        out = {}
        for r in self.records:
            if r["origin"] != 0xFF and r["origin"] < 32:
                out.setdefault(self.origins[r["origin"]][3], set()).add(r["origin"])
        return out


class World:
    def __init__(self, path):
        iso = Iso(path)
        members = iso.members("DATA/KF4.DAT")
        self.names = command_names()
        self.maps = {int(k[:3]): Map(int(k[:3]), iso.read(v)) for k, v in members.items() if re.fullmatch(r"\d{3}\.map", k)}
        d = iso.read(members["param/item_nam.prm"])
        self.item_names = [glyph_text(d, i * 0x40, 23).strip() for i in range(len(d) // 0x40)]
        self.item_model = [struct.unpack_from("<H", d, i * 0x40 + 0x30)[0] for i in range(len(d) // 0x40)]
        d = iso.read(members["param/item_cmn.prm"])
        self.item_common = [d[i * 0x20:(i + 1) * 0x20] for i in range(len(d) // 0x20)]
        text = iso.read(members["font.txc"])
        self.text = text
        self.message_base = None
        d = iso.read(members["param/obj.prm"])
        self.defs = [d[i * 0x80:(i + 1) * 0x80] for i in range(len(d) // 0x80)]
        self.creatures = iso.read(members["param/chr.prm"])

    def message(self, number):
        at = (number + 1) * 4
        if number < 0 or at + 4 > len(self.text):
            return "?"
        offset = struct.unpack_from("<i", self.text, at)[0]
        return glyph_text(self.text, offset, 90) if 0 < offset < len(self.text) else "?"

    def item(self, number):
        name = self.item_names[number] if 0 <= number < len(self.item_names) else "?"
        return "%d %s" % (number, name)

    def kind(self, obj):
        return self.defs[obj["defn"]][0]

    def def_word(self, obj):
        return struct.unpack_from("<I", self.defs[obj["defn"]], 0)[0]

    def def_name(self, obj):
        return self.message(struct.unpack_from("<H", self.defs[obj["defn"]], 0x68)[0])

    # ---- scripts ----
    def _arg(self, word, value):
        kind, kind_type = word & 0xFF, (word >> 16) & 0xFF
        block = (word >> 8) & 0xFF
        if kind == 0:
            if word >> 16 == 6:
                return "%g" % struct.unpack("<f", struct.pack("<I", value))[0]
            return str(struct.unpack("<i", struct.pack("<I", value))[0])
        where = value
        if kind in (1, 0x11):
            name = BLOCKS.get(block, "block%d" % block)
            if name == "mapflag":
                text = "flag[%d:%d]" % (where // 64, where % 64)
            elif name == "items":
                text = "items[%s]" % self.item(where)
            elif name == "status" and where == 0x20:
                text = "item_used"
            else:
                text = "%s[%#x]" % (name, where)
        else:
            text = {2: "local", 3: "shared", 0x12: "local", 0x13: "shared"}.get(kind, "bad%d" % kind) + "[%d]" % where
        return ("&" if kind > 0x10 else "") + text

    def decode(self, m):
        """label -> lines of text, each (indent, text)"""
        data, at = m.data, m.script_at
        scripts, lines, ends = {}, None, []
        if at <= 0 or at + 4 > len(data):
            return scripts
        words = lambda i: struct.unpack_from("<I", data, i)[0]
        while at + 4 <= len(data):
            word = words(at)
            op, operand = word >> 16, word & 0xFFFF
            here = at
            at += 4
            while ends and ends[-1] <= here:
                ends.pop()
            pad = "  " * len(ends)
            if op == 0x190:
                if operand == 0x7FFE:
                    break
                lines = scripts.setdefault(operand, [])
                continue
            if lines is None:
                lines = scripts.setdefault(-1, [])
            if op == 0x191:
                lines.append(pad + "end")
            elif op in (0x194, 0x195):
                continue
            elif op == 0x197:
                lines.append(pad + "jump %+d" % struct.unpack("<h", struct.pack("<H", operand))[0])
            elif op == 0x192:
                count, skip = operand >> 8, words(at)
                at += 4
                parts = []
                for _ in range(count):
                    a, b, c, d, e = struct.unpack_from("<5I", data, at)
                    at += 20
                    parts.append("%s %s %s" % (self._arg(a, b), COMPARE[c] if c < 6 else "?", self._arg(d, e)))
                lines.append(pad + "if " + (" or " if operand & 0xFF == 0 else " and ").join(parts))
                ends.append(at + skip * 4)
                ends.sort(reverse=True)
            elif op == 0x196:
                end = at + operand * 4
                a, b = struct.unpack_from("<2I", data, at)
                at += 8
                text, want = self._arg(a, b) + " =", False
                while at < end:
                    if not want:
                        a, b = struct.unpack_from("<2I", data, at)
                        at += 8
                        text += " " + self._arg(a, b)
                    else:
                        w = words(at)
                        at += 4
                        if w & 0xFF == 0xFF:
                            break
                        text += " " + (OPERATORS[w >> 8] if w >> 8 < 9 else "?")
                    want = not want
                at = end
                lines.append(pad + text)
            elif op == 0x19D:
                at += (operand + 1) * 4
                lines.append(pad + "halt")
            else:
                args = []
                for _ in range(operand):
                    a, b = struct.unpack_from("<2I", data, at)
                    at += 8
                    args.append(self._arg(a, b))
                name = self.names.get(op, "op%d" % op)
                note = ""
                if name in ("ShowMessageBox", "ShowNotice") and args and args[0].isdigit():
                    note = '   "%s"' % self.message(int(args[0]))
                if name in ("AddItem", "DropItemFromEntity", "GetItemCount") and args and args[0].isdigit():
                    note = "   (%s)" % self.item(int(args[0]))
                lines.append(pad + "%s(%s)%s" % (name, ", ".join(args), note))
        return scripts


    def item_words(self, m):
        """Where the scripts of map m name items: a list of (script, command, file offset of the number, the number). The
        command is "items" for a reading of the item counts, or the name of a command, with its first argument."""
        data, at, script, out = m.data, m.script_at, -1, []
        words = lambda i: struct.unpack_from("<I", data, i)[0]

        def note(a):
            word, value = struct.unpack_from("<2I", data, a)
            if word & 0xFF in (1, 0x11) and BLOCKS.get((word >> 8) & 0xFF) == "items":
                out.append((script, "items", a + 4, value))

        while 0 < at and at + 4 <= len(data):
            word = words(at)
            op, operand = word >> 16, word & 0xFFFF
            at += 4
            if op == 0x190:
                if operand == 0x7FFE:
                    break
                script = operand
            elif op in (0x191, 0x194, 0x195, 0x197):
                continue
            elif op == 0x192:
                at += 4
                for _ in range(operand >> 8):
                    note(at)
                    note(at + 12)
                    at += 20
            elif op == 0x196:
                end = at + operand * 4
                note(at)
                at += 8
                while at < end:
                    note(at)
                    at += 8
                    if at >= end or words(at) & 0xFF == 0xFF:
                        break
                    at += 4
                at = end
            elif op == 0x19D:
                at += (operand + 1) * 4
            else:
                if operand and words(at) & 0xFF == 0:
                    out.append((script, self.names.get(op, "op%d" % op), at + 4, words(at + 4)))
                for i in range(operand):
                    note(at + i * 8)
                at += operand * 8
        return out


def describe(world, m, scripts):
    print("== map %03d  links %s  kinds %d" % (m.number, {k: sorted(v) for k, v in m.links().items()}, len(m.item_kinds)))
    at = lambda p: "(%6.0f %6.0f %6.0f)" % p
    for i in m.items:
        print("item  #%-3d id %-3d %s %-28s cap %d chance %d group %d script %d%s" % (
            i["index"], i["id"], at(i["pos"]), world.item(i["item"]), i["cap"], i["chance"], i["group"], i["script"],
            "" if world.item_model[i["item"]] in m.item_kinds else "  NO MODEL"))
    for o in m.objects:
        k = world.kind(o)
        if KINDS.get(k) in ("light", "fade", "pulse", "fadeobj") and not (o["use"] or o["item_use"] or o["broken"]):
            continue
        if k == 0 and not (o["use"] or o["item_use"] or o["broken"]):
            continue
        p = o["params"]
        extra = ""
        if k in (1, 2, 6, 0x11) and p[0]:
            extra = "KEY " + world.item(p[0])
        elif k in (3, 21) and p[0] or k == 4 and (p[0] or p[1] or p[2]):
            extra = "HOLDS " + world.item(p[0]) + (" KEY " + world.item(p[1]) if k == 4 and p[1] else "") + (" GOLD %d" % p[2] if k == 4 and p[2] else "")
        elif k == 0xD:
            extra = "TAKES " + world.item(p[0])
        print("obj   #%-3d id %-3d %s %-9s %-22s flags %010x use %d broken %d item_use %d %s" % (
            o["index"], o["id"], at(o["pos"]), KINDS.get(k, "k%d" % k), world.def_name(o), o["flags"], o["use"], o["broken"], o["item_use"], extra))
    for s in m.spawns:
        params = s["type"] * 0x450
        drop = struct.unpack_from("<H", world.creatures, params + 0x232)[0] if params + 0x240 <= len(world.creatures) else 0
        if s["item"] != 0xFFFF or s["death"] or s["talk"] or s["item_use"]:
            print("spawn #%-3d id %-3d %s type %-3d mode %d flags %016x death %d talk %d item_use %d chance %d %s" % (
                s["index"], s["id"], at(s["pos"]), s["type"], s["mode"], s["flags"], s["death"], s["talk"], s["item_use"], s["chance"],
                "ITEM " + world.item(s["item"]) if s["item"] != 0xFFFF else ""))
    if scripts:
        for label, lines in world.decode(m).items():
            print("script %d" % label)
            for line in lines:
                print("    " + line)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--disc", required=True)
    parser.add_argument("--map", type=int, action="append")
    parser.add_argument("--scripts", action="store_true")
    args = parser.parse_args()
    world = World(args.disc)
    for number in args.map or sorted(world.maps):
        describe(world, world.maps[number], args.scripts)


if __name__ == "__main__":
    main()
