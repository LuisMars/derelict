#!/usr/bin/env bash
# Before every install: ./check.sh [BUILD_DIR]. The PC can't show any of this. Needs the ESP-IDF environment.
set -u
b=${1:-build}; bad=0
[[ -f $b/flash_args && -f $b/derelict.bin && -f $b/derelict.elf ]] || { echo "NO: nothing is built in $b"; exit 1; }     # idf.py size would build it all
fail() { echo "NO: $*"; bad=1; }
[[ $(grep -c '^0x' "$b/flash_args") == 1 ]] && grep -q '^0x1a00000 derelict.bin$' "$b/flash_args" || fail "the flash plan is not just derelict.bin at 0x1a00000"
size=$(stat -c %s "$b/derelict.bin"); ((size < 5900000)) || fail "the app is $size bytes"
((size <= 4190000)) || echo "warning: $size bytes is more than the Kode store takes (4190000)"
nfc=$(riscv32-esp-elf-nm "$b/derelict.elf" | grep -ciE 'rfal|st25'); ((nfc == 0)) || fail "ST's NFC code is linked in"
# With less than about 100 kB of fast RAM left the app aborts before it starts, again and again.
free=$(idf.py -B "$b" size 2>/dev/null | awk -F'│' '/DIRAM/ {gsub(/ /, "", $5); print $5; exit}')
((${free:-0} > 100000)) || fail "only ${free:-?} bytes of fast RAM left: move tables with main/linker.lf"
((bad)) || echo "ok: $size bytes, $free bytes of fast RAM left"
exit $bad
