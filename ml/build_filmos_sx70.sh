#!/bin/bash
# M-Film's film OS (canisters, rolls, darkroom) for the PowerShot SX70 HS, firmware 1.1.1, as a Magic
# Lantern module, with Magic Lantern itself.
#
#   ML_SRC=/path/to/magiclantern_simplified MFILM_EOS=/path/to/mfilm-canon-film-simulation \
#       ml/build_filmos_sx70.sh [OUT_DIR]
#
# Needs arm-none-eabi-gcc (tried with 10.3), gcc, make, patch, git, zip, python3 and rst2html.
# Both source trees are only read. With MF_CARD_DIR (an unpacked M-Film 0.3.0 release for the EOS M) the
# film tables and sample pictures go on the card too. Result: OUT_DIR/card.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$HERE/build/sx70-filmos}"
ML_COMMIT=142472e95054d73640f50789ac0fd66325499d82
FOS_REV=47b0a57e6b25d59237a09361ee162aab05e5334d       # M-Film for Canon 0.3.0, as chdk/build_core.sh
: "${ML_SRC:?set ML_SRC to a clone of https://github.com/reticulatedpines/magiclantern_simplified}"
: "${MFILM_EOS:?set MFILM_EOS to a clone of https://github.com/HNGSeries/mfilm-canon-film-simulation}"
[ ! -e "$OUT/card" ] || { echo "$OUT/card exists: move it away first" >&2; exit 1; }
got="$(git -C "$ML_SRC" rev-parse HEAD)"
[ "$got" = "$ML_COMMIT" ] || echo "note: tried with Magic Lantern $ML_COMMIT, this is $got" >&2
HASH="${MF_GIT_HASH:-$(git -C "$HERE" rev-parse --short=7 HEAD 2>/dev/null || echo nogit)}"

T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
cp -r "$ML_SRC" "$T/ml"
mkdir "$T/fos"
git -C "$MFILM_EOS" archive "$FOS_REV" ml-dev/filmos ml-dev/films | tar -x -C "$T/fos"
FOS="$T/fos/ml-dev/filmos"
patch -s -d "$T/fos/ml-dev" -p1 --no-backup-if-mismatch < "$HERE/chdk/core/filmos.patch"
patch -s -d "$T/fos/ml-dev" -p1 --no-backup-if-mismatch < "$HERE/ml/filmos/filmos-sx70.patch"

M="$T/ml/modules/filmos"
cp -r "$HERE/ml/filmos" "$M"
cp -r "$HERE/src" "$M/core"
cp -r "$HERE/chdk/core" "$M/shared"
rm -rf "$M/shared/inc"                  # CHDK's stdint.h
cp -r "$FOS" "$M/fos"
echo filmos >> "$T/ml/platform/SX70.111/modules.included"
make -C "$T/ml/platform/SX70.111" -j"$(nproc)" FATAL_WARNINGS=n ML_MODULES="file_man bench filmos" \
    MF_DEFS="-DMF_GIT_HASH=\\\"$HASH\\\"" > "$T/log" 2>&1 || { grep -E ' error:|\*\*\*' "$T/log" | tail -20; exit 1; }
grep -E '(sx_|fos_cr3|shared/mf_|core/).*warning:' "$T/log" | grep -v Winline || true

Z="$T/ml/platform/SX70.111/build/zip"
missing="$(comm -23 <(sort -u "$M/build/filmos.dep") <(awk '{print $2}' "$Z"/ML/modules/*.sym | sort -u))"
[ -z "$missing" ] || { echo "symbols Magic Lantern does not export:"; echo "$missing"; exit 1; }

mkdir -p "$OUT"
rm -rf "$OUT/filmos"
cp -r "$Z" "$OUT/card"
cp -r "$FOS" "$OUT/filmos"               # for tests/run_filmos_sx70.sh
D="$OUT/card/MFILM/DATA"
mkdir -p "$D/LANG" "$OUT/card/MFILM/LICENSES"
gcc -O2 -w -I"$FOS" -o "$T/fontblob" "$FOS/tools/fontblob.c"
"$T/fontblob" "$D/FOSFONT.BIN"
python3 "$FOS/tools/genfilms.py" "$D/FOSFILMS.BIN"
cp "$FOS/cans/FOSCANS.BIN" "$HERE/chdk/core/covers/FOSCOVER.BIN" "$D/"
cp "$FOS"/lang/pack/*.BIN "$D/LANG/"
cp "$HERE/LICENSE" "$OUT/card/MFILM/LICENSES/LICENSE.txt"
cp "$HERE/licenses/CORE-NOTICE.txt" "$OUT/card/MFILM/LICENSES/"
if [ -n "${MF_CARD_DIR:-}" ]; then
    mkdir -p "$OUT/card/MFILM/DARKROOM" "$OUT/card/MFILM/SAMPLES"
    cp "$MF_CARD_DIR"/ML/DARKROOM/LOOK*.LUT "$OUT/card/MFILM/DARKROOM/"
    cp "$MF_CARD_DIR"/ML/SAMPLES/F*.BMP "$OUT/card/MFILM/SAMPLES/"
    cp "$MF_CARD_DIR"/ML/data/FOSQR.BIN "$D/"
    cp "$MF_CARD_DIR"/{THIRD_PARTY,SPEKTRAFILM_LICENSE,SPEKTRAFILM_CHANGELOG}.txt "$OUT/card/MFILM/LICENSES/"
fi
ls -l "$OUT/card/autoexec.bin" "$OUT/card/ML/modules/filmos.mo"
