#!/bin/sh
# Check .fwsc packages with m-bootloader's own code: tools/mboot_check/run.sh PKG...
set -e
here=$(cd "$(dirname "$0")" && pwd); top=$(cd "$here/../.." && pwd)
out=$(mktemp -d)
for p in "$@"; do
  p=$(cd "$(dirname "$p")" && pwd)/$(basename "$p")
  echo "== $p"
  python3 -I "$here/extract.py" "$p" "$out/$(echo "${p#$top/}" | tr / _).bin"
done
docker run --rm -v "$top:$top" -v "$out:/pkgs" -w "$here" -e CARGO_TARGET_DIR=/tmp/t rust:1-slim \
  sh -c 'cargo build -q --release && for f in /pkgs/*.bin; do echo "== $f"; /tmp/t/release/mboot_check "$f" || echo "REFUSED: $f"; done'
