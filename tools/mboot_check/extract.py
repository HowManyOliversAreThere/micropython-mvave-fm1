"""Extract flash.bin from a .fwsc with m-bootloader's own package code
(ref/m-bootloader/tools/fwsc.py), checking what its MIDI mode checks."""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'ref/m-bootloader/tools'))
from fwsc import unweave, entries  # noqa: E402
from bankcb import crc16  # noqa: E402

identity, prefix, image = unweave(Path(sys.argv[1]).read_bytes())
print(f'identity {identity}, {prefix} prefix blocks')
files = entries(image)
for e in files:
    print(f"  {e['name']:<16} type {e['type']:#x} {e['size']:>7} bytes crc {e['crc']:04x}")
flash = [e for e in files if e['type'] == 0]
assert len(flash) == 1, 'no single type-0 flash.bin'
data = image[flash[0]['offset']:flash[0]['offset'] + flash[0]['size']]
assert crc16(data) == flash[0]['crc'], 'flash.bin member CRC mismatch'
print('flash.bin member CRC ok')
Path(sys.argv[2]).write_bytes(data)
