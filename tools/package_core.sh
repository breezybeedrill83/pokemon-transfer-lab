#!/bin/sh
# Builds the Pocket zip from a finished Quartus run:
#   core/pocket/fpga/output_files/ap_core.rbf -> Cores/.../bitstream.rbf_r, then zip.
set -e
cd "$(dirname "$0")/.."
OUT=${1:-pokemon-transfer-lab-pocket.zip}
STAGE=$(mktemp -d)
cp -r core/pocket/dist/. "$STAGE/"
python3 tools/reverse_rbf.py core/pocket/fpga/output_files/ap_core.rbf \
    "$STAGE/Cores/breezybeedrill83.PokemonTransferLab/bitstream.rbf_r"
rm -f "$OUT"
(cd "$STAGE" && zip -r -X "$OLDPWD/$OUT" Cores Platforms)
rm -rf "$STAGE"
echo "$OUT"
