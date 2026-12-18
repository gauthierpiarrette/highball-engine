# AES-ECB through bcrypt

`aesecb.c`: the regression test for `patches/0044`. It encrypts and decrypts the FIPS-197 C.1 block with an AES-128
key in ECB mode, then imports the RFC 3394 test vectors 4.1 (128-bit KEK) and 4.6 (256-bit KEK) as
`Rfc3565KeyWrapBlob` and checks the unwrapped keys. 5 checks.

Without `0044` the process dies at the ECB decrypt: GnuTLS hands nettle a CBC block size of 0 for a cipher opened
without an IV, nettle divides by it, and the division by zero happens on the unix side where no Windows handler can
catch it (`Exception frame is not in stack limits`). Key unwrap decrypts with ECB, so it dies the same way.

Output: an `ok:` or `FAIL:` line per check, then `N of 5 checks failed`. Exit status 0 when all pass, 1 otherwise.

```sh
x86_64-w64-mingw32-gcc -O2 -Wall -Wextra -Werror aesecb.c -lbcrypt -o aesecb.exe
WINEPREFIX=/tmp/aesecb-prefix wine aesecb.exe
```
