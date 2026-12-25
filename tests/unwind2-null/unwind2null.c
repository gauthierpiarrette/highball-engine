/* unwind2null.c: calls ntdll's RtlVirtualUnwind2 on x64 with NULL output pointers, the
 * cases Wine a55cddce98 (Paul Gofman, wine-11.8) stops crashing on. One case per process:
 *   unwind2null.exe <case>
 * Prints one line. A fault is caught by a vectored handler that names the faulting module,
 * the access kind and the address, then exits with code 3. Exit 0 = the call returned.
 * Cases 1, 2, 7: the leaf path (no RUNTIME_FUNCTION). Cases 3, 4, 8: a function with unwind
 * info, PC in its body. Case 5: PC on its epilog. Case 6: control, every output given.
 *   x86_64-w64-mingw32-gcc -O2 -Wall -Wextra -Werror unwind2null.c -o unwind2null.exe
 *   for c in 1 2 3 4 5 6 7 8; do WINEPREFIX=/tmp/u2n wine unwind2null.exe $c; done */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef NTSTATUS (WINAPI *unwind2_fn)( ULONG type, ULONG_PTR base, ULONG_PTR pc,
                                       RUNTIME_FUNCTION *function, CONTEXT *context,
                                       BOOLEAN *mach_frame_unwound, void **data,
                                       ULONG_PTR *frame_ret, KNONVOLATILE_CONTEXT_POINTERS *ctx_ptr,
                                       ULONG_PTR *limit_low, ULONG_PTR *limit_high,
                                       PEXCEPTION_ROUTINE *handler_ret, ULONG flags );

static int current_case;

static LONG CALLBACK veh( EXCEPTION_POINTERS *ep )
{
    EXCEPTION_RECORD *rec = ep->ExceptionRecord;
    char name[MAX_PATH] = "?";
    HMODULE mod = NULL;

    if (GetModuleHandleExA( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (const char *)rec->ExceptionAddress, &mod ))
        GetModuleFileNameA( mod, name, sizeof(name) );
    if (rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && rec->NumberParameters >= 2)
        printf( "case %d: FAULT %08lx at %p (%s+%#llx) %s address %#llx\n", current_case,
                rec->ExceptionCode, rec->ExceptionAddress, name,
                (unsigned long long)((char *)rec->ExceptionAddress - (char *)mod),
                rec->ExceptionInformation[0] == 1 ? "write" : "read",
                (unsigned long long)rec->ExceptionInformation[1] );
    else
        printf( "case %d: FAULT %08lx at %p (%s)\n", current_case, rec->ExceptionCode,
                rec->ExceptionAddress, name );
    fflush( stdout );
    ExitProcess( 3 );
    return EXCEPTION_CONTINUE_SEARCH;
}

