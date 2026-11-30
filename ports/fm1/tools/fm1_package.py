#!/usr/bin/env python3
"""Build an FM1 update package (.fwsc) from a linked firmware ELF.

A line-by-line port of M-VAVE's sdk/Package.cs (FM1 Open V14; MIT, from
kagaimiq's jl-misctools formats and ciphers). Its output is checked
byte-for-byte against Package.cs by tools/verify_package.sh.

usage: fm1_package.py OBJCOPY ELF FM1_OPEN_DIR OUTPUT.fwsc [PRODUCT]
PRODUCT defaults to FM1_UPDATE_PRODUCT from app/version.h (FM-1_8xxxxxx).
Writes OUTPUT.fwsc and prints the flash layout as JSON.
"""
import json, os, re, subprocess, sys, tempfile

AREA, ENTRY_POINT, APP_DATA = 0x4000, 0x02000120, 0x120
FLASH_LIMIT, BT_SIZE, MINIMUM_VM = 0xff000, 4096, 32768
# User partition (projects, samples, DX7 library). Stock: 536576. A smaller
# partition must match the app build (FM1_USER_BYTES, see Makefile).
USER_SIZE = int(os.environ.get('FM1_USER_BYTES', 536576))
PUBLIC_CODE = 0x980f

def _crc_table():
    table = []
    for i in range(256):
        v = i << 8
        for _ in range(8):
            v = ((v << 1) ^ (0x1021 if v & 0x8000 else 0)) & 0xffff
        table.append(v)
    return table
CRC_TABLE = _crc_table()

def crc(data, begin=0, length=None):
    if length is None:
        length = len(data) - begin
    v = 0
    for b in data[begin:begin + length]:
        v = ((v << 8) ^ CRC_TABLE[(v >> 8) ^ b]) & 0xffff
    return v

def cipher(buf, begin, length, state):
    for i in range(begin, begin + length):
        buf[i] ^= state & 0xff
        state = ((state << 1) ^ (0x1021 if state & 0x8000 else 0)) & 0xffff

def round_up(size, alignment):
    return (size + alignment - 1) & -alignment

class Image:
    def __init__(self, size, fill):
        self.b = bytearray([fill]) * size
    def number(self, offset, value, width):
        for n in range(width):
            self.b[offset + n] = (value >> (8 * n)) & 0xff
    def copy(self, offset, data):
        self.b[offset:offset + len(data)] = data
    def text(self, offset, value):
        self.copy(offset, value.encode('ascii'))
    def checksum(self, field, offset, size):
        self.number(field, crc(self.b, offset, size), 2)
    def record(self, offset, name, crc_value, address, size, attributes, last, extra):
        self.b[offset:offset + 32] = bytes(32)
        self.number(offset + 2, crc_value, 2)
        self.number(offset + 4, address, 4)
        self.number(offset + 8, size & 0xffffffff, 4)
        self.number(offset + 12, attributes, 2)
        self.number(offset + 14, last, 2)
        for n in range(16, 32):
            self.b[offset + n] = 255
        self.text(offset + 16, name)
        self.b[offset + 16 + len(name)] = 0
        if extra is not None:
            self.number(offset + 28, extra, 4)
        self.checksum(offset, offset + 2, 30)

def read_resource(directory, name, size):
    with open(os.path.join(directory, name), 'rb') as f:
        data = f.read()
    if len(data) != size:
        raise ValueError('unexpected FM1 resource: ' + name)
    return data

def u16(b, o):
    return b[o] | b[o + 1] << 8

def encode_boot(plain):
    result = bytearray(plain)
    banks = u16(plain, 0)
    if banks < 1 or banks > len(plain) // 16:
        raise ValueError('invalid boot directory')
    previous_end = banks * 16
    for i in range(banks):
        header = i * 16
        length = u16(plain, header + 2)
        start = int.from_bytes(plain[header + 8:header + 12], 'little', signed=True)
        if (length == 0 or start < previous_end or start > len(plain) - length or
                crc(plain, header, 14) != u16(plain, header + 14) or
                crc(plain, start, length) != u16(plain, header + 12)):
            raise ValueError('invalid boot bank')
        cipher(result, header, 16, 65535)
        cipher(result, start, length, 65535)
        previous_end = start + length
    return bytes(result)

