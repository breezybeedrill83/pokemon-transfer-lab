#!/usr/bin/env python3
"""Tests for lib/g3.c through tools/g3tool, checked with the separate reader
in check_g3.py. Run from the repository root: python3 test/run_tests.py"""
import os, shutil, struct, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(__file__))
import check_g3

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOOL = os.path.join(ROOT, "g3tool")
SAVES = os.path.join(ROOT, "test", "saves")
fails = 0

def check(cond, what):
    global fails
    print(("  ok    " if cond else "  FAIL  ") + what)
    if not cond:
        fails += 1

def tool(*args):
    r = subprocess.run([TOOL, *args], capture_output=True, text=True)
    return r.returncode, r.stdout + r.stderr

def active(path):
    """(slot, counter, {id: sector}) the game would load, by check_g3's rules."""
    data = open(path, "rb").read()
    a, ca = check_g3.read_slot(data, 0)
    b, cb = check_g3.read_slot(data, 1)
    if a is not None and b is not None:
        return (1, cb, b) if cb > ca else (0, ca, a)
    return (0, ca, a) if a is not None else (1, cb, b)

def mons(path):
    """{(box, slot): raw 80 bytes} of every non-blank PC slot."""
    _, _, secs = active(path)
    st = b"".join(secs[i][:0xF80] for i in range(5, 14))
    out = {}
    for box in range(14):
        for slot in range(30):
            pk = st[4 + (box * 30 + slot) * 80:][:80]
            if pk != bytes(80):
                pid, sp, ok = check_g3.decode(pk)
                if ok and sp == 0:
                    continue
                out[(box + 1, slot + 1)] = pk
    return out

def independent_dump(path):
    return subprocess.run([sys.executable, os.path.join(ROOT, "test", "check_g3.py"), path],
                          capture_output=True, text=True).stdout

def copy(tmp, name):
    dst = os.path.join(tmp, name)
    shutil.copy(os.path.join(SAVES, name), dst)
    return dst

