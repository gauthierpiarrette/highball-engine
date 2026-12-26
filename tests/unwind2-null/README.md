# RtlVirtualUnwind2 with NULL outputs

`unwind2null.c`: the test for `patches/0056`. It calls ntdll's `RtlVirtualUnwind2` on x64 with NULL for outputs the
caller does not want, one case per process, on a leaf (cases 1, 2, 7), on a function body with and without a handler
(3, 4, 8) and on an epilog (5). Case 6 is the control, with every output given.

Output: one line per case. A fault is caught by a vectored handler that names the module, the access and the
address, and the process exits with 3. Exit 0 means the call returned.

On x64-crossover26.3-r35 and x64-sikarugir10.0_6-r30 (M1 Pro, macOS 27.0, 2026-12-25) case 6 passes and the seven
NULL cases fault on a write to address 0 in ntdll.dll.

```sh
x86_64-w64-mingw32-gcc -O2 -Wall -Wextra -Werror unwind2null.c -o unwind2null.exe
for c in 1 2 3 4 5 6 7 8; do WINEPREFIX=/tmp/u2n wine unwind2null.exe $c; done
```
