#!/bin/sh
# Build the Lab firmware for PicoRV32 (rv32imc) with clang and lld.
set -e
cd "$(dirname "$0")"
CF="--target=riscv32-unknown-elf -march=rv32imc -mabi=ilp32 -Os -ffreestanding -fno-builtin -nostdlib -Wall -Wno-unused-function"
clang $CF -c start.S -o start.o
for f in main.c ../../lib/g3.c ../../lib/box3.c; do clang $CF -c $f -o $(basename $f .c).o; done
ld.lld -T link.ld -o firmware.elf start.o main.o g3.o box3.o
llvm-objcopy -O binary firmware.elf firmware.bin
python3 -c "
import struct,sys
d=open('firmware.bin','rb').read(); d+=b'\0'*((-len(d))%4)
open('firmware.hex','w').write('\n'.join('%08x'%w for w in struct.unpack('<%dI'%(len(d)//4),d))+'\n')
print('firmware', len(d), 'bytes')"
