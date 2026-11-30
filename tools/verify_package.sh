#!/bin/sh
# Check tools/fm1_package.py against M-VAVE's sdk/Package.cs byte-for-byte.
#   tools/verify_package.sh ELF OUTDIR
# Needs the fm1-build image (toolchain) and mcr.microsoft.com/dotnet/sdk:8.0.
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ELF="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
OUT="$(mkdir -p "$2" && cd "$2" && pwd)"
FM1="$ROOT/ref/fm1_open"
PRODUCT=$(sed -n 's/^#define FM1_UPDATE_PRODUCT "\(.*\)"/\1/p' "$FM1/app/version.h")
"$ROOT/tools/dock" python3 -c "
import sys; sys.path.insert(0, '$ROOT/ports/fm1/tools')
import fm1_package
open('$OUT/app.bin','wb').write(fm1_package.app_image('/jieli/pi32v2/bin/objcopy', '$ELF'))"
"$ROOT/tools/dock" python3 "$ROOT/ports/fm1/tools/fm1_package.py" /jieli/pi32v2/bin/objcopy "$ELF" "$FM1" "$OUT/python.fwsc" > /dev/null
mkdir -p "$OUT/cs"
USER=${FM1_USER_BYTES:-536576}
sed "s/UserSize = 536576/UserSize = $USER/" "$FM1/sdk/Package.cs" > "$OUT/cs/Package.cs"
cat > "$OUT/cs/Program.cs" <<CS
var app = System.IO.File.ReadAllBytes(args[0]);
FM1.Package.Create(app, args[1], args[2], int.Parse(args[4]), args[3]);
CS
cat > "$OUT/cs/verify.csproj" <<CS
<Project Sdk="Microsoft.NET.Sdk"><PropertyGroup><OutputType>Exe</OutputType>
<TargetFramework>net8.0</TargetFramework><ImplicitUsings>enable</ImplicitUsings></PropertyGroup></Project>
CS
docker run --rm -v "$ROOT:$ROOT" -w "$OUT/cs" mcr.microsoft.com/dotnet/sdk:8.0 \
  dotnet run -v q -- "$OUT/app.bin" "$FM1/sdk/tools/pack" "$OUT/csharp.fwsc" "$PRODUCT" "$USER" > /dev/null
cmp "$OUT/python.fwsc" "$OUT/csharp.fwsc" && echo "identical: $(wc -c < "$OUT/python.fwsc") bytes ($PRODUCT)"
