/* repprobe.c: does an F2 or F3 prefix on a rotate or shift (and a few other non-string,
 * non-SSE instructions) execute, fault, or compute the wrong value under Wine and Rosetta?
 * highball-db#1480 (Men of War): mow.exe stops on F2 D3 CD (repne ror ebp, cl).
 *
 * Every test is assembled into a fresh executable page (the game's code is unpacked at run
 * time too), called once, and caught by a vectored exception handler that records the
 * exception code and the fault offset and resumes after the instruction. One extra test runs
 * F2 D3 CD from the image's own .text section.
 *
 * Build: i686-w64-mingw32-gcc -O1 -o repprobe32.exe repprobe.c
 *        x86_64-w64-mingw32-gcc -O1 -o repprobe64.exe repprobe.c
 * Output: one line per test, PASS, FAIL (with the values) or EXC <code> at +<offset>.
 * A prefixed test passes when its value matches the C model and its CF, PF, ZF, SF and OF
 * match the unprefixed control's, which is what a CPU that ignores the prefix gives.
 */
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stddef.h>

typedef uintptr_t U;
typedef unsigned long long u64;
struct state { U in_bp, in_cx, in_fl, out_bp, out_fl, out_cx, mem; };

enum { K_ROL, K_ROR, K_RCL, K_RCR, K_SHL, K_SHR, K_SAR, K_NOT, K_NEG, K_MOV, K_ADD, K_INC, K_BSWAP };
enum { C_CL, C_1, C_IMM5, C_NONE };
enum { D_BP, D_CH, D_MEM };
enum { M_ANY, M_32, M_64 };

struct test
{
    const char *name;
    int len;
    unsigned char b[15];
    int kind, width, cnt, dst, mode;
};

#define MEMDISP 0xEE  /* replaced at run time by offsetof(struct state, mem) */

