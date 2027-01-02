#!/bin/sh
# Build the Lab firmware for PicoRV32 (rv32imc) with clang and lld.
set -e
cd "$(dirname "$0")"
CF="--target=riscv32-unknown-elf -march=rv32imc -mabi=ilp32 -Oz -flto -ffreestanding -fno-builtin -nostdlib -Wall -Wno-unused-function"
clang $CF -c start.S -o start.o
OBJS="start.o"
for f in main.c cart.c ../../lib/common.c ../../lib/g3.c ../../lib/box3.c ../../lib/gb.c ../../lib/nds.c ../../lib/xfer34.c ../../lib/xfer45.c ../../lib/items.c ../../lib/evolve.c ../../lib/summary.c ../../lib/box12.c ../../lib/box45.c ../../lib/mgift.c ../../lib/mart.c ../../lib/walker.c ../../lib/ticket.c ../../lib/prize.c ../../lib/card.c ../../lib/mix.c; do
    o=$(basename $f .c).o
    clang $CF -c $f -o $o
    OBJS="$OBJS $o"
done
ld.lld -T link.ld --gc-sections -o firmware.elf $OBJS
llvm-objcopy -O binary firmware.elf firmware.bin
python3 -c "
import struct,sys
d=open('firmware.bin','rb').read(); d+=b'\0'*((-len(d))%4)
open('firmware.hex','w').write('\n'.join('%08x'%w for w in struct.unpack('<%dI'%(len(d)//4),d))+'\n')
print('firmware', len(d), 'bytes')"
