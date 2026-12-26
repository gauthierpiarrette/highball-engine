#!/bin/sh
# Puts Apple's D3DMetal (Game Porting Toolkit 4.0b4 or newer, ARM64X build) into a copy of an arm64-line
# engine, so x86-64 games run under FEX with Direct3D 12/11 drawn by D3DMetal instead of vkd3d-proton/DXVK.
# Needs an engine with patches-arm64 0068 (the full CrossOver macdrv_functions table). Apple's files are not in this
# repository: pass the "redist/lib" folder of your own GPTK copy.
#
#   install-into-engine.sh <GPTK redist/lib> <engine folder (has engine/lib/wine)> [wine prefix]
#
# Notes from the first bring-up (2026-12-14, GPTK 4.0b4):
#  - the files must go INTO the engine's lib/wine: Wine searches its own folders before WINEDLLPATH, so
#    otherwise its own d3d12 (Wine's, on vkd3d) loads;
#  - every *.so of D3DMetal must stay a SYMLINK to ONE libd3dshared.dylib, as GPTK ships them: one image
#    means one shared state. Copies made d3d12 miss dxgi's Win32 table (jump to 0), DLSS see no device
#    (0xBAD00004) and GPU fences time out;
#  - an x64 process on ARM64EC Wine finds a builtin DLL only through a system32 placeholder, so nvngx.dll
#    (DLSS -> MetalFX) is copied into the prefix's system32 when a prefix is given.
set -e
gptk=${1:?GPTK redist/lib folder}; engine=${2:?engine folder}; prefix=$3
lib="$engine/engine/lib"; w="$lib/wine"
[ -d "$gptk/wine/aarch64-windows" ] && [ -d "$gptk/external/D3DMetal.framework" ] || { echo "not a GPTK redist/lib: $gptk" >&2; exit 1; }
[ -d "$w/aarch64-windows" ] || { echo "no engine/lib/wine/aarch64-windows in $engine" >&2; exit 1; }
nm -gU "$w/aarch64-unix/winemac.so" 2>/dev/null | grep -q _macdrv_functions_count || echo "warning: winemac.so has no macdrv_functions_count: an engine without patches-arm64 0068, a window swapchain will jump to address 0" >&2

rm -rf "$lib/external"; mkdir -p "$lib/external"
cp -R "$gptk/external/." "$lib/external/"
for f in "$gptk/wine/aarch64-windows/"*; do cp -f "$f" "$w/aarch64-windows/"; done
for f in "$gptk/wine/aarch64-unix/"*; do
    n=$(basename "$f"); rm -f "$w/aarch64-unix/$n"
    if [ -L "$f" ]; then ln -s "$(readlink "$f")" "$w/aarch64-unix/$n"; else cp -f "$f" "$w/aarch64-unix/"; fi
done
# DLSS: the NGX core under the name games load.
cp -f "$w/aarch64-windows/nvngx-on-metalfx.dll" "$w/aarch64-windows/nvngx.dll"
rm -f "$w/aarch64-unix/nvngx.so"; ln -s ../../external/libd3dshared.dylib "$w/aarch64-unix/nvngx.so"
if [ -n "$prefix" ]; then
    if [ -d "$prefix/drive_c/windows/system32" ]; then
        cp -f "$w/aarch64-windows/nvngx.dll" "$prefix/drive_c/windows/system32/nvngx.dll"
    else
        echo "warning: no drive_c/windows/system32 in $prefix, nvngx.dll was not copied there" >&2
    fi
fi
echo "D3DMetal $(/usr/libexec/PlistBuddy -c 'Print CFBundleShortVersionString' "$lib/external/D3DMetal.framework/Resources/Info.plist" 2>/dev/null || echo '?') installed into $engine"
echo "Run games with WINEDLLOVERRIDES='d3d12,d3d12core,dxgi,d3d11,d3d10core,nvngx=b'."