static const struct test tests[] =
{
    /* controls, no prefix */
    { "D3 CD        ror ebp,cl",      2, {0xd3,0xcd},             K_ROR, 32, C_CL, D_BP, M_ANY },
    { "D3 C5        rol ebp,cl",      2, {0xd3,0xc5},             K_ROL, 32, C_CL, D_BP, M_ANY },
    { "C1 CD 05     ror ebp,5",       3, {0xc1,0xcd,0x05},        K_ROR, 32, C_IMM5, D_BP, M_ANY },
    { "D1 CD        ror ebp,1",       2, {0xd1,0xcd},             K_ROR, 32, C_1, D_BP, M_ANY },
    { "C1 C5 05     rol ebp,5",       3, {0xc1,0xc5,0x05},        K_ROL, 32, C_IMM5, D_BP, M_ANY },
    { "D1 C5        rol ebp,1",       2, {0xd1,0xc5},             K_ROL, 32, C_1, D_BP, M_ANY },
    { "D3 E5        shl ebp,cl",      2, {0xd3,0xe5},             K_SHL, 32, C_CL, D_BP, M_ANY },
    { "D3 ED        shr ebp,cl",      2, {0xd3,0xed},             K_SHR, 32, C_CL, D_BP, M_ANY },
    { "D3 FD        sar ebp,cl",      2, {0xd3,0xfd},             K_SAR, 32, C_CL, D_BP, M_ANY },
    { "D3 D5        rcl ebp,cl",      2, {0xd3,0xd5},             K_RCL, 32, C_CL, D_BP, M_ANY },
    { "D3 DD        rcr ebp,cl",      2, {0xd3,0xdd},             K_RCR, 32, C_CL, D_BP, M_ANY },
    { "D3 F5        sal(/6) ebp,cl",  2, {0xd3,0xf5},             K_SHL, 32, C_CL, D_BP, M_ANY },
    { "C1 E5 05     shl ebp,5",       3, {0xc1,0xe5,0x05},        K_SHL, 32, C_IMM5, D_BP, M_ANY },
    { "66 D3 CD     ror bp,cl",       3, {0x66,0xd3,0xcd},        K_ROR, 16, C_CL, D_BP, M_ANY },
    { "D2 CD        ror ch,cl",       2, {0xd2,0xcd},             K_ROR, 8, C_CL, D_CH, M_ANY },
    { "D0 CD        ror ch,1",        2, {0xd0,0xcd},             K_ROR, 8, C_1, D_CH, M_ANY },
    { "C0 CD 05     ror ch,5",        3, {0xc0,0xcd,0x05},        K_ROR, 8, C_IMM5, D_CH, M_ANY },
    { "D3 4B mm     ror [ebx+mm],cl", 3, {0xd3,0x4b,MEMDISP},     K_ROR, 32, C_CL, D_MEM, M_ANY },
    { "F7 D5        not ebp",         2, {0xf7,0xd5},             K_NOT, 32, C_NONE, D_BP, M_ANY },
    { "F7 DD        neg ebp",         2, {0xf7,0xdd},             K_NEG, 32, C_NONE, D_BP, M_ANY },
    { "8B ED        mov ebp,ebp",     2, {0x8b,0xed},             K_MOV, 32, C_NONE, D_BP, M_ANY },
    { "01 CD        add ebp,ecx",     2, {0x01,0xcd},             K_ADD, 32, C_NONE, D_BP, M_ANY },
    { "FF C5        inc ebp",         2, {0xff,0xc5},             K_INC, 32, C_NONE, D_BP, M_ANY },
    { "0F CD        bswap ebp",       2, {0x0f,0xcd},             K_BSWAP, 32, C_NONE, D_BP, M_ANY },
    { "48 D3 CD     ror rbp,cl",      3, {0x48,0xd3,0xcd},        K_ROR, 64, C_CL, D_BP, M_64 },
    { "48 C1 CD 05  ror rbp,5",       4, {0x48,0xc1,0xcd,0x05},   K_ROR, 64, C_IMM5, D_BP, M_64 },
    { "48 D1 CD     ror rbp,1",       3, {0x48,0xd1,0xcd},        K_ROR, 64, C_1, D_BP, M_64 },
    { "40 D3 CD     ror ebp,cl",      3, {0x40,0xd3,0xcd},        K_ROR, 32, C_CL, D_BP, M_64 },
    /* the five forms asked for */
    { "F2 D3 CD     repne ror ebp,cl", 3, {0xf2,0xd3,0xcd},       K_ROR, 32, C_CL, D_BP, M_ANY },
    { "F3 D3 CD     rep ror ebp,cl",   3, {0xf3,0xd3,0xcd},       K_ROR, 32, C_CL, D_BP, M_ANY },
    { "F2 D3 C5     repne rol ebp,cl", 3, {0xf2,0xd3,0xc5},       K_ROL, 32, C_CL, D_BP, M_ANY },
    { "F2 C1 CD 05  repne ror ebp,5",  4, {0xf2,0xc1,0xcd,0x05},  K_ROR, 32, C_IMM5, D_BP, M_ANY },
    { "F2 D1 CD     repne ror ebp,1",  3, {0xf2,0xd1,0xcd},       K_ROR, 32, C_1, D_BP, M_ANY },
    /* neighbours */
    { "F3 D3 C5     rep rol ebp,cl",   3, {0xf3,0xd3,0xc5},       K_ROL, 32, C_CL, D_BP, M_ANY },
    { "F3 C1 CD 05  rep ror ebp,5",    4, {0xf3,0xc1,0xcd,0x05},  K_ROR, 32, C_IMM5, D_BP, M_ANY },
    { "F3 D1 CD     rep ror ebp,1",    3, {0xf3,0xd1,0xcd},       K_ROR, 32, C_1, D_BP, M_ANY },
    { "F2 C1 C5 05  repne rol ebp,5",  4, {0xf2,0xc1,0xc5,0x05},  K_ROL, 32, C_IMM5, D_BP, M_ANY },
    { "F2 D1 C5     repne rol ebp,1",  3, {0xf2,0xd1,0xc5},       K_ROL, 32, C_1, D_BP, M_ANY },
    { "F2 D3 E5     repne shl ebp,cl", 3, {0xf2,0xd3,0xe5},       K_SHL, 32, C_CL, D_BP, M_ANY },
    { "F2 D3 ED     repne shr ebp,cl", 3, {0xf2,0xd3,0xed},       K_SHR, 32, C_CL, D_BP, M_ANY },
    { "F2 D3 FD     repne sar ebp,cl", 3, {0xf2,0xd3,0xfd},       K_SAR, 32, C_CL, D_BP, M_ANY },
    { "F2 D3 D5     repne rcl ebp,cl", 3, {0xf2,0xd3,0xd5},       K_RCL, 32, C_CL, D_BP, M_ANY },
    { "F2 D3 DD     repne rcr ebp,cl", 3, {0xf2,0xd3,0xdd},       K_RCR, 32, C_CL, D_BP, M_ANY },
    { "F2 D3 F5     repne sal(/6)",    3, {0xf2,0xd3,0xf5},       K_SHL, 32, C_CL, D_BP, M_ANY },
    { "F2 C1 E5 05  repne shl ebp,5",  4, {0xf2,0xc1,0xe5,0x05},  K_SHL, 32, C_IMM5, D_BP, M_ANY },
    { "66 F2 D3 CD  ror bp,cl",        4, {0x66,0xf2,0xd3,0xcd},  K_ROR, 16, C_CL, D_BP, M_ANY },
    { "F2 66 D3 CD  ror bp,cl",        4, {0xf2,0x66,0xd3,0xcd},  K_ROR, 16, C_CL, D_BP, M_ANY },
    { "F2 D2 CD     repne ror ch,cl",  3, {0xf2,0xd2,0xcd},       K_ROR, 8, C_CL, D_CH, M_ANY },
    { "F2 D0 CD     repne ror ch,1",   3, {0xf2,0xd0,0xcd},       K_ROR, 8, C_1, D_CH, M_ANY },
    { "F2 C0 CD 05  repne ror ch,5",   4, {0xf2,0xc0,0xcd,0x05},  K_ROR, 8, C_IMM5, D_CH, M_ANY },
    { "F2 D3 4B mm  ror [ebx+mm],cl",  4, {0xf2,0xd3,0x4b,MEMDISP}, K_ROR, 32, C_CL, D_MEM, M_ANY },
    { "F2 F2 D3 CD  2x repne ror",     4, {0xf2,0xf2,0xd3,0xcd},  K_ROR, 32, C_CL, D_BP, M_ANY },
    { "F3 F2 D3 CD  rep repne ror",    4, {0xf3,0xf2,0xd3,0xcd},  K_ROR, 32, C_CL, D_BP, M_ANY },
    { "3E F2 D3 CD  ds repne ror",     4, {0x3e,0xf2,0xd3,0xcd},  K_ROR, 32, C_CL, D_BP, M_ANY },
    { "F2 3E D3 CD  repne ds ror",     4, {0xf2,0x3e,0xd3,0xcd},  K_ROR, 32, C_CL, D_BP, M_ANY },
    { "F2 F7 D5     repne not ebp",    3, {0xf2,0xf7,0xd5},       K_NOT, 32, C_NONE, D_BP, M_ANY },
    { "F3 F7 D5     rep not ebp",      3, {0xf3,0xf7,0xd5},       K_NOT, 32, C_NONE, D_BP, M_ANY },
    { "F2 F7 DD     repne neg ebp",    3, {0xf2,0xf7,0xdd},       K_NEG, 32, C_NONE, D_BP, M_ANY },
    { "F2 8B ED     repne mov ebp,ebp",3, {0xf2,0x8b,0xed},       K_MOV, 32, C_NONE, D_BP, M_ANY },
    { "F2 01 CD     repne add ebp,ecx",3, {0xf2,0x01,0xcd},       K_ADD, 32, C_NONE, D_BP, M_ANY },
    { "F2 FF C5     repne inc ebp",    3, {0xf2,0xff,0xc5},       K_INC, 32, C_NONE, D_BP, M_ANY },
    { "F2 0F CD     repne bswap ebp",  3, {0xf2,0x0f,0xcd},       K_BSWAP, 32, C_NONE, D_BP, M_ANY },
    { "F2 48 D3 CD  repne ror rbp,cl", 4, {0xf2,0x48,0xd3,0xcd},  K_ROR, 64, C_CL, D_BP, M_64 },
    { "F2 48 C1 CD 05 repne ror rbp,5",5, {0xf2,0x48,0xc1,0xcd,0x05}, K_ROR, 64, C_IMM5, D_BP, M_64 },
    { "F2 48 D1 CD  repne ror rbp,1",  4, {0xf2,0x48,0xd1,0xcd},  K_ROR, 64, C_1, D_BP, M_64 },
    { "F2 40 D3 CD  repne ror ebp,cl", 4, {0xf2,0x40,0xd3,0xcd},  K_ROR, 32, C_CL, D_BP, M_64 },
};
#define NTESTS (sizeof(tests) / sizeof(tests[0]))

