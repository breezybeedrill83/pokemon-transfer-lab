#!/usr/bin/env python3
"""Gen 4/5 tests for lib/nds.c and lib/xfer45.c.

Also Gen 3 -> 4 (lib/xfer34.c) with Gen 3 saves in test/g3, test/real, test/saves.

Needs DS saves (copies) in test/ds: diamond, pearl, platinum, heartgold,
soulsilver, black, white, black2, white2 (.sav). Builds ndstool.

If PKHEX_CHECK points to the PKHeX checker (pkc, see test/pkhex/), it also
checks every result against PKHeX: checksums, every box slot, and the
Gen 4 -> 5 conversion of every eligible Pokemon byte for byte.
"""
import os, shutil, subprocess, sys, tempfile
from collections import Counter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DS = os.path.join(ROOT, "test", "ds")
TOOL = os.path.join(ROOT, "ndstool")
PKC = os.environ.get("PKHEX_CHECK")
GEN4 = ["diamond", "pearl", "platinum", "heartgold", "soulsilver"]
GEN5 = ["black", "white", "black2", "white2"]
fails = 0

def run(*a):
    return subprocess.run([TOOL] + list(a), capture_output=True, text=True, check=True).stdout

def check(name, ok):
    global fails
    print(("ok   " if ok else "FAIL ") + name)
    fails += not ok

def slots(path):
    return Counter(":".join(l.split(":")[2:4]) for l in run("slots", path).splitlines())

subprocess.run(["gcc", "-std=c99", "-O2", "-Wall", "-o", TOOL, os.path.join(ROOT, "tools/ndstool.c"),
                os.path.join(ROOT, "lib/nds.c"), os.path.join(ROOT, "lib/common.c"), os.path.join(ROOT, "lib/xfer45.c"),
                os.path.join(ROOT, "lib/xfer34.c"), os.path.join(ROOT, "lib/g3.c")], check=True)
G3SAVES = sorted(sum([[os.path.join(ROOT, "test", d, f) for f in os.listdir(os.path.join(ROOT, "test", d)) if f.endswith(".sav")]
                      for d in ("g3", "real", "saves") if os.path.isdir(os.path.join(ROOT, "test", d))], []))
games = [g for g in GEN4 + GEN5 if os.path.exists(os.path.join(DS, g + ".sav"))]
if not games:
    print("no saves in test/ds; nothing to test")
    sys.exit(0)

# 1. every save opens, every Pokemon's checksum is good, resealing changes nothing
for g in games:
    out = run("info", os.path.join(DS, g + ".sav"))
    check(f"{g}: opens, no bad Pokemon, reseal unchanged", "bad 0" in out and "reseal same" in out)

tmp = tempfile.mkdtemp()
for g in games:
    shutil.copy(os.path.join(DS, g + ".sav"), tmp)
P = lambda g: os.path.join(tmp, g + ".sav")
before = {g: slots(P(g)) for g in games}

# 2. moves and transfers on copies
if {"platinum", "heartgold"} <= set(games):
    check("Pt -> HGSS box move", "moved" in run("movebox", P("platinum"), "17", P("heartgold"), "17"))
if {"black", "white2"} <= set(games):
    check("BW -> B2W2 box move", "moved" in run("movebox", P("black"), "1", P("white2"), "22"))
if {"platinum", "black2"} <= set(games):
    out = run("xferbox", P("platinum"), "2", P("black2"), "22")
    check("Pt -> B2W2 box transfer moved some", not out.startswith("moved 0"))
if {"heartgold", "black"} <= set(games):
    subprocess.run([TOOL, "xfer", P("heartgold"), "1", "25", P("black"), "23", "6"], check=True)
    check("HGSS -> BW single transfer", True)

