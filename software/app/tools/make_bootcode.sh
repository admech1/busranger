#!/bin/bash
# tools/bootcode.asm -> src/bootcode.h (needs nasm)
set -e
cd "$(dirname "$0")"; t=$(mktemp)
nasm -f bin -o "$t" bootcode.asm
{ echo "// Made by tools/make_bootcode.sh from tools/bootcode.asm: partition table's start code, then the disk's (512 bytes each)"
  echo "#pragma once"; echo "#include <cstdint>"; echo "static const uint8_t kBootCode[1024] = {"
  od -An -v -tx1 "$t" | sed 's/ \([0-9a-f][0-9a-f]\)/0x\1,/g'; echo "};"; } > ../src/bootcode.h
rm "$t"
