#!/usr/bin/env python3
"""Quartus .rbf -> Analogue Pocket .rbf_r (each byte's bits reversed)."""
import sys
data = open(sys.argv[1], "rb").read()
table = bytes(int(f"{i:08b}"[::-1], 2) for i in range(256))
open(sys.argv[2], "wb").write(data.translate(table))
print(f"{sys.argv[2]}: {len(data)} bytes")
