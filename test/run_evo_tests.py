#!/usr/bin/env python3
"""Trade evolution tests for lib/evolve.c, checked with PKHeX.

Needs the PKHeX checker (PKHEX_CHECK, see test/pkhex) and saves in test/gb,
test/g3, test/ds. For each case PKHeX first makes a fixture (gives the
Pokemon an item, sets its level, clears the new species from the Pokedex),
then evotool evolves it as if just traded, and PKHeX checks the result: the
Pokemon is legal, the item went or stayed as the game does it, the move was
learned or not, and the Pokedex matches what PKHeX itself records.
"""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PKC = os.environ.get("PKHEX_CHECK")
TOOL = os.path.join(ROOT, "evotool")
if not PKC:
    print("set PKHEX_CHECK to the PKHeX checker"); sys.exit(0)
subprocess.run(["gcc", "-std=c99", "-O2", "-Wall", "-o", TOOL] + [os.path.join(ROOT, p) for p in (
    "tools/evotool.c", "lib/evolve.c", "lib/common.c", "lib/gb.c", "lib/g3.c", "lib/nds.c", "lib/xfer34.c", "lib/xfer45.c")], check=True)
fails = 0
def check(name, ok, info=""):
    global fails
    print(("ok   " if ok else "FAIL ") + name + ("" if ok else "  " + info))
    fails += not ok
def pkc(*a): return subprocess.run([PKC] + list(a), capture_output=True, text=True).stdout

def slot_of(save, species):
    if not os.path.exists(save + ".pkhex.txt"): pkc("verify", save)
    for l in open(save + ".pkhex.txt"):
        b, s, sp = l.split(":")[:3]
        if int(sp) == species: return int(b), int(s)

# save, species, item, level, args, forgets, expected species, item kept?, move expected in moves (or None)
CASES = [
    ("gb/red", 64, 0, 38, [], [], 65, None, 94, "Gen 1: Kadabra -> Alakazam, learns Psychic in a free slot"),
    ("gb/red", 64, 0, 0, ["tc"], [], 65, None, None, "Gen 1 over the Time Capsule still evolves"),
    ("gb/crystal", 95, 143, 36, [], [1], 208, False, 201, "Gen 2: Onix + Metal Coat -> Steelix, item used, Sandstorm in slot 1"),
    ("gb/crystal", 117, 151, 0, [], [], 230, False, None, "Gen 2: Seadra + Dragon Scale -> Kingdra"),
    ("gb/crystal", 137, 172, 0, [], [], 233, False, None, "Gen 2: Porygon + Up-Grade -> Porygon2"),
    ("gb/crystal", 123, 112, 0, [], [], 0, True, None, "Gen 2: Scyther holding an Everstone stays"),
    ("gb/crystal", 79, 82, 0, ["tc"], [], 0, True, None, "Gen 2: Slowpoke + King's Rock over the Time Capsule stays"),
    ("gb/crystal", 79, 82, 0, [], [], 199, False, None, "Gen 2: Slowpoke + King's Rock -> Slowking"),
    ("g3/emerald", 95, 199, 33, [], [2], 208, False, 201, "Gen 3: Onix + Metal Coat -> Steelix, Sandstorm in slot 2"),
    ("g3/emerald", 366, 193, 0, [], [], 368, False, None, "Gen 3: Clamperl + DeepSeaScale -> Gorebyss"),
    ("g3/emerald", 64, 195, 0, [], [], 0, True, None, "Gen 3: Kadabra holding an Everstone stays"),
    ("g3/emerald", 95, 199, 33, [], [0], 208, False, None, "Gen 3: Sandstorm offered and turned down"),
    ("g3/firered", 95, 199, 0, [], [], 208, None, None, "Gen 3 FireRed: Onix + Metal Coat -> Steelix"),
    ("ds/platinum", 112, 321, 42, [], [1], 464, False, 359, "Gen 4: Rhydon + Protector -> Rhyperior, Hammer Arm in slot 1"),
    ("ds/platinum", 356, 325, 0, [], [], 477, False, None, "Gen 4: Dusclops + Reaper Cloth -> Dusknoir"),
    ("ds/platinum", 64, 229, 0, [], [], 0, True, None, "Gen 4: Kadabra holding an Everstone stays"),
    ("ds/heartgold", 125, 322, 0, [], [], 466, False, None, "Gen 4 HGSS: Electabuzz + Electirizer -> Electivire"),
    # level 19 is below this Rhydon's met level, so PKHeX can't call the result legal; the moves are what's checked
    ("ds/black2", 112, 321, 19, [], [1, 2], 464, False, 184, "Gen 5: Rhyperior offered two moves at once, both taken (fixture level not legal)"),
    ("ds/black2", 349, 537, 0, [], [], 350, False, None, "Gen 5: Feebas + Prism Scale -> Milotic"),
    ("ds/black2", 588, 0, 0, ["616"], [], 589, None, None, "Gen 5: Karrablast traded for Shelmet -> Escavalier"),
    ("ds/black2", 616, 0, 0, ["588"], [], 617, None, None, "Gen 5: Shelmet traded for Karrablast -> Accelgor"),
    ("ds/black2", 588, 0, 0, [], [], 0, None, None, "Gen 5: Karrablast traded for something else stays"),
]

tmp = tempfile.mkdtemp()
for save, sp, item, level, args, forgets, want, kept, move, title in CASES:
    src = os.path.join(ROOT, "test", save + ".sav")
    if not os.path.exists(src): print("skip " + title); continue
    b, s = slot_of(src, sp)
    fix, lab = os.path.join(tmp, "fix.sav"), os.path.join(tmp, "lab.sav")
    prep = ["prep", src, fix, f"set:{b}:{s}:{item}:{level}"] + ([f"clear:{want}"] if want else [])
    pkc(*prep)
    shutil.copy(fix, lab)
    out = subprocess.run([TOOL, "evolve", lab, str(b), str(s)] + args + [str(f) for f in forgets], capture_output=True, text=True).stdout
    leg = pkc("legalslots", lab, f"{b}:{s}").strip()
    w = leg.split()
    got = int(w[1]) if len(w) > 1 else -1
    ok = got == (want or sp)
    if ok and kept is not None:
        it = int([x for x in w if x.startswith("item=")][0][5:])
        ok = (it != 0) == kept
    if ok and move:
        mv = [int(x) for x in [x for x in w if x.startswith("moves=")][0][6:].split("/")]
        ok = move in mv
    ok = ok and (leg.endswith("legal") or "fixture level not legal" in title)
    if ok and want:
        dx = pkc("dexcheck", fix, lab, f"{b}:{s}").splitlines()
        ok = len(dx) == 2 and dx[0][6:] == dx[1][6:] and "caught=True" in dx[1]
        if not ok: leg += " | dex: " + " ; ".join(dx)
    ok = ok and "checksums=valid" in pkc("verify", lab)
    check(title, ok, out.replace("\n", " ") + " || " + leg)
shutil.rmtree(tmp)
print("all passed" if not fails else f"{fails} FAILED")
sys.exit(1 if fails else 0)