def build_flash(application, directory, end, vm_end):
    boot = read_resource(directory, 'uboot.boot', 14488)
    config = read_resource(directory, 'boot-config.bin', 721)
    tool = read_resource(directory, 'cfg_tool.bin', 383)
    image, settings = Image(end, 255), Image(34 + len(config), 0)
    # Deterministic jl-misctools chipkeybin descriptor for the public image.
    for bit in range(16):
        settings.b[bit] = 16
        settings.b[16 + bit] = 16 ^ (255 if ((PUBLIC_CODE >> bit) & 1) == 0 else 0)
    settings.checksum(32, 0, 32)
    settings.copy(34, config)
    # AC791N boot header fields from the verified FM1 boot resources.
    image.copy(0, bytes([0, 0, 0x20, 2, 0x2f, 0x10, 0x4c, 0xc9, 0, 0xf0, 0x0f, 0, 0x10, 0x10, 0xa4, 0xff,
                         0x4e, 0x5d, 0x0b, 0x41, 0xe0, 0xcd, 0x78, 0x1d, 0xc8, 0x56, 0x41, 0x7f, 0xb3, 0x67, 0xcf, 0x9f]))
    image.checksum(0, 2, 30)
    config_at = 160 + len(boot)
    image.record(32, 'uboot.boot', crc(boot), 160, len(boot), 0, 0, None)
    image.record(64, 'isd_config.ini', crc(settings.b), config_at, len(settings.b), 0x8002, 0, None)
    image.record(96, 'app_dir_head', 65535, AREA, 0xffffffff, 0xff81, 0, None)
    image.record(128, 'key_mac', 65535, FLASH_LIMIT, 4096, 0x0112, 65535, None)
    for p in range(0, 160, 32):
        cipher(image.b, p, 32, 65535)
    image.copy(160, encode_boot(boot))
    image.copy(config_at, settings.b)
    payload_size = APP_DATA + len(application) + len(tool)
    app = AREA + APP_DATA
    image.copy(app, application)
    image.copy(app + len(application), tool)
    image.record(AREA + 32, 'app.bin', crc(application), APP_DATA, len(application), 0xff82, 0, None)
    image.record(AREA + 64, 'cfg_tool.bin', crc(tool), APP_DATA + len(application), len(tool), 0xff82, 0, None)
    image.record(AREA + 96, 'VM', 65535, end, vm_end - end, 0x8112, 0, MINIMUM_VM)
    image.record(AREA + 128, 'PRCT', 65535, 0, end, 0x8292, 0, 0x45444f43)
    image.record(AREA + 160, 'BTIF', 65535, vm_end, BT_SIZE, 0x8192, 1, 0x4f545541)
    image.record(AREA, 'app_area_head', crc(image.b, AREA + 32, payload_size - 32), ENTRY_POINT, payload_size, 0xff83, 0, None)
    reserved = AREA + payload_size
    image.record(reserved + 32, 'USER', 65535, FLASH_LIMIT - USER_SIZE, USER_SIZE, 0x8192, 1, 0x4f545541)
    image.record(reserved, 'EXT_RESERVED', crc(image.b, reserved + 32, 32), 32, 64, 0xff93, 1, None)
    for p in range(0, payload_size + 64, 32):
        cipher(image.b, AREA + p, min(32, payload_size + 64 - p), PUBLIC_CODE ^ (p >> 2))
    return image

