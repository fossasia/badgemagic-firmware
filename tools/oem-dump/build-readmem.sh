#!/bin/sh
# Rebuilds the 64-byte packet embedded in read_flash.py (READMEM_PACKET) from
# readmem.S and prints it as hex. Needs clang and lld with RISC-V support.
set -e
cd "$(dirname "$0")"
clang --target=riscv32-unknown-elf -march=rv32imac -mabi=ilp32 -c readmem.S -o readmem.o
ld.lld --defsym=bl_read_flash=0x20005842 --defsym=bl_reply_ok=0x20003C64 \
    -Ttext=0x2000605C --no-relax -e pkt readmem.o -o readmem.elf
llvm-objcopy -O binary readmem.elf readmem.bin
xxd -p -c 32 readmem.bin
rm -f readmem.o readmem.elf readmem.bin
