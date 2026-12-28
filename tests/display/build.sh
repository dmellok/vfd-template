#!/bin/sh
# Usage: sh build.sh ABSOLUTE_PROJECT_PATH (run in a temporary directory)
set -eu
here=$(cd "$(dirname "$0")" && pwd)
lib="$1/lib/U8g2/src"
cc -DU8X8_USE_PINS -ffunction-sections -fdata-sections -I"$lib/clib" -c \
    "$lib"/clib/u8g2_*.c "$lib"/clib/u8x8_*.c
case $(uname) in
    Darwin) strip=-Wl,-dead_strip ;;
    *) strip=-Wl,--gc-sections ;;
esac
c++ -std=c++17 -DU8X8_USE_PINS -I"$here" -I"${2:-$1/src}" -I"$1/src" -I"$lib" "$here/capture.cpp" ./*.o "$strip" -o capture
