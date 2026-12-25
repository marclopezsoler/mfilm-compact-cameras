#!/bin/bash
# M-Film's film OS (canisters, rolls, darkroom) for the PowerShot SX200 IS, as a CHDK 1.7.0 module.
#
#   CHDK_SRC=/path/to/chdk MFILM_EOS=/path/to/mfilm-canon-film-simulation bash chdk/build_filmos_sx200.sh [out_dir]
#
# Both source trees are only read. Result: out_dir/MFILMOS.FLT, and out_dir/MFILM with the fonts, films and
# canisters. With MF_CARD_DIR (an unpacked M-Film 0.3.0 release for the EOS M) the film tables and sample
# pictures too. Needs arm-none-eabi-gcc 9 to 11 with newlib, gcc, patch, git and Python 3.
set -euo pipefail
: "${CHDK_SRC:?set CHDK_SRC to a CHDK 1.7.0 source tree}"
: "${MFILM_EOS:?set MFILM_EOS to a clone of github.com/HNGSeries/mfilm-canon-film-simulation}"
R="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$R/build/sx200-filmos}"
FOS_REV=47b0a57e6b25d59237a09361ee162aab05e5334d       # as chdk/build_core.sh
mkdir -p "$OUT/obj" "$OUT/tools" "$OUT/MFILM/DATA/LANG" "$OUT/MFILM/LICENSES"
OUT="$(cd "$OUT" && pwd)"
HASH="${MF_GIT_HASH:-$(git -C "$R" rev-parse --short=7 HEAD 2>/dev/null || echo nogit)}"
VER="$(sed -n 's/^BUILD_NUMBER := //p' "$CHDK_SRC/version.inc" | tr -d '\r')"
case "$VER" in 1.7*) ;; *) echo "FAIL: $CHDK_SRC is not CHDK 1.7.x"; exit 1 ;; esac

rm -rf "$OUT/eos"; mkdir "$OUT/eos"
git -C "$MFILM_EOS" -c core.autocrlf=false archive "$FOS_REV" ml-dev/filmos ml-dev/films | tar -x -C "$OUT/eos"
patch -s -d "$OUT/eos/ml-dev" -p1 --no-backup-if-mismatch < "$R/chdk/core/filmos.patch"
patch -s -d "$OUT/eos/ml-dev" -p1 --no-backup-if-mismatch < "$R/ml/filmos/filmos-sx70.patch"
FOS="$OUT/eos/ml-dev/filmos"

# CHDK's host tools, as in build_flt.sh
T="$CHDK_SRC/tools/elf2flt"
gcc -O2 -w -DUSE_INT32_FOR_PTRS -I"$T" -I"$CHDK_SRC/include" -I"$CHDK_SRC/modules" "$T"/{myio,elf-arm,elfflt,main}.c -o "$OUT/tools/elf2flt"
gcc -O2 -w -DBUILD_NUMBER="\"$VER\"" "$CHDK_SRC/tools/makeexport.c" -o "$OUT/tools/makeexport"
(cd "$OUT/tools" && ./makeexport module_exportlist.h exportlist.inc module_hashlist.c "$CHDK_SRC/modules/module_exportlist.c" "$CHDK_SRC/modules/module_exportlist.inc" >/dev/null)
tr -d '\r' < "$OUT/tools/exportlist.inc" | awk 'NF == 2 {print $2}' | sort -u > "$OUT/exported.txt"
tr -d '\r' < "$T/stoplist.txt" > "$OUT/tools/stoplist.txt"

CC=arm-none-eabi-gcc
# Fast (ARM, -O2) where a photograph or the screen is worked on; small (Thumb, -Os) for all the rest: CHDK has 4 MB
# on this camera, for the program and all it works on
FAST=" fos_dev fos_gfx fos_spr fos_jpeg fos_cr3 cf_screen mfilm_cr2 suba "
ARCH="-march=armv5te -mtune=arm946e-s -mfloat-abi=soft"
C="$ARCH -std=gnu11 -mlong-calls -fno-strict-aliasing -fno-common -fno-tree-loop-distribute-patterns -fno-exceptions -fno-unwind-tables
 -fno-asynchronous-unwind-tables -Wall -Wno-unused-parameter -Werror=implicit-function-declaration"
D="-DFOS_POWERSHOT -DFOS_LOWMEM -DFOS_ROW_PAIRS -DFOS_CR3 -DMF_SX200 -DMF_NO_COUNTER -DMF_ROLLS_IN_MFILM -DMF_CAMERA_KIND=CAMERA_PALETTE -DMF_TARGET_CHDK"
CHDK="-nostdinc -I$R/chdk/filmos/shim -I$R/chdk/core/inc -I$CHDK_SRC/include/std -I$CHDK_SRC/include -I$CHDK_SRC/core -I$CHDK_SRC/modules -I$OUT/tools
 -DCHDK_MODULE_CODE -DOPT_ARCHITECTURE=GCC_EABI_THUMB -DCAM_DRAW_8BIT -Wno-builtin-declaration-mismatch"