#ifdef _WIN64
static const unsigned char pro[] = { 0x55, 0x53, 0x48,0x89,0xcb, 0x48,0x8b,0x6b,0x00, 0x48,0x8b,0x4b,0x08,
                                     0xff,0x73,0x10, 0x9d };
static const unsigned char epi[] = { 0x9c, 0x8f,0x43,0x20, 0x48,0x89,0x6b,0x18, 0x48,0x89,0x4b,0x28,
                                     0x5b, 0x5d, 0xc3 };
#define STUB_BYTES(x) \
    ".byte 0x55,0x53,0x48,0x89,0xcb,0x48,0x8b,0x6b,0x00,0x48,0x8b,0x4b,0x08,0xff,0x73,0x10,0x9d\n" \
    x \
    ".byte 0x9c,0x8f,0x43,0x20,0x48,0x89,0x6b,0x18,0x48,0x89,0x4b,0x28,0x5b,0x5d,0xc3\n"
#define SYM(n) #n
#else
static const unsigned char pro[] = { 0x55, 0x53, 0x8b,0x5c,0x24,0x0c, 0x8b,0x6b,0x00, 0x8b,0x4b,0x04,
                                     0xff,0x73,0x08, 0x9d };
static const unsigned char epi[] = { 0x9c, 0x8f,0x43,0x10, 0x89,0x6b,0x0c, 0x89,0x4b,0x14, 0x5b, 0x5d, 0xc3 };
#define STUB_BYTES(x) \
    ".byte 0x55,0x53,0x8b,0x5c,0x24,0x0c,0x8b,0x6b,0x00,0x8b,0x4b,0x04,0xff,0x73,0x08,0x9d\n" \
    x \
    ".byte 0x9c,0x8f,0x43,0x10,0x89,0x6b,0x0c,0x89,0x4b,0x14,0x5b,0x5d,0xc3\n"
