#!/bin/sh
# Build the simulation: firmware, then Verilator.
set -e
cd "$(dirname "$0")"
../sw/build.sh
cp ../sw/firmware.hex ../rtl/font8x8.hex .
verilator --cc --exe --build -O2 -j 2 --top-module lab_soc -Wno-fatal -Wno-WIDTH -Wno-UNUSED \
  -Wno-PINCONNECTEMPTY -Wno-CASEINCOMPLETE -Wno-MULTIDRIVEN -Wno-UNOPTFLAT \
  ../rtl/bram.sv ../rtl/cart_bus.sv ../rtl/lab_soc.sv ../third_party/picorv32.v tb.cpp -Mdir obj -o Vlab_soc
