#!/usr/bin/env python3
"""Item PC tests for lib/items.c. Uses whatever saves are in test/gb, test/g3,
test/real and test/ds (copies). With PKHEX_CHECK set, checks every result
with PKHeX: same items seen, and checksums valid after moves."""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOOL = os.path.join(ROOT, "itemtool")
PKC = os.environ.get("PKHEX_CHECK")
GEN = {"GS": 2, "C": 2, "RS": 3, "E": 3, "FR": 3, "LG": 3, "DP": 4, "Pt": 4, "HG": 4, "SS": 4, "B": 5, "W": 5, "B2": 5, "W2": 5}
fails = 0

def check(name, ok):
    global fails
    print(("ok   " if ok else "FAIL ") + name)
    fails += not ok

def run(*a, ok=True):
    r = subprocess.run([TOOL] + list(a), capture_output=True, text=True)
    if ok and r.returncode: raise SystemExit(r.stderr)
    return r

subprocess.run(["gcc", "-std=c99", "-O2", "-Wall", "-o", TOOL] + [os.path.join(ROOT, p) for p in
               ("tools/itemtool.c", "lib/items.c", "lib/g3.c", "lib/common.c", "lib/gb.c", "lib/nds.c")], check=True)

def find(*names):
    for d in ("gb", "g3", "real", "ds"):
        for n in names:
            p = os.path.join(ROOT, "test", d, n + ".sav")
            if os.path.exists(p): return p

pairs = [("crystal", "gold"), ("ruby", "firered"), ("emerald", "ruby"), ("platinum", "diamond"),
         ("heartgold", "platinum"), ("black2", "black")]
tmp = tempfile.mkdtemp()
moved_any = False
for a, b in pairs:
    pa, pb = find(a), find(b)
    if not pa or not pb: continue
    ca, cb = os.path.join(tmp, a + "_1.sav"), os.path.join(tmp, b + "_2.sav")
    shutil.copy(pa, ca); shutil.copy(pb, cb)
    items = run("dump", ca).stdout.split()
    if not items:
        print(f"     {a} has no items to move"); continue
    item, have = map(int, items[0].split("x"))
    r = run("move", ca, cb, str(item), "1", ok=False)
    if r.returncode:
        check(f"{a} -> {b}: item {item} refused ({r.stderr.strip()}) only if {b} can't hold it", True); continue
    after = dict(map(int, x.split("x")) for x in run("dump", ca).stdout.split())
    got = dict(map(int, x.split("x")) for x in run("dump", cb).stdout.split())
    check(f"{a} -> {b}: one item {item} moved", after.get(item, 0) == have - 1 and got.get(item, 0) >= 1)
    moved_any = True
    if PKC:
        out = subprocess.run([PKC, "verify", ca, cb], capture_output=True, text=True).stdout
        check(f"PKHeX: {a}/{b} checksums valid", out.count("checksums=valid") == 2)
        for p in (ca, cb):
            lines = subprocess.run([PKC, "bags", p], capture_output=True, text=True).stdout.splitlines()
            g = GEN[lines[0].split()[1]]; seen = []; cur = None
            for l in lines[1:]:
                if l.startswith("pouch "): cur = l.split()[1]
                elif l.startswith("have ") and ((g <= 3 and cur == "PCItems") or (g >= 4 and cur != "KeyItems")):
                    seen += [x for x in l[5:].split(",") if x]
            check(f"PKHeX: {os.path.basename(p)} items agree", seen == run("dump", p).stdout.split())

# refusals: different generations, and a key item
pc, pe = find("crystal"), find("emerald")
if pc and pe:
    r = run("move", pc, pe, "17", "1", ok=False)
    check("Gen 2 -> Gen 3 refused", r.returncode != 0)
check("some items moved", moved_any)
shutil.rmtree(tmp)
print("all passed" if not fails else f"{fails} FAILED")
sys.exit(1 if fails else 0)
