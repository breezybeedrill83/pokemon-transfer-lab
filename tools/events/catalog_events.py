#!/usr/bin/env python3
"""Catalog English-language event Pokemon (Gens 1-5) from Project Pokemon's
EventsGallery (github.com/projectpokemon/EventsGallery), one row per distinct
distribution, with the US status worked out from the archive's own labels.

usage: catalog_events.py EVENTSGALLERY_DIR PKHEX_TEXT_DIR POKERED_DIR OUT.csv
"""
import csv, os, re, struct, sys
from collections import OrderedDict

EG, TEXT, RED, OUT = sys.argv[1:5]
R = os.path.join(EG, "Released")

def lines(p):
    return open(p, encoding="utf-8-sig").read().splitlines()

SPECIES = lines(os.path.join(TEXT, "text_Species_en.txt"))   # national index -> name
MOVES = lines(os.path.join(TEXT, "text_Moves_en.txt"))

# Gen 1 internal index -> national name, via pokered constants and PKHeX names
red_idx = {int(m.group(2), 16): m.group(1) for m in re.finditer(r"const (\w+)\s*; \$([0-9A-F]+)", open(os.path.join(RED, "constants/pokemon_constants.asm")).read())}
def norm(s): return re.sub(r"[^A-Z0-9]", "", s.upper().replace("♀", "F").replace("♂", "M"))
nat_by_norm = {norm(n): i for i, n in enumerate(SPECIES)}
nat_by_norm.update({"NIDORANM": 32, "NIDORANF": 29, "MRMIME": 122, "FARFETCHD": 83})
G1 = {i: nat_by_norm.get(norm(n)) for i, n in red_idx.items()}

# Gen 3 internal index -> national: 1-251 same; 277-411 are Hoenn in internal order
G3_HOENN = [252,253,254,255,256,257,258,259,260,261,262,263,264,265,266,267,268,269,270,271,272,273,274,275,290,291,292,276,277,285,286,327,278,279,283,284,320,321,300,301,352,343,344,299,324,302,339,340,370,341,342,349,350,318,319,328,329,330,296,297,309,310,322,323,363,364,365,331,332,361,362,337,338,298,325,326,311,312,303,307,308,333,334,360,355,356,315,287,288,289,316,317,357,293,294,295,366,367,368,359,353,354,336,335,369,304,305,306,351,313,314,345,346,347,348,280,281,282,371,372,373,374,375,376,377,378,379,382,383,384,380,381,385,386,358]
def g3_nat(i):
    if i <= 251: return i
    if 277 <= i <= 411: return G3_HOENN[i - 277]
    return None

def gb_text(b):
    out = ""
    for c in b:
        if c == 0x50: break
        if 0x80 <= c <= 0x99: out += chr(ord("A") + c - 0x80)
        elif 0xA0 <= c <= 0xB9: out += chr(ord("a") + c - 0xA0)
        elif 0xF6 <= c <= 0xFF: out += str(c - 0xF6)
        elif c == 0x7F: out += " "
        else: out += "?"
    return out

def g3_text(b):
    out = ""
    for c in b:
        if c == 0xFF: break
        if 0xBB <= c <= 0xD4: out += chr(ord("A") + c - 0xBB)
        elif 0xD5 <= c <= 0xEE: out += chr(ord("a") + c - 0xD5)
        elif 0xA1 <= c <= 0xAA: out += str(c - 0xA1)
        elif c == 0: out += " "
        else: out += "?"
    return out

def mv(ids): return ", ".join(MOVES[m] for m in ids if m and m < len(MOVES))

REGION_TAGS = {"US": "US", "NA": "US", "USA": "US", "UK": "UK", "AU": "AU", "EU": "EU", "EUR": "EU", "GamePlanet": "MX"}
def region_from(name):
    found = [REGION_TAGS[t] for t in re.findall(r"\(([A-Za-z]+)\)", name) if t in REGION_TAGS]
    return found[0] if found else ""

rows = []
def add(gen, event, species, level, ot, tid, moves, egg, shiny, region, us, note, files, kind="Pokemon"):
    rows.append(OrderedDict(gen=gen, event=event, species=species, level=level, ot=ot, tid=tid,
                            moves=moves, egg="Egg" if egg else "", shiny="Shiny" if shiny else "",
                            kind=kind, region=region, us=us, note=note, files=files))

