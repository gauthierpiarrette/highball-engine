/* Regression test for patches/0044: AES-ECB decryption and RFC 3394 key unwrap through bcrypt. */
#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <string.h>

static int failures;

static void check( const char *name, int ok )
{
    printf( "%s: %s\n", ok ? "ok" : "FAIL", name );
    fflush( stdout );
    if (!ok) failures++;
}

/* FIPS-197 C.1 */
static void test_ecb( BCRYPT_ALG_HANDLE alg )
{
    static const UCHAR want[16] = {0x69,0xc4,0xe0,0xd8,0x6a,0x7b,0x04,0x30,0xd8,0xcd,0xb7,0x80,0x70,0xb4,0xc5,0x5a};
    UCHAR key[16], pt[16], ct[16], back[16];
    BCRYPT_KEY_HANDLE k;
    ULONG n, i;

    for (i = 0; i < 16; i++) { key[i] = i; pt[i] = i * 0x11; }
    BCryptSetProperty( alg, BCRYPT_CHAINING_MODE, (UCHAR *)BCRYPT_CHAIN_MODE_ECB, sizeof(BCRYPT_CHAIN_MODE_ECB), 0 );
    check( "ECB key", !BCryptGenerateSymmetricKey( alg, &k, NULL, 0, key, 16, 0 ) );
    check( "ECB encrypt", !BCryptEncrypt( k, pt, 16, NULL, NULL, 0, ct, 16, &n, 0 ) && !memcmp( ct, want, 16 ) );
    check( "ECB decrypt", !BCryptDecrypt( k, ct, 16, NULL, NULL, 0, back, 16, &n, 0 ) && !memcmp( back, pt, 16 ) );
    BCryptDestroyKey( k );
    BCryptSetProperty( alg, BCRYPT_CHAINING_MODE, (UCHAR *)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0 );
}

/* RFC 3394 4.1 (128-bit KEK, 128-bit key) and 4.6 (256-bit KEK, 256-bit key) */
static void test_unwrap( BCRYPT_ALG_HANDLE alg, const char *name, ULONG kek_len, const UCHAR *wrapped, ULONG len,
                         const UCHAR *want, ULONG want_len )
{
    UCHAR kek[32], blob[64];
    BCRYPT_KEY_HANDLE k, key;
    ULONG n, i;
    NTSTATUS status;

    for (i = 0; i < 32; i++) kek[i] = i;
    BCryptGenerateSymmetricKey( alg, &k, NULL, 0, kek, kek_len, 0 );
    status = BCryptImportKey( alg, k, BCRYPT_AES_WRAP_KEY_BLOB, &key, NULL, 0, (UCHAR *)wrapped, len, 0 );
    check( name, !status && !BCryptExportKey( key, NULL, BCRYPT_KEY_DATA_BLOB, blob, sizeof(blob), &n, 0 )
                 && n == sizeof(BCRYPT_KEY_DATA_BLOB_HEADER) + want_len
                 && !memcmp( blob + sizeof(BCRYPT_KEY_DATA_BLOB_HEADER), want, want_len ) );
}

int main( void )
{
    static const UCHAR w128[24] = {0x1f,0xa6,0x8b,0x0a,0x81,0x12,0xb4,0x47,0xae,0xf3,0x4b,0xd8,0xfb,0x5a,0x7b,0x82,
                                   0x9d,0x3e,0x86,0x23,0x71,0xd2,0xcf,0xe5};
    static const UCHAR w256[40] = {0x28,0xc9,0xf4,0x04,0xc4,0xb8,0x10,0xf4,0xcb,0xcc,0xb3,0x5c,0xfb,0x87,0xf8,0x26,
                                   0x3f,0x57,0x86,0xe2,0xd8,0x0e,0xd3,0x26,0xcb,0xc7,0xf0,0xe7,0x1a,0x99,0xf4,0x3b,
                                   0xfb,0x98,0x8b,0x9b,0x7a,0x02,0xdd,0x21};
    static const UCHAR k128[16] = {0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff};
    static const UCHAR k256[32] = {0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff,
                                   0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f};
    BCRYPT_ALG_HANDLE alg;

    if (BCryptOpenAlgorithmProvider( &alg, BCRYPT_AES_ALGORITHM, NULL, 0 )) return 2;
    test_ecb( alg );
    test_unwrap( alg, "RFC 3394 unwrap, 128-bit KEK", 16, w128, sizeof(w128), k128, sizeof(k128) );
    test_unwrap( alg, "RFC 3394 unwrap, 256-bit KEK", 32, w256, sizeof(w256), k256, sizeof(k256) );
    printf( "%d of 5 checks failed\n", failures );
    return failures ? 1 : 0;
}