#define SYM(n) "_" #n
#endif

/* F2 D3 CD in the image's own .text, the stub around it as above */
__asm__( ".text\n"
         ".globl " SYM(static_stub) "\n" SYM(static_stub) ":\n"
         STUB_BYTES( ".globl " SYM(static_insn) "\n" SYM(static_insn) ":\n.byte 0xf2,0xd3,0xcd\n" ) );
extern void static_stub( struct state * );
extern unsigned char static_insn[];

static volatile int armed;
static volatile DWORD exc_code;
static volatile LONG_PTR exc_off;
static unsigned char *insn_start;
static int insn_len;

static LONG CALLBACK veh( EXCEPTION_POINTERS *ep )
{
    if (!armed) return EXCEPTION_CONTINUE_SEARCH;
    armed = 0;
    exc_code = ep->ExceptionRecord->ExceptionCode;
    exc_off = (unsigned char *)ep->ExceptionRecord->ExceptionAddress - insn_start;
#ifdef _WIN64
    ep->ContextRecord->Rip = (DWORD64)(insn_start + insn_len);
#else
    ep->ContextRecord->Eip = (DWORD)(insn_start + insn_len);
#endif
    return EXCEPTION_CONTINUE_EXECUTION;
}

static u64 wmask( int w ) { return w >= 64 ? ~0ull : ((1ull << w) - 1); }
static int msb( u64 v, int w ) { return (int)((v >> (w - 1)) & 1); }

