#!/bin/sh
# Cross-compiles X2ProXInput.exe (Windows x64, statically linked) with mingw-w64 on Linux.
set -e
cd "$(dirname "$0")"
CXX=${CXX:-x86_64-w64-mingw32-g++-posix}
mkdir -p build
$CXX -std=c++17 -O2 -s -municode -Wall -Wextra -Wno-unused-parameter -Wno-cast-function-type -Wno-unknown-pragmas \
  -DWIN32_LEAN_AND_MEAN -DNOMINMAX -D_WIN32_WINNT=0x0A00 \
  -Icompat -Ithird_party/ViGEmClient/include \
  src/main.cpp src/hid_win.cpp src/mapping.cpp third_party/ViGEmClient/src/ViGEmClient.cpp \
  -static -static-libgcc -static-libstdc++ \
  -lsetupapi -lhid -ladvapi32 -lshell32 -o build/X2ProXInput.exe
echo "OK: build/X2ProXInput.exe"
