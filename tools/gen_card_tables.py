#!/usr/bin/env python3
"""Battle-e cards (Series 1's 48 trainers and 6 Berries, and the two cards packed with
North American Ruby and Sapphire) -> lib/card_tables.h.

  python3 -I tools/gen_card_tables.py POKECARDE > lib/card_tables.h

POKECARDE: a copy of github.com/Artrios/pokecarde, a disassembly of the cards. Its
files are only read as text here; nothing in it is run. Each card becomes the bytes it
sends the game: a 188-byte trainer or a 1,328-byte Berry, checksums included, English.
They're packed together (see lib/card.c, unpack): a byte of eight flags, then for each
flag a byte, or two: distance back - 1 (12 bits) and length - 3 (4 bits).
"""
import re, struct, sys
root = sys.argv[1]
B = root + '/battle-e/'
def text(p): return open(p, encoding='utf8').read().replace('\r', '')

C = {}
def num(x):
    x = x.strip()
    parts = [p.strip() for p in x.split('+')]
    v = 0
    for p in parts:
        if re.fullmatch(r'\$[0-9A-Fa-f]+', p): v += int(p[1:], 16)
        elif re.fullmatch(r'-?\d+', p): v += int(p)
        elif p in C: v += C[p]
        else: raise ValueError('unknown value %r' % p)
    return v
for f in ('abilities', 'easychat', 'items', 'moves', 'natures', 'pokemon', 'trainerclasses'):
    for l in text(root + '/constants/%s.asm' % f).split('\n'):
        m = re.match(r'\s*DEF\s+(\w+)\s+EQU\s+([^;]+)', l)
        if m: C[m[1]] = num(m[2])
C.update(VERY_SOFT=1, SOFT=2, HARD=3, VERY_HARD=4, SUPER_HARD=5, MOSSDEEP=0)

CH = {' ': 0, '’': 0xB4, "'": 0xB4, '-': 0xAE, '.': 0xAD, ',': 0xB8, '!': 0xAB, '?': 0xAC, '…': 0xB0, '@': 0xFF, 'é': 0x1B, '♀': 0xB6, '♂': 0xB5}
CH.update({chr(65 + i): 0xBB + i for i in range(26)}); CH.update({chr(97 + i): 0xD5 + i for i in range(26)}); CH.update({str(i): 0xA1 + i for i in range(10)})
def string(s, n):
    b = bytes(CH[c] for c in s)
    assert len(b) <= n, s
    return b if len(b) == n else b + b'\xff' + bytes(n - len(b) - 1)

def card(path):
    """the data between the header and the checksum"""
    o = b''; raw = text(path)
    for end in ('End_Trainer', 'End_Berry'): raw = raw.split('\t' + end)[0]
    rep = 1; hold = b''; inrep = False
    for l in raw.split('\n'):
        m = re.match(r'\s*Text_EN\s*"([^"]*)"\s*(\d+)', l)
        if m: o += string(m[1], int(m[2])); continue
        l = l.split(';')[0].strip()
        if not l or l.startswith('Text_JP') or re.fullmatch(r'\w+:', l): continue
        d, _, a = l.partition(' ')
        if '\t' in d: d, _, a = l.partition('\t')
        if d == 'INCLUDE' and 'macros' in a or d in ('Battle_Trainer', 'Enigma_Berry') or d.endswith('_JP'): continue
        if d == 'INCLUDE':
            for q in text(B + a.strip().strip('"')).split('\n'):
                m = re.match(r'\s*RGB\s+(\d+),\s*(\d+),\s*(\d+)', q)
                if m: o += struct.pack('<H', int(m[1]) | int(m[2]) << 5 | int(m[3]) << 10)
            continue
        if d == 'INCBIN': o += open(B + a.strip().strip('"'), 'rb').read(); continue
        if d == 'REPT': rep = num(a); inrep = True; hold = o; o = b''; continue
        if d == 'ENDR': o = hold + o * rep; inrep = False; continue
        v = [num(x) for x in a.split(',')]
        if d in ('db', 'BT_Level', 'Class', 'Level', 'EVs', 'Friendship', 'Firmness', 'Growth_Stage_Hours', 'Flavor'): o += bytes(v)
        elif d in ('dw', 'BT_Floor', 'OT_ID', 'Pokemon', 'Holds', 'Moves', 'Intro_EN', 'Win_EN', 'Loss_EN', 'Smoothness'): o += b''.join(struct.pack('<H', x) for x in v)
        elif d in ('dd', 'PV'): o += b''.join(struct.pack('<I', x) for x in v)
        elif d == 'PP_Ups': o += bytes([v[0] | v[1] << 2 | v[2] << 4 | v[3] << 6])
        elif d == 'IVs': o += struct.pack('<I', v[0] | v[1] << 5 | v[2] << 10 | v[3] << 15 | v[4] << 20 | v[5] << 25 | v[6] << 31)
        elif d == 'Yield_Range': o += bytes([v[1], v[0]])
        elif d == 'Size': o += struct.pack('<H', v[0] * 10 + v[1])
        else: raise ValueError('%s: %r' % (path, l))
    return o

def trainer(c):
    t = re.search(r'TRAINER EQUS\s*"(\w+)"', text(B + c + '.asm'))[1]
    d = card(B + 'trainers/%s.asm' % t)
    assert len(d) == 0xB8, (t, hex(len(d)))
    return d + struct.pack('<I', sum(struct.unpack('<46I', d)) & 0xFFFFFFFF)
def berry(n):
    d = card(B + 'berries/%s.asm' % n)
    assert len(d) == 0x52C, (n, hex(len(d)))
    return d + struct.pack('<I', sum(d))

T = [trainer('card-08-A%03d' % i) for i in range(1, 49)] + [trainer('card-129-B%03d' % i) for i in (1, 2)]
K = [berry(n) for n in ('pumkin', 'drash', 'eggant', 'strib', 'chilan', 'nutpea')]
data = b''.join(T) + b''.join(K)
if len(sys.argv) > 2: open(sys.argv[2], 'wb').write(data)

def pack(d):
    o = bytearray(); i = 0
    while i < len(d):
        at = len(o); o.append(0)
        for k in range(8):
            if i >= len(d): break
            best = (0, 0); lim = min(18, len(d) - i)
            if lim >= 3:
                lo = max(0, i - 4096); j = d.rfind(d[i:i + 3], lo, i + 2)
                while j >= lo:
                    n = 3
                    while n < lim and d[j + n] == d[i + n]: n += 1
                    if n > best[0]: best = (n, i - j)
                    if n == lim or j == 0: break
                    j = d.rfind(d[i:i + 3], lo, j + 2)
            if best[0] >= 3:
                v = best[1] - 1 | best[0] - 3 << 12
                o += struct.pack('<H', v); o[at] |= 1 << k; i += best[0]
            else: o.append(d[i]); i += 1
    return bytes(o)
z = pack(data)
print('/* generated by tools/gen_card_tables.py from github.com/Artrios/pokecarde; do not edit */')
print('#define CARD_RAW %uu\nstatic const uint8_t CARD_PACK[%d] = {' % (len(data), len(z)))
for i in range(0, len(z), 24): print('    ' + ','.join(map(str, z[i:i + 24])) + ',')
print('};')