/* value, CF and OF of one operation; *of is -1 when the SDM leaves it undefined or untouched */
static u64 model( int kind, int w, unsigned cnt_raw, u64 v, u64 cx, int cf_in, int *cf, int *of, int *shift )
{
    unsigned c = cnt_raw & (w == 64 ? 0x3f : 0x1f), r, i;
    int t, f = cf_in;
    u64 x;

    v &= wmask( w );
    *of = -1; *cf = cf_in; *shift = 0;
    switch (kind)
    {
    case K_NOT: return ~v & wmask( w );
    case K_NEG: return (0 - v) & wmask( w );
    case K_MOV: return v;
    case K_ADD: return (v + cx) & wmask( w );
    case K_INC: return (v + 1) & wmask( w );
    case K_BSWAP: return ((v & 0xff) << 24) | ((v & 0xff00) << 8) | ((v >> 8) & 0xff00) | (v >> 24);
    }
    *shift = 1;
    if (!c) return v;
    switch (kind)
    {
    case K_ROL:
        r = c % w; x = r ? ((v << r) | (v >> (w - r))) & wmask( w ) : v;
        *cf = (int)(x & 1); if (c == 1) *of = msb( x, w ) ^ *cf;
        return x;
    case K_ROR:
        r = c % w; x = r ? ((v >> r) | (v << (w - r))) & wmask( w ) : v;
        *cf = msb( x, w ); if (c == 1) *of = msb( x, w ) ^ (int)((x >> (w - 2)) & 1);
        return x;
    case K_RCL:
        r = w == 8 ? c % 9 : w == 16 ? c % 17 : c;
        for (x = v; r; r--) { t = msb( x, w ); x = ((x << 1) | (u64)f) & wmask( w ); f = t; }
        *cf = f; if (c == 1) *of = msb( x, w ) ^ f;
        return x;
    case K_RCR:
        r = w == 8 ? c % 9 : w == 16 ? c % 17 : c;
        if (c == 1) *of = msb( v, w ) ^ cf_in;
        for (x = v; r; r--) { t = (int)(x & 1); x = (x >> 1) | ((u64)f << (w - 1)); f = t; }
        *cf = f;
        return x;
    case K_SHL:
        for (x = v, i = 0; i < c; i++) { f = msb( x, w ); x = (x << 1) & wmask( w ); }
        *cf = f; if (c == 1) *of = msb( x, w ) ^ f;
        return x;
    case K_SHR:
        for (x = v, i = 0; i < c; i++) { f = (int)(x & 1); x >>= 1; }
        *cf = f; if (c == 1) *of = msb( v, w );
        return x;
    case K_SAR:
        t = msb( v, w );
        for (x = v, i = 0; i < c; i++) { f = (int)(x & 1); x = (x >> 1) | ((u64)t << (w - 1)); }
        *cf = f; if (c == 1) *of = 0;
        return x;
    }
    return v;
}

struct result { int ran; DWORD code; LONG_PTR off; struct state s; };

