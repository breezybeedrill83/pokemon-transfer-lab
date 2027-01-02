#!/usr/bin/env python3
"""Summary screen data (lib/summary.c) compared with PKHeX for every boxed
Pokemon in the saves in test/gb, test/g3, test/real and test/ds: species,
level, EXP, item, trainer ID, friendship, nature, ability, ball, language,
game, met level, gender, shiny, moves with PP and PP Ups, stats, IVs, EVs,
nickname and OT name. Needs PKHEX_CHECK (test/pkhex)."""
import os, glob, subprocess, sys, unicodedata
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PKC = os.environ.get("PKHEX_CHECK")
if not PKC: print("set PKHEX_CHECK"); sys.exit(0)
TOOL = os.path.join(ROOT, "sumtool")
subprocess.run(["gcc", "-std=c99", "-O2", "-o", TOOL] + [os.path.join(ROOT, p) for p in ("tools/sumtool.c", "lib/summary.c",
    "lib/evolve.c", "lib/items.c", "lib/common.c", "lib/gb.c", "lib/g3.c", "lib/nds.c", "lib/xfer34.c", "lib/xfer45.c")], check=True)
def norm(s):
    s = s.replace("♂", "M").replace("♀", "F").replace("’", "'").replace("×", "X")
    # glyphs the screen font lacks show as '?'; others fold to plain letters
    s = "".join("?" if 0x2460 <= ord(c) <= 0x24FF else unicodedata.normalize("NFKD", c) for c in s)
    out = ""
    for c in s:
        if unicodedata.combining(c): continue
        if 0xFF01 <= ord(c) <= 0xFF5E: c = chr(ord(c) - 0xFEE0)
        if c == "\u3000": c = " "
        c = c.upper()
        out += c if 32 <= ord(c[0]) < 127 else "?"
    out = out.rstrip()
    return out.replace("*", "TRAINER") if out.startswith("*") else out
fails = 0
saves = sorted(sum([glob.glob(os.path.join(ROOT, "test", d, "*.sav")) for d in ("gb", "g3", "real", "ds")], []))
for sv in saves:
    a = subprocess.run([PKC, "summary", sv], capture_output=True, text=True).stdout.splitlines()
    b = subprocess.run([TOOL, sv], capture_output=True, text=True).stdout.splitlines()
    bad = len(a) != len(b)
    for x, y in zip(a, b):
        xs, ys = x.split(" | "), y.split(" | ")
        if x != y and not (len(xs) == 3 and len(ys) == 3 and xs[0] == ys[0] and norm(xs[1]) == ys[1].rstrip() and norm(xs[2]) == ys[2].rstrip()):
            bad += 1
            if bad < 3: print("   ", x, "\n   ", y)
    print(("ok   " if not bad else "FAIL ") + f"{os.path.relpath(sv, ROOT)}: {len(a)} Pokemon")
    fails += bad > 0
print("all passed" if not fails else f"{fails} FAILED")
sys.exit(1 if fails else 0)
