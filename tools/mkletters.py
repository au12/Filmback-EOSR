#!/usr/bin/env python3
"""mkletters.py SEMIBOLD.ttf BOLD.ttf - makes app/letters.c: the letters on the
screens and on the cartridges, as outlines, so that they can be drawn at any size.

The result is in the repository, so this only has to run again after a change
in here. It needs fonttools, and the fonts Barlow Condensed SemiBold and Bold (OFL,
by the Barlow Project Authors).

A letter is a list of corners, one to a word: x + 2048 (12 bits), y + 1024 (12
bits), 1 << 24 if the line goes through it (if not, it only pulls the line
towards itself), 1 << 25 at the end of each closed line. In 1/1000ths of the letters'
size, as in the font. Then come pairs that stand closer together or farther apart than
others.

GPL-2.0-or-later. Part of Filmback.
"""
import os
import sys

from fontTools.ttLib import TTFont

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "app", "letters.c")
# what a program writes as 1 and 2: a real minus, and an apostrophe that is one
CHARS = [chr(c) for c in range(32, 127)] + ["\u2013", "\u2019"]


def pairs(f, names):
    """How much closer (below zero) two letters stand, for those that matter."""
    table, out = f["GPOS"].table, {}
    looks = sorted({i for r in table.FeatureList.FeatureRecord if r.FeatureTag == "kern" for i in r.Feature.LookupListIndex})
    for i in looks:
        subs = []
        for s in table.LookupList.Lookup[i].SubTable:
            s = getattr(s, "ExtSubTable", s)
            if s.LookupType == 2:
                subs.append(s)
        for a in names:
            for b in names:
                if (a, b) in out:
                    continue
                for s in subs:
                    if a not in s.Coverage.glyphs:
                        continue
                    if s.Format == 1:
                        got = [p.Value1 for p in s.PairSet[s.Coverage.glyphs.index(a)].PairValueRecord if p.SecondGlyph == b]
                        if not got:
                            continue
                        v = got[0]
                    else:
                        v = s.Class1Record[s.ClassDef1.classDefs.get(a, 0)].Class2Record[s.ClassDef2.classDefs.get(b, 0)].Value1
                    out[a, b] = getattr(v, "XAdvance", 0) if v else 0
                    break
    return out


def face(o, path, name):
    f = TTFont(path)
    cmap, glyf = f.getBestCmap(), f["glyf"]
    names = [cmap[ord(c)] for c in CHARS]
    words, at, far = [], [], []
    for n in names:
        at.append(len(words))
        far.append(f["hmtx"][n][0])
        xy, ends, flags = glyf[n].getCoordinates(glyf)
        for i, (x, y) in enumerate(xy):
            words.append((x + 2048) | (y + 1024) << 12 | (flags[i] & 1) << 24 | (i in ends) << 25)
    at.append(len(words))
    kern, k_at, k = pairs(f, names), [], []
    for a in names:
        k_at.append(len(k) // 2)
        for i, b in enumerate(names):
            v = kern.get((a, b), 0)
            if abs(v) >= 4:
                k += [i, max(-127, min(127, v)) & 255]
    k_at.append(len(k) // 2)

    def put(kind, what, values, form, across):
        o.write("static const %s %s_%s[] = {" % (kind, name, what))
        for i, v in enumerate(values):
            o.write(("\n    " if i % across == 0 else " ") + form % v + ",")
        o.write("\n};\n")
    put("uint32_t", "line", words, "0x%07X", 12)
    put("uint16_t", "at", at, "%d", 24)
    put("uint16_t", "far", far, "%d", 24)
    put("uint16_t", "pair_at", k_at, "%d", 24)
    put("uint8_t", "pair", k, "%d", 32)
    print(name, len(words), "corners,", len(k) // 2, "pairs,", len(words) * 4 + 2 * len(at) * 3 + len(k), "bytes")


with open(OUT, "w") as o:
    o.write("/* letters.c - made by tools/mkletters.py: Barlow Condensed SemiBold and Bold (OFL, docs/OFL.txt) as outlines. */\n#include \"draw.h\"\n\n")
    face(o, sys.argv[1], "semi")
    face(o, sys.argv[2], "bold")
    o.write("\nconst face faces[2] = { { semi_line, semi_at, semi_far, semi_pair_at, semi_pair }, { bold_line, bold_at, bold_far, bold_pair_at, bold_pair } };\n")
