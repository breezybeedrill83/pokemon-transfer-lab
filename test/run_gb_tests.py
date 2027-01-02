#!/usr/bin/env python3
"""Gen 1/2 tests for lib/gb.c: boxes, trades, and the Time Capsule.

Needs saves (copies) in test/gb: red, blue, yellow, gold, silver, crystal (.sav).
With PKHEX_CHECK set to the PKHeX checker (test/pkhex), also compares every
box slot and every Time Capsule conversion with PKHeX.
"""
import os, shutil, subprocess, sys, tempfile
from collections import Counter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GB = os.path.join(ROOT, "test", "gb")
TOOL = os.path.join(ROOT, "gbtool")
PKC = os.environ.get("PKHEX_CHECK")
GAMES = ["red", "blue", "yellow", "gold", "silver", "crystal"]
fails = 0

def run(*a):
    return subprocess.run([TOOL] + list(a), capture_output=True, text=True, check=True).stdout

def check(name, ok):
    global fails
    print(("ok   " if ok else "FAIL ") + name)
    fails += not ok

subprocess.run(["gcc", "-std=c99", "-O2", "-Wall", "-o", TOOL, os.path.join(ROOT, "tools/gbtool.c"),
                os.path.join(ROOT, "lib/common.c"), os.path.join(ROOT, "lib/gb.c")], check=True)
games = [g for g in GAMES if os.path.exists(os.path.join(GB, g + ".sav"))]
if not games:
    print("no saves in test/gb; nothing to test"); sys.exit(0)

for g in games:
    out = run("info", os.path.join(GB, g + ".sav"))
    check(f"{g}: opens ({out.split(chr(10))[0]})", out.startswith("game"))

tmp = tempfile.mkdtemp()
for g in games:
    shutil.copy(os.path.join(GB, g + ".sav"), tmp)
P = lambda g: os.path.join(tmp, g + ".sav")
count = lambda g: int(run("info", P(g)).split("total ")[1].split()[0])
before = {g: count(g) for g in games}

if {"red", "blue"} <= set(games):
    out = run("movebox", P("red"), "1", P("blue"), "9")
    check("Red -> Blue box trade: " + out.strip(), out.startswith("moved 20"))
    check("Red lost 20, Blue gained 20", count("red") == before["red"] - 20 and count("blue") == before["blue"] + 20)
    run("move", P("blue"), "9", "1", P("blue"), "12")
    check("move within Blue keeps the total", count("blue") == before["blue"] + 20)
if {"gold", "crystal"} <= set(games):
    out = run("movebox", P("gold"), "13", P("crystal"), "1")
    check("Gold -> Crystal box trade with no room: " + out.strip(), out.startswith("moved 0"))
    out = run("movebox", P("crystal"), "1", P("gold"), "13")
    check("Crystal -> Gold fills free slots (9 + 14): " + out.strip(), out.startswith("moved 20") or out.startswith("moved 2"))
if {"yellow", "silver"} <= set(games):
    out = run("xferbox", P("yellow"), "1", P("silver"), "13")
    check("Time Capsule Yellow -> Silver: " + out.split(" why")[0], not out.startswith("moved 0"))
    out = run("xferbox", P("silver"), "1", P("yellow"), "11")
    check("Time Capsule Silver -> Yellow (Gen 2 moves/species stay): " + out.split(" why")[0], not out.startswith("moved 0"))
    reasons = Counter(int(x) for x in out.split("why")[1].split())
    print("     reasons:", dict(reasons), "(0 moved, 10 species, 11 move, 6 full)")

check("nothing lost overall", sum(count(g) for g in games) == sum(before.values()))
for g in games:
    out = run("info", P(g))
    check(f"{g}: still opens and reseals unchanged", out.startswith("game") and "reseal same" in out)

if PKC and os.path.exists(PKC):
    out = subprocess.run([PKC, "verify"] + [P(g) for g in games], capture_output=True, text=True).stdout
    check("PKHeX: all checksums valid", out.count("checksums=valid") == len(games))
    for g in games:
        check(f"PKHeX: {g} every slot agrees", run("slots", P(g)).splitlines() == open(P(g) + ".pkhex.txt").read().splitlines())
    n = same = 0
    for g in games:
        for line in subprocess.run([PKC, "conv12all", os.path.join(GB, g + ".sav")], capture_output=True, text=True).stdout.splitlines():
            b, s, h, ot, nk = line.split(":")
            m = run("conv", os.path.join(GB, g + ".sav"), b, s).strip()
            if m.startswith("refused"):
                continue
            md, mot, mnk = m.split(":")
            n += 1
            a, mm = bytes.fromhex(h), bytes.fromhex(md)
            if len(a) == 33:      # Gen 2 -> 1: the Lab gives full HP where PKHeX leaves 0
                a, mm = a[:1] + a[3:], mm[:1] + mm[3:]
            same += a == mm and mot == ot[:22] and mnk == nk[:22]
    check(f"PKHeX: Time Capsule conversions identical apart from HP ({same}/{n})", n > 0 and same == n)
else:
    print("(set PKHEX_CHECK to compare with PKHeX)")

shutil.rmtree(tmp)
print("all passed" if not fails else f"{fails} FAILED")
sys.exit(1 if fails else 0)
