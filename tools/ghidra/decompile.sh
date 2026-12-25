#!/bin/bash
# usage: decompile.sh                                          -> decompiled/alf232c-rom.*, from dump/board0.rom
#        decompile.sh ALF.device SoftSCSI_OktagonC9X.device   -> the same for the two disk files
set -e
here=$(cd "$(dirname "$0")" && pwd); root=$here/../..
GHIDRA=${GHIDRA:-/opt/ghidra}; OBJDUMP=${OBJDUMP:-/opt/amiga/bin/m68k-amigaos-objdump}
FD=${FD:-$HOME/amiga/AmigaOS/AmigaOS3.2/NDK3.2/FD}
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
one() { # file base symbols output
  if [ "$1" = "$root/dump/board0.rom" ]; then cp "$1" "$tmp/$4.bin"; else python3 "$here/prep.py" link "$1" "$2" "$tmp/$4.bin"; fi
  "$GHIDRA/support/analyzeHeadless" "$tmp" "p_$4" -import "$tmp/$4.bin" -loader BinaryLoader \
    -loader-baseAddr "0x$2" -processor 68000:BE:32:default -noanalysis -scriptPath "$here" \
    -postScript ExportC.java "$here/$3" "$tmp/$4.c" > "$tmp/log" 2>&1 || { tail -30 "$tmp/log"; exit 1; }
  [ -s "$tmp/$4.c" ] || { tail -40 "$tmp/log"; exit 1; }
  python3 "$here/prep.py" names "$FD" "$tmp/$4.c" "$root/decompiled/$4.c"
  python3 "$here/prep.py" asm "$FD" "$tmp/$4.bin" "$2" "$here/$3" "$OBJDUMP" "$root/decompiled/$4.asm"
}
if [ $# = 0 ]; then one "$root/dump/board0.rom" e90000 rom-symbols.txt alf232c-rom; exit; fi
one "$1" e901a4 alf-symbols.txt alf.device-2.13
one "$2" 0 softscsi-oktagon-symbols.txt softscsi-oktagonc9x-3.15
