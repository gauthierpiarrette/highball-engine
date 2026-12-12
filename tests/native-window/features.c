/* Exercise winemac's feature selection without creating a desktop or running Steam. */
#include "config.h"
#include "macdrv.h"
#include <assert.h>
#include <stdio.h>

static TEB teb;
static DWORD fixture_style, fixture_ex_style;
static HWND fixture_owner;
static const char *fixture_title = "", *window_class = "SDL_app";
static struct macdrv_window_features last;
static unsigned int updates;
bool native_steam_library_window, native_game_window;

static int copy_text(WCHAR *dst, size_t capacity, const char *src)
{
    size_t n = 0;
    while (n + 1 < capacity && src[n]) { dst[n] = src[n]; n++; }
    dst[n] = 0;
    return n;
}
static int fixture_class_name(UNICODE_STRING *name)
{
    return copy_text(name->Buffer, name->MaximumLength / sizeof(WCHAR), window_class);
}
#undef NtCurrentTeb
#define NtCurrentTeb() (&teb)
#define NtUserGetWindowRelative(hwnd, rel) fixture_owner
#define NtUserGetWindowLongW(hwnd, offset) ((offset) == GWL_STYLE ? fixture_style : fixture_ex_style)
#define NtUserInternalGetWindowText(hwnd, dst, cap) copy_text(dst, cap, fixture_title)
#define NtUserGetClassName(hwnd, real, name) fixture_class_name(name)
#undef TRACE
#define TRACE(...) ((void)0)
/* The fixture process is never Quicken. */
#undef wcsicmp
#define wcsicmp(left, right) 1
#undef GetCurrentThread
#include "window.c"

void macdrv_set_cocoa_window_features(macdrv_window win, const struct macdrv_window_features *wf)
{
    last = *wf;
    updates++;
}
void macdrv_set_cocoa_window_title(macdrv_window win, const WCHAR *str, size_t len) {}

int main(void)
{
    PEB peb = {0};
    RTL_USER_PROCESS_PARAMETERS params = {0};
    WCHAR exe[] = {'s','t','e','a','m','w','e','b','h','e','l','p','e','r','.','e','x','e',0};
    WCHAR empty[] = {0};
    const RECT outer = {0,0,800,600}, visible = {4,24,796,596};
    struct macdrv_win_data data = {0};
    struct macdrv_window_features wf;

    teb.Peb = &peb;
    peb.ProcessParameters = &params;
    params.ImagePathName.Buffer = exe;
    data.hwnd = (HWND)1;
    data.cocoa_window = (macdrv_window)&data;
    data.rects.window = data.rects.visible = data.rects.client = outer;
    win_datas = CFDictionaryCreateMutable(NULL, 0, NULL, NULL);
    CFDictionarySetValue(win_datas, data.hwnd, &data);
    fixture_style = WS_POPUP | WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
    fixture_ex_style = WS_EX_APPWINDOW;
    fixture_title = "Steam";
    assert(!get_cocoa_window_features(&data, fixture_style, fixture_ex_style).title_bar);
    native_steam_library_window = true;
    assert(get_cocoa_window_features(&data, fixture_style, fixture_ex_style).title_bar);
    const char *other[] = {"", "Friends", "Chat", "Steam Settings", "SteamX"};
    for (size_t i = 0; i < ARRAY_SIZE(other); ++i)
    {
        fixture_title = other[i];
        macdrv_SetWindowText(data.hwnd, empty);
        assert(updates == i + 1 && !last.title_bar);
    }
    fixture_title = "Steam";
    macdrv_SetWindowText(data.hwnd, empty);
    assert(last.title_bar);
    fixture_owner = (HWND)2;
    assert(!get_cocoa_window_features(&data, fixture_style, fixture_ex_style).title_bar);
    fixture_owner = NULL;
    window_class = "Other";
    assert(!get_cocoa_window_features(&data, fixture_style, fixture_ex_style).title_bar);

    native_steam_library_window = false;
    fixture_style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    fixture_ex_style = 0;
    data.rects.client = data.rects.visible = visible;
    wf = get_cocoa_window_features(&data, fixture_style, fixture_ex_style);
    assert(wf.title_bar && !wf.native_game_window && !wf.resizable);
    native_game_window = true;
    wf = get_cocoa_window_features(&data, fixture_style, fixture_ex_style);
    assert(wf.title_bar && wf.native_game_window && !wf.resizable);
    wf = get_cocoa_window_features(&data, fixture_style | WS_THICKFRAME, fixture_ex_style);
    assert(wf.title_bar && wf.native_game_window && wf.resizable);
    assert(!get_cocoa_window_features(&data, fixture_style | WS_POPUP, fixture_ex_style).native_game_window);
    assert(!get_cocoa_window_features(&data, fixture_style, WS_EX_TOOLWINDOW).native_game_window);
    data.fullscreen = true;
    assert(!get_cocoa_window_features(&data, fixture_style, fixture_ex_style).native_game_window);
    data.fullscreen = false;
    data.rects.client = outer;
    assert(!get_cocoa_window_features(&data, fixture_style, fixture_ex_style).native_game_window);
    data.rects.visible = outer;
    wf = get_cocoa_window_features(&data, fixture_style, fixture_ex_style);
    assert(!wf.title_bar && !wf.native_game_window);
    puts("Window feature checks passed.");
    return 0;
}