static void run_bytes( const unsigned char *b, int len, struct state *s, struct result *res )
{
    unsigned char *page = VirtualAlloc( NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE );
    DWORD old;
    void (*fn)( struct state * ) = (void *)page;

    memcpy( page, pro, sizeof(pro) );
    memcpy( page + sizeof(pro), b, len );
    memcpy( page + sizeof(pro) + len, epi, sizeof(epi) );
    VirtualProtect( page, 4096, PAGE_EXECUTE_READ, &old );
    FlushInstructionCache( GetCurrentProcess(), page, 4096 );
    insn_start = page + sizeof(pro);
    insn_len = len;
    exc_code = 0; exc_off = 0;
    armed = 1;
    fn( s );
    armed = 0;
    res->ran = 1; res->code = exc_code; res->off = exc_off; res->s = *s;
    VirtualFree( page, 0, MEM_RELEASE );
}

static void init_state( struct state *s )
{
    memset( s, 0, sizeof(*s) );
#ifdef _WIN64
    s->in_bp = (U)0x123456789abcdef1ull;
#else
    s->in_bp = (U)0x9abcdef1u;
#endif
    s->in_cx = 0xa505;   /* cl = 5, ch = 0xa5 */
    s->in_fl = 0x203;    /* CF set, IF, reserved bit 1 */
    s->mem = (U)0x9abcdef1u;
}

/* expected bp, cx, mem after the test */
static void expect( const struct test *t, const struct state *in, U *bp, U *cx, U *mem, int *cf, int *of, int *shift )
{
    unsigned cnt = t->cnt == C_CL ? (unsigned)(in->in_cx & 0xff) : t->cnt == C_1 ? 1 : t->cnt == C_IMM5 ? 5 : 0;
    u64 op, r;

    *bp = in->in_bp; *cx = in->in_cx; *mem = in->mem;
    if (t->dst == D_CH) op = (in->in_cx >> 8) & 0xff;
    else if (t->dst == D_MEM) op = in->mem & 0xffffffffu;
    else op = (u64)in->in_bp & wmask( t->width );
    r = model( t->kind, t->width, cnt, op, in->in_cx, (int)(in->in_fl & 1), cf, of, shift );
    if (t->dst == D_CH) *cx = (in->in_cx & ~(U)0xff00) | (U)(r << 8);
    else if (t->dst == D_MEM) *mem = (in->mem & ~(U)0xffffffffu) | (U)r;
    else if (t->width == 16) *bp = (in->in_bp & ~(U)0xffff) | (U)r;
    else *bp = (U)r;  /* 32-bit results zero-extend in 64-bit mode */
}

static int same_bytes_no_rep( const struct test *a, const struct test *ctl )
{
    unsigned char s[15];
    int i, n = 0;
    for (i = 0; i < a->len; i++) if (a->b[i] != 0xf2 && a->b[i] != 0xf3) s[n++] = a->b[i];
    if (n == a->len || n != ctl->len) return 0;
    if (ctl->b[0] == 0x3e) return 0;
    for (i = 0; i < n; i++) if (s[i] != ctl->b[i]) return 0;
    return 1;
}