if G3SAVES and {"diamond", "heartgold"} <= set(games):
    g3copy = os.path.join(tmp, "g3.sav")
    shutil.copy(G3SAVES[0], g3copy)
    g3before = subprocess.run([TOOL, "conv34", g3copy, "1", "1"], capture_output=True, text=True).stdout
    out = run("xfer34box", g3copy, "1", P("diamond"), "17")
    check("Gen 3 -> DP box transfer (Pal Park) moved some", not out.startswith("moved 0"))
    after_g3 = run("conv34", g3copy, "1", "1")
    check("moved Pokemon are gone from the Gen 3 save", g3before.startswith("refused") or after_g3.startswith("refused 1"))

# 3. nothing lost or duplicated
after = {g: slots(P(g)) for g in games}
gained = sum(after.values(), Counter()) - sum(before.values(), Counter())
lost = sum(before.values(), Counter()) - sum(after.values(), Counter())
check("no DS Pokemon lost or duplicated (only Pal Park arrivals added)", not lost and all(v == 1 for v in gained.values()))
for g in games:
    check(f"{g}: still opens, no bad Pokemon, checksums sealed", "bad 0" in run("info", P(g)) and "reseal same" in run("info", P(g)))

# 4. Gen 4 -> 5 refusals: HM knowers and Eggs stay, and are reported
reasons = Counter()
for g in [x for x in GEN4 if x in games]:
    for line in run("slots", os.path.join(DS, g + ".sav")).splitlines():
        b, s = line.split(":")[:2]
        out = run("conv45", os.path.join(DS, g + ".sav"), b, s)
        if out.startswith("refused"):
            reasons[int(out.split()[1])] += 1
print("     refusals by reason (3 egg, 4 HM, 5 item):", dict(reasons))
check("some HM knowers were refused", reasons[4] > 0)

# 5. PKHeX cross-check
if PKC and os.path.exists(PKC):
    out = subprocess.run([PKC, "verify"] + [P(g) for g in games], capture_output=True, text=True).stdout
    check("PKHeX: all checksums valid", out.count("checksums=valid") == len(games))
    for g in games:
        mine = run("slots", P(g)).splitlines()
        theirs = open(P(g) + ".pkhex.txt").read().splitlines()
        check(f"PKHeX: {g} every slot agrees", mine == theirs)
    n = same = 0
    for g in [x for x in GEN4 if x in games]:
        conv = subprocess.run([PKC, "conv45all", os.path.join(DS, g + ".sav")], capture_output=True, text=True).stdout
        for line in conv.splitlines():
            b, s, h = line.split(":")
            m = run("conv45", os.path.join(DS, g + ".sav"), b, s).strip()
            if m.startswith("refused"):
                continue
            n += 1
            same += m == h
    check(f"PKHeX: Gen 4 -> 5 conversion identical ({same}/{n})", n > 0 and same == n)
    n = same = 0
    for sv in G3SAVES:
        conv = subprocess.run([PKC, "conv34all", sv], capture_output=True, text=True).stdout
        for line in conv.splitlines():
            b, s, h = line.split(":")
            m = run("conv34", sv, b, s).strip()
            if m.startswith("refused"):
                continue
            n += 1
            same += m == h
    if G3SAVES:
        check(f"PKHeX: Gen 3 -> 4 conversion identical ({same}/{n})", n > 0 and same == n)
    if G3SAVES and "diamond" in games:
        legal = subprocess.run([PKC, "legal", P("diamond"), "17", "18"], capture_output=True, text=True).stdout
        orig = subprocess.run([PKC, "legal", os.path.join(DS, "diamond.sav"), "17", "18"], capture_output=True, text=True).stdout
        check("PKHeX: no new illegal Pokemon after Pal Park", legal.count("ILLEGAL") <= orig.count("ILLEGAL"))
else:
    print("(set PKHEX_CHECK to the PKHeX checker to compare with PKHeX)")

shutil.rmtree(tmp)
print("all passed" if not fails else f"{fails} FAILED")
sys.exit(1 if fails else 0)
