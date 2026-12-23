#!/bin/bash
# Magic Lantern with the M-Film module for the PowerShot SX70 HS, firmware 1.1.1.
#
#   ML_SRC=/path/to/magiclantern_simplified ml/build_sx70.sh [OUT_DIR]
#
# Needs arm-none-eabi-gcc (tried with 10.3), make, zip, python3 and rst2html (python3-docutils).
# ML_SRC is only read. Result: OUT_DIR/card, the files for the card, without the film tables.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$HERE/build/sx70}"
ML_COMMIT=142472e95054d73640f50789ac0fd66325499d82
: "${ML_SRC:?set ML_SRC to a clone of https://github.com/reticulatedpines/magiclantern_simplified}"

got="$(git -C "$ML_SRC" rev-parse HEAD)"
[ "$got" = "$ML_COMMIT" ] || echo "note: tried with Magic Lantern $ML_COMMIT, this is $got" >&2

T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
cp -r "$ML_SRC" "$T/ml"
cp -r "$HERE/ml/mfilm" "$T/ml/modules/mfilm"
cp -r "$HERE/src" "$T/ml/modules/mfilm/core"
echo mfilm >> "$T/ml/platform/SX70.111/modules.included"
# FATAL_WARNINGS=n: this port does not compile with Magic Lantern's -Werror. Only the modules the port
# includes are built; the raw video ones need a newer compiler and do not run on this camera.
make -C "$T/ml/platform/SX70.111" -j"$(nproc)" FATAL_WARNINGS=n ML_MODULES="file_man bench mfilm" > "$T/log" 2>&1 ||
    { grep -E 'error|Error' "$T/log" | tail -20; exit 1; }
grep -E '(mfilm|core/[a-z0-9_]*)\.[ch]:.*warning:' "$T/log" | grep -v Winline || true

# Every symbol the module asks for must be one Magic Lantern gives, or it will not load
Z="$T/ml/platform/SX70.111/build/zip"
missing="$(comm -23 <(sort -u "$T/ml/modules/mfilm/build/mfilm.dep") <(awk '{print $2}' "$Z"/ML/modules/*.sym | sort -u))"
[ -z "$missing" ] || { echo "symbols Magic Lantern does not export:"; echo "$missing"; exit 1; }

mkdir -p "$OUT"
[ ! -e "$OUT/card" ] || { echo "$OUT/card exists: move it away first" >&2; exit 1; }
cp -r "$Z" "$OUT/card"
mkdir -p "$OUT/card/MFILM/LUT"
ls -l "$OUT/card/autoexec.bin" "$OUT/card/ML/modules/"
