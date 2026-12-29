#!/bin/sh
# Unit tests of the mapping/normalisation/calibration logic and the service helpers.
set -e
cd "$(dirname "$0")"
mkdir -p build
g++ -std=c++17 -Wall -Wextra -O1 src/mapping.cpp tests/test_mapping.cpp -o build/test_mapping
./build/test_mapping
g++ -std=c++17 -Wall -Wextra -O1 tests/test_svcutil.cpp -o build/test_svcutil
./build/test_svcutil
if command -v wine >/dev/null 2>&1 && command -v x86_64-w64-mingw32-g++-posix >/dev/null 2>&1; then
  x86_64-w64-mingw32-g++-posix -std=c++17 -O2 -static src/mapping.cpp tests/test_mapping.cpp -o build/test_mapping.exe
  WINEDEBUG=-all wine build/test_mapping.exe
  x86_64-w64-mingw32-g++-posix -std=c++17 -O2 -static tests/test_svcutil.cpp -o build/test_svcutil.exe
  WINEDEBUG=-all wine build/test_svcutil.exe
fi
