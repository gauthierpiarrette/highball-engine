#!/bin/sh
# Usage: sh lookup.sh /path/to/patched/wine/source
set -eu
source_dir=${1:?pass the Wine source directory after applying the Intel patch series}
source_dir=$(cd "$source_dir" && pwd -P)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
tmp=$(pwd -P)
cc -Wall -Wextra -Werror -I "$source_dir/dlls/ntdll/unix" -x c -o lookup - <<'C'
#include "game_loader.h"

int main( int argc, char **argv )
{
    char path[PATH_MAX];
    if (argc != 4) return 1;
    puts( lookup_game_loader( argv[1], argv[2], argv[3], path ) ? path : "default" );
    return 0;
}
C

prefix="$tmp/prefix"
root="$prefix/highball-identities"
map="$root/steam-123.paths"
bundle="$root/steam-123/Test.app/Contents/MacOS"
game="$tmp/game/Test.exe"
mkdir -p "$bundle" "$tmp/game" "$tmp/other" "$tmp/engine" "$tmp/old-engine"
touch "$game" "$tmp/other/Test.exe" "$tmp/engine/ntdll.so" "$tmp/old-engine/ntdll.so" "$bundle/wine"
chmod +x "$bundle/wine"
ln -s "$tmp/engine/ntdll.so" "$bundle/ntdll.so"
ln -s "$game" "$tmp/alias.exe"

check() {
    actual=$(./lookup "$prefix" "$1" "$tmp/engine")
    if [ "$actual" != "$2" ]; then
        echo "$1: expected $2, got $actual" >&2
        exit 1
    fi
}

check "$game" default
printf 'Test.app\n%s\n' "$game" > "$map"
check "$game" "$bundle/wine"
check "$tmp/alias.exe" "$bundle/wine"
check "$tmp/other/Test.exe" default
ln -sf "$tmp/old-engine/ntdll.so" "$bundle/ntdll.so"
check "$game" default
rm "$tmp/old-engine/ntdll.so"
check "$game" default
ln -sf "$tmp/engine/ntdll.so" "$bundle/ntdll.so"
chmod -x "$bundle/wine"
check "$game" default
chmod +x "$bundle/wine"
printf '../Test.app\n%s\n' "$game" > "$map"
check "$game" default
printf 'All loader lookup checks passed.\n'
