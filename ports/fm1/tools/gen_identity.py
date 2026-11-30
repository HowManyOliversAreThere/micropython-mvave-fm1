#!/usr/bin/env python3
"""Emit build_identity.c (layout, 32-byte build id, update identity) like Build.ps1.

usage: gen_identity.py FM1_OPEN_DIR [EXTRA_FILES...]
The build id hashes the SDK manifest and every app/ file (plus any extra
files given), so different port sources give a different id.
"""
import hashlib, os, re, sys

# User partition size; the SDK checks it against the packaged USER record.
USER_BYTES = int(os.environ.get('FM1_USER_BYTES', 536576))
UPDATE_FAMILY = 7

def sha(path):
    with open(path, 'rb') as f:
        return hashlib.sha256(f.read()).hexdigest()

def main():
    root = sys.argv[1]
    version = open(os.path.join(root, 'app/version.h')).read()
    product = re.search(r'^#define FM1_UPDATE_PRODUCT "(FM-1_8[0-9]{6})"\s*$', version, re.M).group(1)
    inputs = ['dx7', sha(os.path.join(root, 'sdk/manifest.json'))]
    files = []
    for dirpath, _, names in os.walk(os.path.join(root, 'app')):
        files += [os.path.join(dirpath, n) for n in names]
    for path in sorted(files):
        inputs.append(os.path.relpath(path, root).replace(os.sep, '/') + ':' + sha(path))
    for path in sys.argv[2:]:
        inputs.append('port/' + os.path.basename(path) + ':' + sha(path))
    ident = hashlib.sha256('\n'.join(inputs).encode()).hexdigest()
    id_bytes = ','.join('0x' + ident[i:i + 2] for i in range(0, 64, 2))
    print('#include "layout.h"')
    print('const struct fm1_firmware_layout fm1_layout = {%dU,%dU};' % (USER_BYTES, UPDATE_FAMILY))
    print('const unsigned char fm1_build_id[32] = {%s};' % id_bytes)
    print('const unsigned char fm1_update_identity[27] = "%s";' % product)

main()