int main( int argc, char **argv )
{
    static const BYTE code[] =
    {
        0x48, 0x83, 0xec, 0x28,                          /* 00: sub $0x28,%rsp (prolog) */
        0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,  /* 04: body */
        0x90, 0x90, 0x90, 0x90,
        0x48, 0x83, 0xc4, 0x28,                          /* 10: add $0x28,%rsp (epilog) */
        0xc3,                                            /* 14: ret */
    };
    /* version 1, flags, prolog 4, 1 opcode: at 4, UWOP_ALLOC_SMALL (2), info 4 = 0x28 bytes */
    static const BYTE info_plain[] = { 0x01, 0x04, 0x01, 0x00, 0x04, 0x42, 0x00, 0x00 };
    static const BYTE info_handler[] = { 0x01 | (UNW_FLAG_EHANDLER << 3), 0x04, 0x01, 0x00, 0x04, 0x42, 0x00, 0x00,
                                         0x00, 0x02, 0x00, 0x00,              /* handler rva 0x200 */
                                         0x05, 0x06, 0x07, 0x08 };            /* handler data */
    unwind2_fn pRtlVirtualUnwind2;
    RUNTIME_FUNCTION f_plain = { 0x00, 0x20, 0x100 }, f_handler = { 0x00, 0x20, 0x140 };
    KNONVOLATILE_CONTEXT_POINTERS ctx_ptr;
    ULONG64 stack[64];
    PEXCEPTION_ROUTINE handler = (void *)0xdeadbeef;
    void *data = (void *)0xdeadbeef;
    ULONG_PTR frame = 0;
    CONTEXT context;
    BYTE *base;
    NTSTATUS status;
    int i;

    if (argc < 2) { printf( "usage: unwind2null <1-8>\n" ); return 2; }
    current_case = atoi( argv[1] );

    pRtlVirtualUnwind2 = (unwind2_fn)(void *)GetProcAddress( GetModuleHandleA( "ntdll.dll" ), "RtlVirtualUnwind2" );
    if (!pRtlVirtualUnwind2) { printf( "case %d: no RtlVirtualUnwind2 export\n", current_case ); return 4; }

    base = VirtualAlloc( NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE );
    memset( base, 0xcc, 0x1000 );
    memcpy( base, code, sizeof(code) );
    memcpy( base + 0x100, info_plain, sizeof(info_plain) );
    memcpy( base + 0x140, info_handler, sizeof(info_handler) );

    for (i = 0; i < 64; i++) stack[i] = 0x1000 + i;
    memset( &context, 0, sizeof(context) );
    memset( &ctx_ptr, 0, sizeof(ctx_ptr) );
    context.ContextFlags = CONTEXT_FULL;
    context.Rsp = (ULONG_PTR)stack;

    AddVectoredExceptionHandler( 1, veh );

    switch (current_case)
    {
    case 1: /* leaf, UNW_FLAG_NHANDLER, data NULL */
        status = pRtlVirtualUnwind2( UNW_FLAG_NHANDLER, (ULONG_PTR)base, (ULONG_PTR)base + 8, NULL, &context,
                                     NULL, NULL, &frame, &ctx_ptr, NULL, NULL, &handler, 0 );
        break;
    case 2: /* leaf, handler_ret NULL */
        status = pRtlVirtualUnwind2( UNW_FLAG_NHANDLER, (ULONG_PTR)base, (ULONG_PTR)base + 8, NULL, &context,
                                     NULL, &data, &frame, &ctx_ptr, NULL, NULL, NULL, 0 );
        break;
    case 3: /* body, no handler in the unwind info, handler_ret NULL */
        status = pRtlVirtualUnwind2( UNW_FLAG_NHANDLER, (ULONG_PTR)base, (ULONG_PTR)base + 8, &f_plain, &context,
                                     NULL, &data, &frame, &ctx_ptr, NULL, NULL, NULL, 0 );
        break;
    case 4: /* body, matching exception handler, handler_ret NULL */
        status = pRtlVirtualUnwind2( UNW_FLAG_EHANDLER, (ULONG_PTR)base, (ULONG_PTR)base + 8, &f_handler, &context,
                                     NULL, &data, &frame, &ctx_ptr, NULL, NULL, NULL, 0 );
        break;
    case 5: /* epilog, handler_ret NULL */
        status = pRtlVirtualUnwind2( UNW_FLAG_NHANDLER, (ULONG_PTR)base, (ULONG_PTR)base + 0x10, &f_plain, &context,
                                     NULL, &data, &frame, &ctx_ptr, NULL, NULL, NULL, 0 );
        break;
    case 6: /* control: every output given */
        status = pRtlVirtualUnwind2( UNW_FLAG_EHANDLER, (ULONG_PTR)base, (ULONG_PTR)base + 8, &f_handler, &context,
                                     NULL, &data, &frame, &ctx_ptr, NULL, NULL, &handler, 0 );
        break;
    case 7: /* leaf, UNW_FLAG_NHANDLER, data and handler_ret NULL (upstream test's first call) */
        status = pRtlVirtualUnwind2( UNW_FLAG_NHANDLER, (ULONG_PTR)base, (ULONG_PTR)base + 8, NULL, &context,
                                     NULL, NULL, &frame, &ctx_ptr, NULL, NULL, NULL, 0 );
        break;
    case 8: /* body, UNW_FLAG_NHANDLER, data and handler_ret NULL */
        status = pRtlVirtualUnwind2( UNW_FLAG_NHANDLER, (ULONG_PTR)base, (ULONG_PTR)base + 8, &f_plain, &context,
                                     NULL, NULL, &frame, &ctx_ptr, NULL, NULL, NULL, 0 );
        break;
    default:
        printf( "unknown case\n" );
        return 2;
    }

    printf( "case %d: returned %#lx rip %#llx rsp-off %lld handler %p data %p%s\n", current_case, status,
            (unsigned long long)context.Rip, (long long)(context.Rsp - (ULONG_PTR)stack), handler, data,
            (current_case == 4 || current_case == 6) && data != (void *)0xdeadbeef && *(DWORD *)data == 0x08070605
            ? " (handler data ok)" : "" );
    return 0;
}
