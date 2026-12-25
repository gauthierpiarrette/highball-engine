/* A fixed-size Win32 client. F6 requests a clip, F7 releases it, F8 prints state. */
#include <windows.h>
#include <stdio.h>

static void report(HWND window, const char *phase)
{
    RECT client, clip;
    GetClientRect(window, &client);
    GetClipCursor(&clip);
    printf("%s: client %ldx%ld, Win32 clip (%ld,%ld)-(%ld,%ld)\n", phase,
           client.right, client.bottom, clip.left, clip.top, clip.right, clip.bottom);
    fflush(stdout);
}

static void request_clip(HWND window)
{
    POINT origin = {30, 30};
    RECT rect;
    ClientToScreen(window, &origin);
    SetRect(&rect, origin.x, origin.y, origin.x + 65, origin.y + 45);
    if (!ClipCursor(&rect)) printf("ClipCursor failed: %lu\n", GetLastError());
    report(window, "request");
}

static LRESULT CALLBACK window_proc(HWND window, UINT msg, WPARAM wparam, LPARAM lparam)
{
    switch (msg)
    {
    case WM_KEYDOWN:
        switch (wparam)
        {
        case VK_F6: request_clip(window); return 0;
        case VK_F7: ClipCursor(NULL); report(window, "release"); return 0;
        case VK_F8: report(window, "sample"); return 0;
        }
        break;
    case WM_SIZE: report(window, "resize"); return 0;
    case WM_DESTROY: ClipCursor(NULL); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(window, msg, wparam, lparam);
}

int main(void)
{
    const DWORD style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    WNDCLASSW cls = {0};
    RECT rect = {0, 0, 640, 480};
    HWND window;
    MSG msg;

    cls.lpfnWndProc = window_proc;
    cls.lpszClassName = L"SpaceProbe";
    cls.hInstance = GetModuleHandleW(NULL);
    cls.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    cls.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    if (!RegisterClassW(&cls)) return 1;
    AdjustWindowRect(&rect, style, FALSE);
    window = CreateWindowExW(WS_EX_APPWINDOW, cls.lpszClassName, L"Fixed-size Space probe", style,
                             100, 100, rect.right - rect.left, rect.bottom - rect.top,
                             NULL, NULL, cls.hInstance, NULL);
    if (!window) return 1;
    request_clip(window);
    ShowWindow(window, SW_SHOWNORMAL);
    SetForegroundWindow(window);
    while (GetMessageW(&msg, NULL, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
