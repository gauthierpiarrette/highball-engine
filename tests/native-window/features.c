/* Exercise winemac's feature selection without creating a desktop. */
#include "config.h"
#include "macdrv.h"
#include <assert.h>
#include <stdio.h>

static TEB teb;
static DWORD fixture_style, fixture_ex_style;
static HWND fixture_owner;
#undef NtCurrentTeb
#define NtCurrentTeb() (&teb)
#define NtUserGetWindowRelative(hwnd, rel) fixture_owner
#define NtUserGetWindowLongW(hwnd, offset) ((offset) == GWL_STYLE ? fixture_style : fixture_ex_style)
#define NtUserGetClassName(hwnd, real, name) 0
bool native_game_window;
#undef TRACE
#define TRACE(...) ((void)0)
/* The fixture process is never Quicken. */
#undef wcsicmp
#define wcsicmp(left, right) 1
#undef GetCurrentThread
#include "window.c"

int main(void)
{
    PEB peb = {0};
    RTL_USER_PROCESS_PARAMETERS params = {0};
    WCHAR exe[] = {'g','.','e','x','e',0};

    const RECT outer = {0,0,800,600}, visible = {4,24,796,596};
    struct macdrv_win_data data = {0};
    struct macdrv_window_features wf;

    teb.Peb = &peb;
    peb.ProcessParameters = &params;
    params.ImagePathName.Buffer = exe;
    data.hwnd = (HWND)1;
    data.rects.window = outer;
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
