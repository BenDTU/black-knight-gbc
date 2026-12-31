#!/usr/bin/env python3
"""Turn the linker's Intel HEX plus the data banks into a .gbc ROM.

usage: mkrom.py program.ihx bankdir out.gbc
"""
import sys
from pathlib import Path

BANK = 0x4000
BANKS = 16                                  # 256 KB

# The boot ROM refuses to start a cartridge without this header bitmap.
LOGO = bytes.fromhex(
    "CEED6666CC0D000B03730083000C000D0008111F8889000E"
    "DCCC6EE6DDDDD999BBBB67636E0EECCCDDDC999FBBB9333E")


def main(ihx, bankdir, out):
    rom = bytearray(b"\xff" * (BANK * BANKS))
    top = 0
    base = 0
    for line in Path(ihx).read_text().split():
        data = bytes.fromhex(line[1:])
        n, addr, kind = data[0], data[1] << 8 | data[2], data[3]
        if kind == 0:
            addr += base
            if addr >= 2 * BANK:
                sys.exit(f"program data at {addr:#x}: code must fit in 32 KB")
            rom[addr:addr + n] = data[4:4 + n]
            top = max(top, addr + n)
        elif kind == 4:
            base = (data[4] << 8 | data[5]) << 16

    for path in sorted(Path(bankdir).glob("bank*.bin")):
        num = int(path.stem[4:])
        blob = path.read_bytes()
        if num < 2 or len(blob) > BANK:
            sys.exit(f"bad data bank {path}")
        rom[num * BANK:num * BANK + len(blob)] = blob

    rom[0x104:0x134] = LOGO
    rom[0x134:0x143] = b"RAVENKEEP".ljust(15, b"\0")
    rom[0x143] = 0xC0                       # Game Boy Color only
    rom[0x144:0x146] = b"00"
    rom[0x146] = 0
    rom[0x147] = 0x1B                       # MBC5 + RAM + battery
    rom[0x148] = 3                          # 256 KB
    rom[0x149] = 2                          # 8 KB save RAM
    rom[0x14A] = 1
    rom[0x14B] = 0x33
    rom[0x14C] = 0
    rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 0xFF
    rom[0x14E:0x150] = b"\0\0"
    total = sum(rom) & 0xFFFF
    rom[0x14E:0x150] = total.to_bytes(2, "big")
    Path(out).write_bytes(rom)
    print(f"{out}: program {top} of {2 * BANK} bytes")


main(*sys.argv[1:])
