#!/bin/bash
# M-Film's film OS for Nikon Coolpix P510 photos: a page that opens with a double click, no server and no network.
#
#   MFILM_EOS=... MF_CARD_DIR=... bash cameras/nikon-p510/filmos/build.sh [out_dir]
#
# MFILM_EOS: a clone of github.com/HNGSeries/mfilm-canon-film-simulation; MF_CARD_DIR: its unpacked v0.3.0 release
# for the EOS M (film tables, sample pictures). Needs emcc 4, gcc, git, patch and Python 3.
set -euo pipefail
: "${MFILM_EOS:?set MFILM_EOS}"; : "${MF_CARD_DIR:?set MF_CARD_DIR}"
D="$(cd "$(dirname "$0")" && pwd)"; R="$(cd "$D/../../.." && pwd)"
OUT="${1:-$R/build/p510-filmos}"; mkdir -p "$OUT/obj" "$OUT/page/LICENSES"; OUT="$(cd "$OUT" && pwd)"
FOS_REV=47b0a57e6b25d59237a09361ee162aab05e5334d       # as chdk/build_core.sh
rm -rf "$OUT/eos"; mkdir "$OUT/eos"
git -C "$MFILM_EOS" -c core.autocrlf=false archive "$FOS_REV" ml-dev/filmos VERSION | tar -x -C "$OUT/eos"
patch -s -d "$OUT/eos/ml-dev" -p1 --no-backup-if-mismatch < "$R/chdk/core/filmos.patch"
patch -s -d "$OUT/eos/ml-dev" -p1 --no-backup-if-mismatch < "$R/ml/filmos/filmos-sx70.patch"
F="$OUT/eos/ml-dev/filmos"
C="-O2 -std=gnu11 -Wall -Wno-unused-parameter -Wno-unused-function -Wno-unknown-pragmas -DFOS_CR3 -DMF_P510 -DMFILM_VERSION=\"p510\" -I$F -I$R/src -I$R/ml/filmos -I$R/cameras/nikon-p510"
rm -f "$OUT"/obj/*.o; pids=()
c() { emcc $C "$@" & pids+=($!); }
c -Dfos_port_model=sim_port_model -c "$F/sim/port_files.c" -o "$OUT/obj/port_files.o"
for s in web/web sim/fonts sim/films fos_{gfx,film,ui,shelf,spr,pages,hud,print,dark,dev,lab,looks,jpeg,lang}; do c -c "$F/$s.c" -o "$OUT/obj/$(basename $s).o"; done
c -c "$D/p510_jpg.c" -o "$OUT/obj/p510_jpg.o"; c -c "$D/p510_web.c" -o "$OUT/obj/p510_web.o"
c -c "$R/src/mfilm_dev_s.c" -o "$OUT/obj/dev_s.o"
for p in "${pids[@]}"; do wait "$p"; done
emcc -O2 "$OUT"/obj/*.o --js-library "$D/lib.js" -sASYNCIFY -sASYNCIFY_STACK_SIZE=65536 -sSTACK_SIZE=1048576 \
    -sALLOW_MEMORY_GROWTH -sMAXIMUM_MEMORY=2GB -sSINGLE_FILE -sMODULARIZE -sEXPORT_NAME=MFilm -sENVIRONMENT=web,node \
    -sFORCE_FILESYSTEM -sEXPORTED_RUNTIME_METHODS=FS,HEAPU8,HEAPU32,UTF8ToString -o "$OUT/page/mfilm.js"
python3 "$D/pack.py" "$MF_CARD_DIR/ML" "$OUT/page"
cp "$D/index.html" "$D/page.js" "$OUT/page/"
cp "$R/LICENSE" "$OUT/page/LICENSES/LICENSE.txt"; cp "$R/licenses/CORE-NOTICE.txt" "$OUT/page/LICENSES/"
cp "$MF_CARD_DIR"/{THIRD_PARTY,SPEKTRAFILM_LICENSE,SPEKTRAFILM_CHANGELOG}.txt "$OUT/page/LICENSES/"
ls -l "$OUT/page"
