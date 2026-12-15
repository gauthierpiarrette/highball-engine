/* Build with x86_64-w64-mingw32-gcc -O2 -static in a clean test directory.
 * Copy the probe to RelicCardinal.exe and OtherGameProbe.exe. Both should
 * report ADL absent without HB_AOE4. With HB_AOE4=1, run RelicCardinal.exe
 * with "present" and the full Windows path to OtherGameProbe.exe. Only the
 * parent should load ADL. Keep the game files and any DLLs out of this test. */
#include <windows.h>
#include <stdio.h>
#include <string.h>

struct versions { char driver[256], catalyst[256], web_link[256]; };
typedef int (__cdecl *versions_fn)(struct versions *);

int main(int argc, char **argv)
{
    HMODULE module = LoadLibraryA("atiadlxx.dll");
    struct versions info = {0};
    versions_fn query;
    int present = argc >= 2 && !strcmp(argv[1], "present");
    if (!module)
    {
        DWORD error = GetLastError();
        printf("atiadlxx absent, error=%lu\n", error);
        return present || error != ERROR_MOD_NOT_FOUND;
    }
    if (!present) { puts("FAIL: private ADL exposed to a launch outside its gate"); return 2; }
    query = (void *)GetProcAddress(module, "ADL_Graphics_Versions_Get");
    if (!query || query(&info) || strncmp(info.driver, "99.19.02-", sizeof("99.19.02-") - 1)) return 3;
    printf("PASS: gated ADL reports %s\n", info.driver);
    if (argc == 3)
    {
        STARTUPINFOA startup = {.cb = sizeof(startup)};
        PROCESS_INFORMATION process;
        DWORD code;
        if (!CreateProcessA(argv[2], NULL, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process)) return 4;
        CloseHandle(process.hThread);
        if (WaitForSingleObject(process.hProcess, 30000) != WAIT_OBJECT_0 ||
            !GetExitCodeProcess(process.hProcess, &code)) return 5;
        CloseHandle(process.hProcess);
        if (code) return 6;
        puts("PASS: child inherits the environment but cannot load the private ADL");
    }
    FreeLibrary(module);
    return 0;
}