def wrap(flash, loader, product):
    if not 1 <= len(loader) < 32768:
        raise ValueError('invalid FM1 update loader')
    loader_at = 1024 + round_up(len(flash.b), 32)
    total = loader_at + round_up(len(loader), 32)
    ufw = Image(total, 255)
    ufw.b[0:224] = bytes(224)
    files, names = (bytes(flash.b), loader), ('flash.bin', 'ota.bin')
    for i, data in enumerate(files):
        record = 64 + i * 80
        ufw.number(record, 0 if i == 0 else 100, 2)
        ufw.number(record + 2, i, 2)
        ufw.number(record + 4, crc(data), 2)
        ufw.number(record + 8, 1024 if i == 0 else loader_at, 4)
        ufw.number(record + 12, len(data), 4)
        ufw.number(record + 16, round_up(len(data), 32), 4)
        ufw.text(record + 64, names[i])
        cipher(ufw.b, record, 80, 65535)
    ufw.number(4, total, 4)
    ufw.number(8, 2, 2)
    ufw.number(10, 4, 2)
    ufw.number(12, 512, 4)
    ufw.text(16, 'AC791N')
    ufw.checksum(2, 64, 160)
    ufw.checksum(0, 2, 62)
    cipher(ufw.b, 0, 64, 65535)
    ufw.copy(1024, files[0])
    ufw.copy(loader_at, loader)
    out = bytearray()
    for source in range(total):
        out.append(ufw.b[source])
        if source < 940 and (source + 1) % 47 == 0:
            index = source // 47
            out.append((ord(product[index]) + index + 1) & 0xff if index < len(product) else 125)
    return bytes(out)

def create(app, resources, output, user_bytes, product):
    if not product or not re.fullmatch(r'FM-1_8[0-9]{6}', product):
        raise ValueError('invalid FM1 update identity')
    limit = FLASH_LIMIT - USER_SIZE - BT_SIZE - MINIMUM_VM - AREA - APP_DATA - 383 - 64
    if not app or len(app) > limit or user_bytes != USER_SIZE:
        raise ValueError('application does not fit the FM1 layout (%d > %d)' % (len(app), limit))
    image_size = round_up(AREA + APP_DATA + len(app) + 383 + 64, 4096)
    user_at, vm_end = FLASH_LIMIT - USER_SIZE, FLASH_LIMIT - USER_SIZE - BT_SIZE
    if image_size > vm_end - MINIMUM_VM:
        raise ValueError('insufficient FM1 settings space')
    image = build_flash(app, resources, image_size, vm_end)
    with open(os.path.join(resources, 'ota.bin'), 'rb') as f:
        package = wrap(image, f.read(), product)
    with open(output, 'wb') as f:
        f.write(package)
    return {'flash_bytes': 1048576, 'FLASH_BIN_SIZE': image_size, 'FLASH_NEED_SIZE': FLASH_LIMIT,
            'VM_START_ADDR': image_size, 'VM_END_ADDR': vm_end, 'VM_REAL_SIZE': vm_end - image_size,
            'BTIF_RESERVED_START': vm_end, 'BTIF_RESERVED_END': user_at, 'USER_RESERVED_START': user_at,
            'USER_RESERVED_END': FLASH_LIMIT, 'app_bytes': len(app), 'package_bytes': len(package)}

def app_image(objcopy, elf):
    """.text + .data + .ram0_data + .cache_ram_data, as Build.ps1 concatenates them."""
    with open(elf, 'rb') as f:
        if int.from_bytes(f.read(28)[24:28], 'little') != ENTRY_POINT:
            raise ValueError('package entry must match the verified FM1 firmware entry')
    parts = []
    with tempfile.TemporaryDirectory() as tmp:
        for sec in ('text', 'data', 'ram0_data', 'cache_ram_data'):
            out = os.path.join(tmp, sec + '.bin')
            subprocess.run([objcopy, '-O', 'binary', '-j', '.' + sec, elf, out], check=True)
            with open(out, 'rb') as f:
                parts.append(f.read())
    return b''.join(parts)

def main():
    objcopy, elf, fm1, output = sys.argv[1:5]
    if len(sys.argv) > 5:
        product = sys.argv[5]
    else:
        version = open(os.path.join(fm1, 'app/version.h')).read()
        product = re.search(r'^#define FM1_UPDATE_PRODUCT "(FM-1_8[0-9]{6})"\s*$', version, re.M).group(1)
    layout = create(app_image(objcopy, elf), os.path.join(fm1, 'sdk/tools/pack'), output, USER_SIZE, product)
    print(json.dumps(layout))

if __name__ == '__main__':
    main()
