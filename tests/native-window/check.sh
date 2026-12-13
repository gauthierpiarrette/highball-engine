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

# Use Wine's actual AppKit methods with a recorder for the size setters.
sed -n '/^static NSUInteger style_mask_for_features(/,/^}/p' "$driver/cocoa_window.m" > "$tmp/mask.inc"
sed -n '/^    - (BOOL) fixedGameInSpace$/,/^    }/p' "$driver/cocoa_window.m" > "$tmp/fixed.inc"
sed -n '/^    - (BOOL) preventResizing$/,/^    }/p' "$driver/cocoa_window.m" > "$tmp/prevent.inc"
sed -n '/^    - (void) adjustFeaturesForState$/,/^    }/p' "$driver/cocoa_window.m" > "$tmp/limits.inc"
sed -n '/^    - (BOOL) windowShouldZoom:/,/^    }/p' "$driver/cocoa_window.m" > "$tmp/zoom.inc"
cc -arch x86_64 -Wno-deprecated-declarations -I"$driver" -I"$src/include" -I"$tmp" "$here/geometry.m" -framework AppKit -o "$tmp/geometry"
"$tmp/geometry"

sed -n '/^    - (BOOL) updateGameCursorClipForWindow:/,/^    }/p' "$driver/cocoa_app.m" > "$tmp/update.inc"
sed -n '/^    - (BOOL) requestCursorClip:/,/^    }/p' "$driver/cocoa_app.m" > "$tmp/request.inc"
cc -arch x86_64 -I"$tmp" "$here/cursor.m" -framework AppKit -o "$tmp/cursor"
"$tmp/cursor"