def walk(base, exts):
    for d, _, fs in os.walk(base):
        for f in sorted(fs):
            if f.lower().endswith(exts):
                yield os.path.join(d, f)

def rel(p): return os.path.relpath(p, R)

# ---------------- Gen 1 ------------------------------------------------------
US_G1 = {"Pokémon Power 1998", "Nintendo Power 1999", "Nintendo Power 2000", "Poké Tour", "Pokémon Stadium Tour",
         "U.S. Toys R Us", "U.S. Toys R Us or N64 Ultimate Gamers Tour"}
groups = OrderedDict()
for p in walk(os.path.join(R, "Gen 1/Classic/International"), (".pk1",)):
    d = open(p, "rb").read()
    folder = rel(p).split("/")[3]
    s = d[3:3 + 44]
    nat = G1.get(s[0])
    tid = struct.unpack(">H", s[12:14])[0]
    ot = gb_text(d[47:58])
    key = (folder, nat, ot, tuple(s[8:12]))
    g = groups.setdefault(key, dict(n=0, lv=s[33] or s[3], tid=tid, mvs=list(s[8:12])))
    g["n"] += 1
for (folder, nat, ot, mvs), g in groups.items():
    us = folder in US_G1
    add(1, folder, SPECIES[nat] if nat else "?", g["lv"], ot, "", "", False, False,
        "US" if us else ("Canada" if "Canadian" in folder else "Europe"), "yes" if us else "no", "", g["n"])

# ---------------- Gen 2 ------------------------------------------------------
GEN2_MOVES = MOVES  # Gen 2 move ids match the national move list
groups = OrderedDict()
for p in walk(os.path.join(R, "Gen 2/Classic/ENG"), (".pk2",)):
    d = open(p, "rb").read()
    f = os.path.basename(p)
    s = d[3:3 + 48]
    egg = d[1] == 0xFD
    sp = s[0]
    ot = gb_text(d[51:62])
    tid = struct.unpack(">H", s[6:8])[0]
    dv = struct.unpack(">H", s[21:23])[0]
    atk, df, spe, spc = dv >> 12, (dv >> 8) & 15, (dv >> 4) & 15, dv & 15
    shiny = df == 10 and spe == 10 and spc == 10 and atk in (2, 3, 6, 7, 10, 11, 14, 15)
    m = re.search(r"(PCNY[a-d]|CTOUR|FRANCO)", f)
    label = m.group(1) if m else "PCNY"
    folder = "/".join(rel(p).split("/")[3:-1]) or "Celebi tour"
    key = (label, sp, ot, tuple(s[2:6]), egg, shiny)
    g = groups.setdefault(key, dict(n=0, lv=s[31], folder=folder, tid=tid))
    g["n"] += 1
for (label, sp, ot, mvs, egg, shiny), g in groups.items():
    ev = ("Pokémon Center New York " + label[-1].upper() + " / " + g["folder"].replace("Pokémon Center New York/", "")) if label.startswith("PCNY") else (label + " Celebi")
    add(2, ev, SPECIES[sp] if sp < len(SPECIES) else "?", g["lv"], ot, g["tid"], mv(mvs), egg, shiny, "US", "yes",
        "Pokémon Center New York store (US)" if label.startswith("PCNY") else "", g["n"])

