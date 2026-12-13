#!/bin/sh
# Exercise the patched driver's policy on macOS without showing a window.
set -eu
src=$(cd "${1:?pass the patched Wine source directory}" && pwd)
build=$(cd "${2:?pass the configured Wine build directory}" && pwd)
here=$(cd "$(dirname "$0")" && pwd)
driver="$src/dlls/winemac.drv"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

cc -arch x86_64 -std=gnu11 -O1 -D__WINESRC__ -DWINE_UNIX_LIB -DIS_WOW64_BUILD \
    -I"$build/include" -I"$src/include" -I"$driver" -Wl,-dead_strip \
    "$here/features.c" -framework CoreFoundation -framework CoreGraphics -o "$tmp/features"
"$tmp/features"
