#!/bin/sh
# Builds and runs the file engine + PSRAM test (tb_files.cpp).
set -e
cd "$(dirname "$0")"
verilator --cc --exe --build -O2 -j 2 --top-module files_top -Wno-fatal -Wno-WIDTH -Wno-UNUSED -Wno-MULTIDRIVEN \
    -Mdir obj files_top.sv ../pocket_files.sv ../psram32.sv tb_files.cpp > build.log 2>&1 || { tail -30 build.log; exit 1; }
./obj/Vfiles_top