# ---------------- Gen 3 ------------------------------------------------------
groups = OrderedDict()
G3_SOURCES = [p for p in walk(os.path.join(R, "Gen 3/ENG"), (".pk3",))]
G3_SOURCES += [p for p in walk(os.path.join(R, "Gen 3/Pokemon Box"), (".pk3",)) if "(ENG)" in os.path.basename(p) or "JPN" not in p]
for p in G3_SOURCES:
    d = open(p, "rb").read()
    r = rel(p).split("/")
    event = "/".join(r[2:-1]) or os.path.basename(p).split(" (")[0]
    if r[1] == "Pokemon Box": event = "Pokémon Box Ruby & Sapphire" + ("/" + "/".join(r[2:-1]) if len(r) > 3 else "")
    if "/Post event redemptions" in event: event = event.replace("/Post event redemptions", "") + " (late redemption)"
    pid, otid = struct.unpack_from("<II", d, 0)
    sec = d[0x20:0x50]                       # decrypted, order G A E M
    sp = struct.unpack_from("<H", sec, 0)[0]
    mvs = struct.unpack_from("<4H", sec, 12)
    misc = sec[36:48]
    origins = struct.unpack_from("<H", misc, 2)[0]
    met_lv = origins & 0x7F
    egg = (struct.unpack_from("<I", misc, 4)[0] >> 30) & 1
    tid, sid = otid & 0xFFFF, otid >> 16
    shiny = ((tid ^ sid ^ (pid >> 16) ^ (pid & 0xFFFF)) < 8)
    ot = g3_text(d[0x14:0x1B])
    nat = g3_nat(sp)
    key = (event, nat, ot, tid, mvs, egg)
    g = groups.setdefault(key, dict(n=0, lv=met_lv, shiny=0, region=region_from(os.path.basename(p))))
    g["n"] += 1; g["shiny"] += shiny
for (event, nat, ot, tid, mvs, egg), g in groups.items():
    region = g["region"]
    us = "no" if region in ("UK", "AU", "EU") else "yes"
    note = ""
    if event.startswith("Pokémon Box"): note = "Pokémon Box bonus Egg"
    elif event.startswith("Pokémon Center New York"): note = "Pokémon Center New York store (US)"
    elif event.startswith("Toys R Us") or event.startswith("10th Anniversary") or event.startswith("Pokémon Rocks America"): note = "US event"
    elif event in ("WSHMKR Jirachi", "CHANNEL Jirachi"): note = "bonus disc / promotion"
    add(3, event, SPECIES[nat] if nat else "?", g["lv"], ot, tid, mv(mvs), egg, g["shiny"] == g["n"],
        region or "US/English", us, note, g["n"])
for p in walk(os.path.join(R, "Gen 3/ENG/Wondercards"), (".wc3", ".me3")):
    f = os.path.basename(p)
    region = region_from(f)
    add(3, f.rsplit(".", 1)[0], "", "", "", "", "", False, False, region, "yes" if region == "US" else "no",
        "item / ticket card, not a Pokémon", 1, kind="Item")