rm -f "$OUT"/obj/*.o
pids=()
cc() { o="$1"; shift; case "$FAST" in *" $o "*) m="-marm -O2" ;; *) m="-mthumb -Os" ;; esac; $CC $m $C "$@" -o "$OUT/obj/$o.o" & pids+=($!); }
for f in chdk/core/mf_port chdk/core/mf_rolls chdk/core/mf_libc src/mfilm_{fmt,cr2,mem,roll} ml/filmos/sx_core ml/filmos/fos_cr3 chdk/filmos/cf_screen; do
    cc "$(basename $f)" $D $CHDK -DMF_RAW_EXT='".DNG"' "-DMF_GIT_HASH=\"$HASH\"" -include "$R/chdk/filmos/cf_mem.h" \
       -I"$R/src" -I"$R/chdk/core" -I"$R/chdk/filmos" -I"$R/ml/filmos" -I"$FOS" -c "$R/$f.c"
done
cc cf_module $D $CHDK -I"$R/src" -I"$R/chdk/filmos" -c "$R/chdk/filmos/cf_module.c"
cc suba $CHDK -I"$R/src" -w -c "$CHDK_SRC/core/suba.c"
for s in gfx film ui shelf spr pages hud print dark dev lab looks jpeg lang; do
    cc "fos_$s" $D -Dsnprintf=mf_snprintf -Wno-format-truncation -I"$FOS" -I"$R/chdk/core" -I"$R/ml/filmos" -c "$FOS/fos_$s.c"
done
for s in eos_pages eos_dark touch tfont dial lite lens; do
    cc "fos_$s" $D -Dsnprintf=mf_snprintf -Wno-format-truncation -I"$FOS" -I"$R/chdk/core" -c "$R/chdk/core/fos_$s.c"
done
for p in "${pids[@]}"; do wait "$p"; done

$CC -marm $ARCH -o "$OUT/mfilmos.elf" "$OUT"/obj/*.o -nostdlib -Wl,-r -Wl,-d -Wl,-T,"$CHDK_SRC/tools/link-boot.ld" -Wl,-N,-Ttext,0x24 \
    -Wl,--start-group -lm -lgcc -Wl,--end-group
arm-none-eabi-nm -u "$OUT/mfilmos.elf" | awk '{print $2}' | sort -u > "$OUT/undefined.txt"
missing="$(comm -23 "$OUT/undefined.txt" "$OUT/exported.txt")"
arm-none-eabi-size "$OUT/mfilmos.elf"
[ -z "$missing" ] || { echo "FAIL: not exported by CHDK:" $missing; exit 1; }
# one of ours with the name of one of CHDK's would be used in its place without a word
echo "own versions of what CHDK exports too:" $(comm -12 <(arm-none-eabi-nm "$OUT/mfilmos.elf" | awk 'NF == 3 && $2 ~ /[TDB]/ {print $3}' | sort -u) "$OUT/exported.txt")
(cd "$OUT/tools" && ./elf2flt "$OUT/mfilmos.elf" "$OUT/MFILMOS.FLT" -iexportlist.inc -!stoplist.txt > "$OUT/elf2flt.log") ||
    { tail -20 "$OUT/elf2flt.log"; echo "FAIL: elf2flt"; exit 1; }

gcc -O2 -w -I"$FOS" -o "$OUT/tools/fontblob" "$FOS/tools/fontblob.c"
"$OUT/tools/fontblob" "$OUT/MFILM/DATA/FOSFONT.BIN"
python3 "$FOS/tools/genfilms.py" "$OUT/MFILM/DATA/FOSFILMS.BIN"
cp "$FOS/cans/FOSCANS.BIN" "$R/chdk/core/covers/FOSCOVER.BIN" "$OUT/MFILM/DATA/"
cp "$FOS"/lang/pack/*.BIN "$OUT/MFILM/DATA/LANG/"
cp "$R/LICENSE" "$OUT/MFILM/LICENSES/LICENSE.txt"; cp "$R/licenses/CORE-NOTICE.txt" "$OUT/MFILM/LICENSES/"
if [ -n "${MF_CARD_DIR:-}" ]; then
    mkdir -p "$OUT/MFILM/DARKROOM" "$OUT/MFILM/SAMPLES"
    cp "$MF_CARD_DIR"/ML/DARKROOM/LOOK*.LUT "$OUT/MFILM/DARKROOM/"
    cp "$MF_CARD_DIR"/ML/SAMPLES/F*.BMP "$OUT/MFILM/SAMPLES/"
    cp "$MF_CARD_DIR"/ML/data/FOSQR.BIN "$OUT/MFILM/DATA/"
    cp "$MF_CARD_DIR"/{THIRD_PARTY,SPEKTRAFILM_LICENSE,SPEKTRAFILM_CHANGELOG}.txt "$OUT/MFILM/LICENSES/"
fi
ls -l "$OUT/MFILMOS.FLT"
# what is left of CHDK's 4 MB for the film OS to work in; 64 KB stay CHDK's own (tests/run_filmos_sx200.sh)
arm-none-eabi-size "$OUT/mfilmos.elf" | awk 'NR == 2 {print int(4096 - 64 - $4 / 1024)}' > "$OUT/heap_kb.txt"
echo "memory left to work in: $(cat "$OUT/heap_kb.txt") KB"
