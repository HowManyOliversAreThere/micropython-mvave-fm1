#!/usr/bin/env python3
"""Report how a linked FM1 ELF fits the SDK's fixed 1 MiB flash layout.

usage: fm1_size.py OBJCOPY ELF
Mirrors sdk/Package.cs: the app image is .text + .data + .ram0_data +
.cache_ram_data, and must fit beside the fixed user partition, BT info and
minimum settings (VM) area. Exit status 1 when it does not fit.
"""
import os, subprocess, sys, tempfile

AREA, APP_DATA = 0x4000, 0x120
FLASH_LIMIT, BT_SIZE, MIN_VM = 0xff000, 4096, 32768
# User partition (projects, samples, DX7 library). Stock: 536576.
USER_SIZE = int(os.environ.get('FM1_USER_BYTES', 536576))
LIMIT = FLASH_LIMIT - USER_SIZE - BT_SIZE - MIN_VM - AREA - APP_DATA - 383 - 64

def main():
    objcopy, elf = sys.argv[1:3]
    sizes = {}
    with tempfile.TemporaryDirectory() as tmp:
        for sec in ('text', 'data', 'ram0_data', 'cache_ram_data'):
            out = os.path.join(tmp, sec + '.bin')
            subprocess.run([objcopy, '-O', 'binary', '-j', '.' + sec, elf, out], check=True)
            sizes[sec] = os.path.getsize(out)
    app = sum(sizes.values())
    for sec, n in sizes.items():
        print('  %-15s %8d' % ('.' + sec, n))
    print('  app image       %8d / %d bytes (%.1f%%), %d free' % (app, LIMIT, 100.0 * app / LIMIT, LIMIT - app))
    sys.exit(0 if app <= LIMIT else 1)

main()
