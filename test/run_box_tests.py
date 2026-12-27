#!/usr/bin/env python3
"""Tests for lib/box3.c (the Gen 3 Box) through tools/g3tool.
Run from the repository root: python3 test/run_box_tests.py
Uses the test saves in test/saves and, if present, the user's in test/real."""
import os, shutil, struct, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(__file__))
import check_g3

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOOL = os.path.join(ROOT, "g3tool")
fails = 0

def check(cond, what):
    global fails
    print(("  ok    " if cond else "  FAIL  ") + what)
    if not cond: fails += 1

def tool(*args, seed=None):
    env = dict(os.environ)
    if seed is not None: env["G3_SEED"] = str(seed)
    r = subprocess.run([TOOL, *args], capture_output=True, text=True, env=env)
    return r.returncode, (r.stdout + r.stderr).strip()

def save_mons(path):
    """{(box, slot): 80 bytes} of a save's PC, by the separate reader."""
    data = open(path, "rb").read()
    a, ca = check_g3.read_slot(data, 0); b, cb = check_g3.read_slot(data, 1)
    secs = b if (a is None or (b is not None and cb > ca)) else a
    st = b"".join(secs[i][:0xF80] for i in range(5, 14))
    out = {}
    for k in range(420):
        pk = st[4 + k * 80:][:80]
        if pk != bytes(80): out[(k // 30 + 1, k % 30 + 1)] = pk
    return out

DATA, SUM = 0x40, 0x40 + 51 * 30 * 80
def bank_mons(path):
    d = open(path, "rb").read()
    out = {}
    for k in range(51 * 30):
        pk = d[DATA + k * 80:][:80]
        if pk != bytes(80): out[(k // 30 + 1, k % 30 + 1)] = pk
    return out
def bank_tags(path): return list(open(path, "rb").read()[0x20:0x20 + 30])
def bank_deposits(path): return struct.unpack_from("<I", open(path, "rb").read(), 0x0C)[0]

def trainer_id(path):
    data = open(path, "rb").read()
    a, ca = check_g3.read_slot(data, 0); b, cb = check_g3.read_slot(data, 1)
    secs = b if (a is None or (b is not None and cb > ca)) else a
    return struct.unpack_from("<I", secs[0], 0x0A)[0]

def is_shiny(pid, otid):
    return ((otid & 0xFFFF) ^ (otid >> 16) ^ (pid & 0xFFFF) ^ (pid >> 16)) < 8

def copy(tmp, src, name):
    dst = os.path.join(tmp, name); shutil.copy(src, dst); return dst

def main():
    tmp = tempfile.mkdtemp(); os.chdir(tmp)
    S = os.path.join(ROOT, "test", "saves"); RL = os.path.join(ROOT, "test", "real")
    champ = copy(tmp, os.path.join(S, "e_pkhex_champ.sav"), "champ.sav")
    fresh = copy(tmp, os.path.join(S, "e_fresh_save_AB.sav"), "fresh.sav")
    steven = copy(tmp, os.path.join(S, "e_pkhex_steven.sav"), "steven.sav")
    bank = os.path.join(tmp, "bank.ptb")

    print("1. Bank file")
    tool("boxnew", bank)
    check(os.path.getsize(bank) == SUM + 4, f"new bank is {SUM + 4} bytes")
    rc, out = tool("boxlist", bank)
    check(rc == 0 and "0 deposited" in out, "new bank reads, 0 deposited, no rewards")
    bad = copy(tmp, bank, "bad.ptb"); d = bytearray(open(bad, "rb").read()); d[5000] ^= 1; open(bad, "wb").write(d)
    check(tool("boxlist", bad)[0] != 0, "a changed byte is caught by the checksum")

    print("2. Deposit and withdraw one Pokemon")
    before = save_mons(champ)
    rc, out = tool("deposit", champ, "1", "1", bank, "1", "1")
    check(rc == 0, "deposit champ 1/1 -> bank 1/1")
    check((1, 1) not in save_mons(champ), "source slot empty")
    check(bank_mons(bank).get((1, 1)) == before[(1, 1)], "bank holds the identical 80 bytes")
    check(bank_deposits(bank) == 1, "deposit count 1")
    check(bank_tags(bank)[0] == 1, "Swablu Egg (reward 1) waits in the gift box after the first deposit")
    rc, out = tool("withdraw", bank, "1", "1", fresh, "1", "1")
    check(rc == 0 and save_mons(fresh).get((1, 1)) == before[(1, 1)], "withdrawn into another save byte for byte")
    check((1, 1) not in bank_mons(bank), "bank slot empty again")
    check(bank_deposits(bank) == 1, "withdrawing does not change the count")
    check(tool("deposit", champ, "1", "2", bank, "G", "2")[0] != 0, "depositing into the gift box is refused")
    check(tool("withdraw", bank, "1", "1", fresh, "1", "2")[0] != 0, "withdrawing an empty slot is refused")

    print("3. Reward Egg gets the first withdrawing trainer's ID")
    rc, out = tool("withdraw", bank, "G", "1", fresh, "2", "1", seed=1)
    egg = save_mons(fresh)[(2, 1)]
    pid, otid = struct.unpack_from("<II", egg, 0)
    _, sp, ok = check_g3.decode(egg)
    check(rc == 0 and ok and sp == 358, "Swablu Egg withdrawn, checksum valid")
    check(otid == trainer_id(fresh), f"its trainer ID is the receiving save's ({otid & 0xFFFF}/{otid >> 16})")
    check(bank_tags(bank)[0] == 0 and (51, 1) not in bank_mons(bank), "gift slot is free afterwards")

    print("4. Eggs keep their PID through the Box (shiny-Egg method)")
    tool("deposit", fresh, "2", "1", bank, "5", "7")
    check(bank_mons(bank).get((5, 7)) == egg, "Egg deposited unchanged")
    tool("withdraw", bank, "5", "7", steven, "14", "30")
    egg2 = save_mons(steven).get((14, 30))
    check(egg2 == egg, "Egg withdrawn into a third save unchanged: same PID, same data")
    t1, t2 = trainer_id(fresh), trainer_id(steven)
    print(f"      PID {pid:08X}: hatches shiny for save A? {is_shiny(pid, t1)}; for save B? {is_shiny(pid, t2)} "
          "(the hatcher's ID decides)")
    # Search seeds to show one Egg can be shiny for one trainer and not another
    found = None
    for s in range(1, 3_000_000):
        x = s
        def nxt():
            nonlocal x; x = (x * 0x41C64E6D + 0x6073) & 0xFFFFFFFF; return x
        p = ((nxt() >> 16) << 16) | (nxt() >> 16)
        if is_shiny(p, t2) != is_shiny(p, t1): found = (s, p); break
    if found:
        s, p = found
        tool("boxnew", "b2.ptb")
        for i in range(1, 2): tool("deposit", champ, "1", str(i + 2), "b2.ptb", "1", str(i))
        f2 = copy(tmp, os.path.join(S, "e_fresh_save_AB.sav"), "f2.sav")
        tool("withdraw", "b2.ptb", "G", "1", f2, "1", "1", seed=s)
        e = save_mons(f2)[(1, 1)]
        ep = struct.unpack_from("<I", e, 0)[0]
        check(ep == p, f"seed {s} gives PID {p:08X}: shiny for {'B' if is_shiny(p, t2) else 'A'} only")

    print("5. Reward milestones 100, 500, 1,499")
    big = os.path.join(tmp, "big.ptb"); tool("boxnew", big)
    srcs = [copy(tmp, os.path.join(S, "e_pkhex_champ.sav"), "c2.sav")]
    for f in ("leafgreen.sav", "ruby.sav", "sapphire.sav"):
        if os.path.exists(os.path.join(RL, f)): srcs.append(copy(tmp, os.path.join(RL, f), f))
    cnt = lambda: bank_deposits(big)
    seen = {}
    # deposit, withdraw back, deposit again until 1,499: the count is of deposits ever made
    rounds = 0
    while cnt() < 1499 and rounds < 20:
        for sv in srcs:
            for bx in range(1, 15):
                if cnt() >= 1499: break
                tool("depositbox", sv, str(bx), big, "1")
                for r, th in ((2, 100), (3, 500), (4, 1499)):
                    if r in bank_tags(big) and r not in seen: seen[r] = cnt()
            # give them back so they can be deposited again
            for bx in range(1, 51):
                tool("withdrawbox", big, str(bx), sv, "1")
        rounds += 1
    check(seen.get(2, 0) >= 100 and seen.get(2, 0) < 100 + 30, f"Zigzagoon Egg appears at the deposit that passes 100 (count then {seen.get(2)})")
    check(seen.get(3, 0) >= 500 and seen.get(3, 0) < 500 + 30, f"Skitty Egg at 500 (count then {seen.get(3)})")
    check(seen.get(4, 0) >= 1499 and seen.get(4, 0) < 1499 + 30, f"Pichu Egg at 1,499 (count then {seen.get(4)})")
    tags = bank_tags(big)
    check(sorted(t for t in tags if t) == [1, 2, 3, 4] or sorted(t for t in tags if t) == [2, 3, 4],
          "each reward is given once")

    print("6. Rewards wait while the gift box is full")
    gb = os.path.join(tmp, "gb.ptb"); tool("boxnew", gb)
    d = bytearray(open(gb, "rb").read())
    for k in range(30): d[0x20 + k] = 1          # fill the gift box with pending Eggs
    struct.pack_into("<I", d, 0x10, 1); struct.pack_into("<I", d, 0x0C, 99)
    # reseal
    h = 2166136261
    for b in d[:SUM]: h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    struct.pack_into("<I", d, SUM, h); open(gb, "wb").write(d)
    c3 = copy(tmp, os.path.join(S, "e_pkhex_champ.sav"), "c3.sav")
    tool("deposit", c3, "2", "1", gb, "1", "1")
    check(bank_deposits(gb) == 100 and 2 not in bank_tags(gb), "100th deposit with a full gift box: Zigzagoon not yet given")
    f3 = copy(tmp, os.path.join(S, "e_fresh_save_AB.sav"), "f3.sav")
    tool("withdraw", gb, "G", "1", f3, "1", "1", seed=5)
    tool("deposit", c3, "2", "2", gb, "1", "2")
    check(2 in bank_tags(gb), "after one gift slot frees, the next deposit gives it")

    print("7. Nothing lost or duplicated in a run of box moves")
    b4 = os.path.join(tmp, "b4.ptb"); tool("boxnew", b4)
    c4 = copy(tmp, os.path.join(S, "e_pkhex_champ.sav"), "c4.sav")
    s4 = copy(tmp, os.path.join(S, "e_pkhex_steven.sav"), "s4.sav")
    allb = lambda: sorted(list(save_mons(c4).values()) + list(save_mons(s4).values()) +
                          [v for k, v in bank_mons(b4).items() if k[0] <= 50])
    start = allb()
    for bx in (1, 2, 3, 14): tool("depositbox", c4, str(bx), b4, "50")
    for bx in (50, 1, 2): tool("withdrawbox", b4, str(bx), s4, "13")
    check(allb() == start, "every Pokemon is in exactly one place (rewards aside)")
    for p in (c4, s4):
        out = subprocess.run([TOOL, "dump", p], capture_output=True, text=True).stdout
        ind = subprocess.run([sys.executable, os.path.join(ROOT, "test", "check_g3.py"), p], capture_output=True, text=True).stdout
        check(out == ind, f"{os.path.basename(p)} still reads the same with both readers")

    print()
    print("FAILED: %d" % fails if fails else "all passed")
    return 1 if fails else 0

if __name__ == "__main__":
    sys.exit(main())
