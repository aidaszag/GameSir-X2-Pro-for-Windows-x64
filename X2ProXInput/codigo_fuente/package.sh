#!/bin/sh
# Builds, tests and packages X2ProXInput_win_x64.zip
set -e
cd "$(dirname "$0")"
./build.sh
./run_tests.sh
OUT=${1:-../X2ProXInput_win_x64.zip}
STAGE=build/stage/X2ProXInput
rm -rf build/stage && mkdir -p "$STAGE/codigo_fuente"
cp build/X2ProXInput.exe dist_files/*.bat "$STAGE/"
for f in LEEME.txt LICENCIAS_TERCEROS.txt; do  # UTF-8 BOM + CRLF for Notepad
  printf '\357\273\277' > "$STAGE/$f"; sed 's/$/\r/' "dist_files/$f" >> "$STAGE/$f"
done
cp -r src tests third_party compat dist_files build.sh run_tests.sh package.sh COMPILAR.md LICENSE "$STAGE/codigo_fuente/"
rm -f "$OUT"
(cd build/stage && zip -qr -X "$(realpath -m "../../$OUT")" X2ProXInput)
echo "OK: $OUT"
