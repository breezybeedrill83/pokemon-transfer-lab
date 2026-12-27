#!/usr/bin/env python3
"""Second, separately written Gen 3 reader for testing lib/g3.c.

Prints one line per occupied PC slot: box slot species pid checksum_ok
Exit status 1 if the save has no complete valid slot.
Written from Bulbapedia's "Save data structure (Generation III)" and
"Pokemon data substructures (Generation III)" pages, not from g3.c.
"""
import struct, sys

ORDERS = ["GAEM","GAME","GEAM","GEMA","GMAE","GMEA","AGEM","AGME","AEGM","AEMG","AMGE","AMEG",
          "EGAM","EGMA","EAGM","EAMG","EMGA","EMAG","MGAE","MGEA","MAGE","MAEG","MEGA","MEAG"]

def sector_ok(sec):
    sid, chk, sig, cnt = struct.unpack_from("<HHII", sec, 0xFF4)
    words = struct.unpack_from("<992I", sec, 0)
    s = sum(words) & 0xFFFFFFFF
    calc = ((s >> 16) + s) & 0xFFFF
    return sig == 0x08012025 and chk == calc and sid < 14, sid, cnt

def read_slot(data, slot):
    secs, counter = {}, None
    for i in range(14):
        sec = data[(slot*14+i)*0x1000:(slot*14+i+1)*0x1000]
        ok, sid, cnt = sector_ok(sec)
        if not ok or sid in secs:
            return None, None
        secs[sid] = sec
        counter = cnt
    return secs, counter

def decode(pk):
    pid, otid = struct.unpack_from("<II", pk, 0)
    chk = struct.unpack_from("<H", pk, 0x1C)[0]
    key = pid ^ otid
    enc = struct.unpack_from("<12I", pk, 0x20)
    dec = struct.pack("<12I", *[w ^ key for w in enc])
    ok = (sum(struct.unpack("<24H", dec)) & 0xFFFF) == chk
    order = ORDERS[pid % 24]
    growth = dec[order.index("G")*12:][:12]
    species = struct.unpack_from("<H", growth, 0)[0]
    return pid, species, ok

def main(path):
    data = open(path, "rb").read()
    a, ca = read_slot(data, 0)
    b, cb = read_slot(data, 1)
    if a is None and b is None:
        print("NO VALID SLOT"); return 1
    if a is not None and b is not None:
        secs = b if cb > ca else a      # (counter wrap-round ignored here)
    else:
        secs = a if a is not None else b
    storage = b"".join(secs[i][:0xF80] for i in range(5, 14))
    for box in range(14):
        for slot in range(30):
            pk = storage[4 + (box*30+slot)*80:][:80]
            if pk == bytes(80):
                continue
            pid, species, ok = decode(pk)
            if ok and species == 0:
                continue
            print(box+1, slot+1, species if ok else 412, "%08X" % pid, ok)
    return 0

if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
