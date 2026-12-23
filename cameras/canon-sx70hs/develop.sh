#!/bin/bash
# Develop PowerShot SX70 HS photos (.CR3) with a film look, on a computer. Needs a C compiler
# (macOS: xcode-select --install).
#
#   develop.sh LUT_FOLDER FILM OUT_FOLDER photo.CR3 [more.CR3 ...]
#
# LUT_FOLDER holds LOOK00.LUT ... LOOK07.LUT (mfilm-0.2.5-tables.zip in M-Film's v0.2.5 release).
# FILM: portra400 cinestill800t ektar100 gold200 superia400 velvia50 hp5 trix400
set -euo pipefail
[ $# -ge 4 ] || { sed -n '2,8p' "$0" | cut -c3-; exit 2; }
lut="$1" film="$2" out="$3"; shift 3
slide=""
# Table number and exposure (stops in 1/65536) of each film: MF_FILMS in src/mfilm_menu.c
case "$film" in
    portra400) n=0 ev=19661 ;;   cinestill800t) n=1 ev=0 ;;   ektar100) n=2 ev=0 ;;
    gold200) n=3 ev=13107 ;;     superia400) n=4 ev=6554 ;;   velvia50) n=5 ev=-19661 slide=--slide ;;
    hp5) n=6 ev=13107 ;;         trix400) n=7 ev=0 ;;
    *) echo "unknown film: $film" >&2; exit 2 ;;
esac
[ -f "$lut/LOOK0$n.LUT" ] || { echo "no $lut/LOOK0$n.LUT" >&2; exit 1; }
root="$(cd "$(dirname "$0")/../.." && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
cc -std=c99 -O2 -DMF_WITH_CR3 -I"$root/src" "$root"/src/mfilm_{mem,cr2,cr3,dev_s}.c "$root/tests/mf_dev_cli.c" -o "$tmp/dev"
mkdir -p "$out"
bad=0
for f in "$@"; do
    name="$(basename "${f%.*}")"
    jpg="$out/${name}_$film.JPG"
    if "$tmp/dev" "$f" "$jpg" --lut "$lut/LOOK0$n.LUT" --ev-q16 "$ev" $slide > "$tmp/log"; then echo "$jpg"
    else echo "$f: $(grep '^err=' "$tmp/log") (E-RAW: C-RAW or damaged file)" >&2; bad=1; fi
done
exit $bad