int main( void )
{
    struct result res[NTESTS];
    unsigned int i, j, pass = 0, fail = 0, exc = 0;
    int cpuinfo[4];
    char brand[49] = {0};
    unsigned char memdisp = (unsigned char)offsetof( struct state, mem );

    setvbuf( stdout, NULL, _IONBF, 0 );
    for (i = 0; i < 3; i++)
    {
        __asm__ volatile( "cpuid" : "=a"(cpuinfo[0]), "=b"(cpuinfo[1]), "=c"(cpuinfo[2]), "=d"(cpuinfo[3])
                          : "a"(0x80000002 + i), "c"(0) );
        memcpy( brand + 16 * i, cpuinfo, 16 );
    }
    printf( "repprobe %d-bit, cpu \"%s\"\n", (int)sizeof(void *) * 8, brand );
    AddVectoredExceptionHandler( 1, veh );

    for (i = 0; i < NTESTS; i++)
    {
        const struct test *t = &tests[i];
        unsigned char b[15];
        struct state s;

        res[i].ran = 0;
#ifdef _WIN64
        if (t->mode == M_32) continue;
#else
        if (t->mode == M_64) continue;
#endif
        memcpy( b, t->b, t->len );
        for (j = 0; j < (unsigned)t->len; j++) if (j > 0 && b[j] == MEMDISP && b[j - 1] == 0x4b) b[j] = memdisp;
        init_state( &s );
        run_bytes( b, t->len, &s, &res[i] );
    }

    for (i = 0; i < NTESTS; i++)
    {
        const struct test *t = &tests[i];
        struct state in;
        U ebp, ecx, emem;
        int cf, of, shift, ok;
        const struct result *ctl = NULL;
        char why[200] = "";

        if (!res[i].ran) continue;
        init_state( &in );
        for (j = 0; j < NTESTS; j++)
            if (j != i && res[j].ran && same_bytes_no_rep( t, &tests[j] )) { ctl = &res[j]; break; }
        if (res[i].code)
        {
            printf( "%-34s EXC %08lx at +%ld\n", t->name, (unsigned long)res[i].code, (long)res[i].off );
            exc++;
            continue;
        }
        expect( t, &in, &ebp, &ecx, &emem, &cf, &of, &shift );
        ok = res[i].s.out_bp == ebp && res[i].s.out_cx == ecx && res[i].s.mem == emem;
        if (!ok) snprintf( why, sizeof(why), " value bp=%llx cx=%llx mem=%llx, want bp=%llx cx=%llx mem=%llx",
                           (u64)res[i].s.out_bp, (u64)res[i].s.out_cx, (u64)res[i].s.mem, (u64)ebp, (u64)ecx, (u64)emem );
        if (ok && shift && (int)(res[i].s.out_fl & 1) != cf)
        { ok = 0; snprintf( why, sizeof(why), " CF=%d want %d", (int)(res[i].s.out_fl & 1), cf ); }
        if (ok && shift && of >= 0 && (int)((res[i].s.out_fl >> 11) & 1) != of)
        { ok = 0; snprintf( why, sizeof(why), " OF=%d want %d", (int)((res[i].s.out_fl >> 11) & 1), of ); }
        if (ok && ctl && !ctl->code && ((res[i].s.out_fl ^ ctl->s.out_fl) & 0x8c5))
        { ok = 0; snprintf( why, sizeof(why), " flags %llx, control %llx", (u64)res[i].s.out_fl, (u64)ctl->s.out_fl ); }
        printf( "%-34s %s%s  (flags %03llx)\n", t->name, ok ? "PASS" : "FAIL", why, (u64)res[i].s.out_fl );
        if (ok) pass++; else fail++;
    }

    /* the reporter's bytes from .text */
    {
        struct state s;
        init_state( &s );
        insn_start = static_insn; insn_len = 3; exc_code = 0; exc_off = 0; armed = 1;
        static_stub( &s );
        armed = 0;
        if (exc_code) { printf( "%-34s EXC %08lx at +%ld\n", "F2 D3 CD in .text", (unsigned long)exc_code, (long)exc_off ); exc++; }
        else
        {
            U ebp, ecx, emem; int cf, of, shift;
            struct state in; init_state( &in );
            expect( &tests[0], &in, &ebp, &ecx, &emem, &cf, &of, &shift );
            printf( "%-34s %s\n", "F2 D3 CD in .text", s.out_bp == ebp ? "PASS" : "FAIL" );
            if (s.out_bp == ebp) pass++; else fail++;
        }
    }
    printf( "done: %u pass, %u fail, %u exception\n", pass, fail, exc );
    return 0;
}
