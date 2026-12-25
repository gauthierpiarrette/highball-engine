# F2 and F3 on rotates and shifts under Rosetta

`repprobe.c`: the test for `patches/0057`. Each instruction is assembled into a new executable page, called once and
caught by a vectored handler that records the exception and steps over it. A prefixed test passes when its value
matches a C model and its CF, PF, ZF, SF and OF match the same instruction without the prefix, which is what an x86
processor gives. One extra test runs F2 D3 CD (repne ror ebp,cl) from the image's own `.text`.

Output: one line per test, `PASS`, `FAIL` with the values, or `EXC <code> at +<offset>`, then a `done:` line.

On x64-crossover26.3-r35 and x64-sikarugir10.0_6-r30 (M1 Pro, macOS 27.0, 2026-12-25) every F2 or F3 form of rol,
ror, rcl, rcr, shl, sal and sar raises c000001d, in the 32-bit and the 64-bit build. shr runs. With `0057` the
register forms should pass, and the memory form, F2 0F CD (bswap) and F2 0F B7 (movzx) should still raise c000001d.

```sh
i686-w64-mingw32-gcc -O1 -o repprobe32.exe repprobe.c
x86_64-w64-mingw32-gcc -O1 -o repprobe64.exe repprobe.c
WINEPREFIX=/tmp/rep wine repprobe32.exe; WINEPREFIX=/tmp/rep wine repprobe64.exe
```