def main():
    tmp = tempfile.mkdtemp()
    os.chdir(tmp)       # g3tool writes its backups to ./backup

    print("1. Reading: C library and separate reader agree on all saves")
    for f in sorted(os.listdir(SAVES)):
        p = os.path.join(SAVES, f)
        _, out = tool("dump", p)
        check(out == independent_dump(p), f)

    print("2. Write-back with no change")
    for f in sorted(os.listdir(SAVES)):
        p = copy(tmp, f)
        s0, c0, secs0 = active(p)
        before = mons(p)
        tool("resave", p)
        s1, c1, secs1 = active(p)
        check(s1 == 1 - s0 and c1 == c0 + 1, f"{f}: new slot {s1}, counter {c0} -> {c1}")
        check(mons(p) == before, f"{f}: PC unchanged")
        same = all(secs0[i][:0xFF4] == secs1[i][:0xFF4] for i in range(14))
        check(same, f"{f}: all 14 sectors' data identical to the old active slot")
        old = open(os.path.join(SAVES, f), "rb").read()
        new = open(p, "rb").read()
        lo, hi = s0 * 0xE000, (s0 + 1) * 0xE000
        check(old[lo:hi] == new[lo:hi] and old[0x1C000:] == new[0x1C000:],
              f"{f}: old slot and Hall of Fame/extra sectors untouched")
        check(open(os.path.join("backup", f), "rb").read() == old if os.path.exists(os.path.join("backup", f)) else True,
              f"{f}: (resave writes no backup)")

    print("3. Move one Pokemon between two saves")
    a, b = copy(tmp, "e_pkhex_champ.sav"), copy(tmp, "e_pkhex_steven.sav")
    ma, mb = mons(a), mons(b)
    free_b = next((bx, sl) for bx in range(14, 0, -1) for sl in range(1, 31) if (bx, sl) not in mb)
    rc, out = tool("move", a, "14", "1", b, str(free_b[0]), str(free_b[1]))
    check(rc == 0, f"move champ 14/1 -> steven {free_b[0]}/{free_b[1]}: {out.strip()}")
    na, nb = mons(a), mons(b)
    check((14, 1) not in na, "source slot now empty")
    check(nb.get(free_b) == ma[(14, 1)], "destination holds the identical 80 bytes")
    check({k: v for k, v in na.items()} == {k: v for k, v in ma.items() if k != (14, 1)}, "rest of champ unchanged")
    check({k: v for k, v in nb.items() if k != free_b} == mb, "rest of steven unchanged")
    check(open("backup/e_pkhex_champ.sav", "rb").read() == open(os.path.join(SAVES, "e_pkhex_champ.sav"), "rb").read(),
          "backup of champ is the original file")
    rc, out = tool("move", a, "1", "1", b, str(free_b[0]), str(free_b[1]))
    check(rc != 0, "moving onto an occupied slot is refused")
    rc, out = tool("move", a, "14", "1", b, "1", "1")
    check(rc != 0, "moving from an empty slot is refused")

    print("4. Move a box into an empty save")
    a, b = copy(tmp, "e_pkhex_champ.sav"), copy(tmp, "e_fresh_save_AB.sav")
    ma = mons(a)
    src = [ma[k] for k in sorted(ma) if k[0] == 14]
    rc, out = tool("movebox", a, "14", b, "1")
    check(rc == 0 and out.startswith(f"moved {len(src)}"), f"champ box 14 -> fresh box 1: {out.strip()}")
    nb = mons(b)
    check([nb.get((1, i + 1)) for i in range(len(src))] == src, "all land in box 1, in order, from slot 1")
    check(not any(k[0] == 14 for k in mons(a)), "champ box 14 now empty")

    print("5. Box that overflows: fills the chosen box, then the next ones")
    a, b = copy(tmp, "e_pkhex_champ.sav"), copy(tmp, "e_pkhex_steven.sav")
    ma, mb = mons(a), mons(b)
    free = {bx: 30 - sum(1 for k in mb if k[0] == bx) for bx in range(1, 15)}
    target = max(range(1, 15), key=lambda bx: (0 < free[bx] < 30, free[bx]))
    rc, out = tool("movebox", a, "1", b, str(target))
    print("     ", out.strip(), "| free per box before:", free)
    na, nb = mons(a), mons(b)
    check(sorted(list(ma.values()) + list(mb.values())) == sorted(list(na.values()) + list(nb.values())),
          "no Pokemon lost or duplicated across the two saves")
    wrap = [(target - 1 + i) % 14 + 1 for i in range(14)]
    used = [bx for bx in wrap if any(k[0] == bx and k not in mb for k in nb)]
    last = wrap.index(used[-1])
    full_before = all(sum(1 for k in nb if k[0] == bx) == 30 for bx in wrap[:last])
    check(used[0] == target and full_before,
          f"box {target} filled first, then the following boxes in order (used {used})")

    print("6. Box moved within one save")
    a = copy(tmp, "e_pkhex_champ.sav")
    ma = mons(a)
    rc, out = tool("movebox", a, "1", a, "14")
    na = mons(a)
    check(sorted(ma.values()) == sorted(na.values()), f"same Pokemon before and after ({out.strip()})")
    had_room = {bx for bx in range(1, 15) if sum(1 for k in ma if k[0] == bx) < 30}
    check(all(k[0] in had_room | {1} or na.get(k) == ma.get(k) for k in set(na) | set(ma)),
          f"only box 1 and boxes that had free slots {sorted(had_room)} changed")

    print("7. Glitch data stays behind")
    a, b = copy(tmp, "e_hof0.sav"), copy(tmp, "e_fresh_save_AB.sav")
    rc, out = tool("movebox", a, "1", b, "1")
    left = mons(a)
    bad = [k for k, v in left.items() if k[0] == 1]
    check(len(bad) > 0 and "left behind" in out, f"hof0 box 1: {out.strip()}")
    for k in bad:
        pid, sp, ok = check_g3.decode(left[k])
        if ok and (1 <= sp <= 251 or 277 <= sp <= 412):
            check(False, f"real Pokemon left behind at {k}")

    print("8. A damaged newest slot falls back to the older one")
    a = copy(tmp, "e_pkhex_champ.sav")
    s0, c0, _ = active(a)
    data = bytearray(open(a, "rb").read())
    data[s0 * 0xE000 + 5 * 0x1000 + 100] ^= 0xFF    # one byte in some sector of the active slot
    open(a, "wb").write(data)
    rc, out = tool("list", a, "1")
    check(rc == 0 and f"active slot {1 - s0}" in out, "library opens the other slot: " + out.splitlines()[0])

    print()
    print("FAILED: %d" % fails if fails else "all passed")
    return 1 if fails else 0

if __name__ == "__main__":
    sys.exit(main())