# ---------------- Gen 4 ------------------------------------------------------
def lcrng_decrypt(data, seed):
    out = bytearray()
    for i in range(0, len(data), 2):
        seed = (seed * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
        out += struct.pack("<H", struct.unpack_from("<H", data, i)[0] ^ (seed >> 16))
    return bytes(out)
ORDERS = ["ABCD","ABDC","ACBD","ACDB","ADBC","ADCB","BACD","BADC","BCAD","BCDA","BDAC","BDCA",
          "CABD","CADB","CBAD","CBDA","CDAB","CDBA","DABC","DACB","DBAC","DBCA","DCAB","DCBA"]
def pk4_decrypt(pk):
    pid, _, chk = struct.unpack_from("<IHH", pk, 0)
    blocks = lcrng_decrypt(pk[8:0x88], chk)
    order = ORDERS[((pid >> 13) & 31) % 24]
    out = [None] * 4
    for pos, letter in enumerate(order):
        out["ABCD".index(letter)] = blocks[pos * 32:(pos + 1) * 32]
    return pk[:8] + b"".join(out) + pk[0x88:]
def pk4_info(pk):
    sp = struct.unpack_from("<H", pk, 8)[0]
    tid = struct.unpack_from("<H", pk, 0x0C)[0]
    mvs = struct.unpack_from("<4H", pk, 0x28)
    egg = (struct.unpack_from("<I", pk, 0x38)[0] >> 30) & 1
    lv = pk[0x84] & 0x7F
    return sp, tid, mvs, egg, lv

def gen4_card(p):
    d = open(p, "rb").read()
    pgt = d[:0x104]                      # .wc4/.pcd: a PGT gift first
    typ = struct.unpack_from("<H", pgt, 0)[0]
    if typ in (1, 2):                    # Pokémon / Egg
        pk = pgt[8:8 + 236]
        def sum_ok(x):
            return (sum(struct.unpack_from("<64H", x, 8)) & 0xFFFF) == struct.unpack_from("<H", x, 6)[0]
        if not sum_ok(pk):                  # stored encrypted, as the game keeps it
            pk = pk4_decrypt(pk)
        if not sum_ok(pk): return "Pokemon", None
        return "Pokemon", pk4_info(pk)
    if typ == 7: return "Manaphy Egg", (490, 0, (0, 0, 0, 0), 1, 1)
    return "Item", None

for p in walk(os.path.join(R, "Gen 4/Wondercards/ENG"), (".wc4", ".pcd", ".pgt")):
    f = os.path.basename(p)
    kind, info = gen4_card(p)
    region = region_from(f)
    us = "no" if region in ("UK", "AU", "EU", "MX") else "yes"
    ev = re.sub(r"^\d+ |\(ENG\)|\.wc4|\.pcd|\.pgt", "", f).strip()
    if info:
        sp, tid, mvs, egg, lv = info
        add(4, ev, SPECIES[sp] if sp < len(SPECIES) else "?", lv, "", tid, mv(mvs), egg, False,
            region or "English (no region tag)", us, "Wonder Card", 1, kind="Pokemon")
    else:
        add(4, ev, "", "", "", "", "", False, False, region or "English (no region tag)", us, "Wonder Card (item)", 1, kind="Item")
for sub, note in (("My Pokemon Ranch/ENG", "My Pokémon Ranch (Hayley)"), ("Pokemon Ranger Manaphy Egg", "Pokémon Ranger Manaphy Egg"),
                  ("Trade Distribution", "trade distribution"), ("Palparked from Gen 3/USA", "Gen 3 US event, Pal Parked")):
    base = os.path.join(R, "Gen 4", sub)
    if not os.path.isdir(base): continue
    for p in walk(base, (".pk4",)):
        f = os.path.basename(p)
        if "(ENG)" not in f and "ENG" not in sub and "USA" not in sub: continue
        pk = open(p, "rb").read()
        sp, tid, mvs, egg, lv = pk4_info(pk)
        add(4, f.rsplit(".", 1)[0], SPECIES[sp] if sp < len(SPECIES) else "?", lv, "", tid, mv(mvs), egg, False,
            region_from(f) or "English", "yes", note, 1)

# ---------------- Gen 5 ------------------------------------------------------
for sub in ("Wondercards/ENG", "World Tournaments/ENG"):
    for p in walk(os.path.join(R, "Gen 5", sub), (".pgf",)):
        f = os.path.basename(p)
        d = open(p, "rb").read()
        kind = d[0xB3]                      # 1 Pokémon, 2 item, 3 power
        region = region_from(f)
        us = "no" if region in ("UK", "AU", "EU") else "yes"
        ev = re.sub(r"^\d+ |\(ENG\)|\.pgf|\(\d+\) ", "", f).strip()
        if kind == 1:
            sp = struct.unpack_from("<H", d, 0x1A)[0]
            mvs = struct.unpack_from("<4H", d, 0x1E)
            egg = d[0x5C] == 1
            tid_, sid_ = struct.unpack_from("<HH", d, 0)
            pid_ = struct.unpack_from("<I", d, 0x08)[0]
            shiny = d[0x36] == 2 or "Shiny" in f    # fixed-PID cards: the archive names shiny ones
            add(5, ev, SPECIES[sp] if sp < len(SPECIES) else "?", d[0x5B], "", struct.unpack_from("<H", d, 0)[0], mv(mvs),
                egg, shiny, region or "English (no region tag)", us, "Wonder Card" + (" (World Tournament)" if "Tournament" in sub else ""), 1)
        else:
            add(5, ev, "", "", "", "", "", False, False, region or "English (no region tag)", us,
                "Wonder Card (item)" if kind == 2 else "Wonder Card (Entralink power)", 1, kind="Item")

# ---------------- merge duplicate cards (same event, species, moves) --------
merged = OrderedDict()
for r in rows:
    k = (r["gen"], r["event"], r["species"], r["moves"], r["egg"], r["kind"])
    if k in merged:
        merged[k]["files"] += r["files"]
    else:
        merged[k] = r
with open(OUT, "w", newline="", encoding="utf-8") as f:
    w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
    w.writeheader()
    for r in merged.values(): w.writerow(r)
print("rows", len(merged))
