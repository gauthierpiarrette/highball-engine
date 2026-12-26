/* A thread that presents a D3D11 swapchain through D3DMetal (whose ARM64EC code calls Metal directly) is suspended,
 * its context read and resumed by another thread, about 700 times a second, as a hang watchdog does.
 * Before patches-arm64 0069 the run ends in "page fault on execute access" at a dyld shared cache address.
 * With "set" the context is also written back unchanged, which must not cost the thread any register.
 *
 * x86_64-w64-mingw32-clang -O2 -o suspend-in-host-code.exe suspend-in-host-code.c -ld3d11 -ldxgi -luser32 -luuid
 * wine suspend-in-host-code.exe [seconds] [set]   (D3DMetal installed with renderers-arm64/d3dmetal-gptk) */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <d3d11.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static volatile LONG frames, stop;
static HWND hwnd;
static LRESULT CALLBACK wp(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcW(h, m, w, l); }
static DWORD WINAPI render(void *arg) {
  DXGI_SWAP_CHAIN_DESC d = {0};
  d.BufferDesc.Width = 640; d.BufferDesc.Height = 400; d.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2;
  d.OutputWindow = hwnd; d.Windowed = TRUE; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  IDXGISwapChain *sc; ID3D11Device *dev; ID3D11DeviceContext *ctx;
  HRESULT hr = D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &d, &sc, &dev, NULL, &ctx);
  if (FAILED(hr)) { printf("create failed %08lx\n", hr); fflush(stdout); stop = 1; return 1; }
  ID3D11Texture2D *bb; IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&bb);
  ID3D11RenderTargetView *rtv; ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)bb, NULL, &rtv);
  while (!stop) {
    float c[4] = {(frames % 60) / 60.0f, 0.3f, 0.6f, 1.0f};
    ID3D11DeviceContext_ClearRenderTargetView(ctx, rtv, c);
    IDXGISwapChain_Present(sc, 0, 0);
    InterlockedIncrement(&frames);
  }
  return 0;
}
int main(int argc, char **argv) {
  int seconds = argc > 1 ? atoi(argv[1]) : 8, set = argc > 2 && !strcmp(argv[2], "set");
  WNDCLASSW wc = {0}; wc.lpfnWndProc = wp; wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"s";
  RegisterClassW(&wc);
  hwnd = CreateWindowW(L"s", L"suspend test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 640, 400, NULL, NULL, wc.hInstance, NULL);
  HANDLE t = CreateThread(NULL, 0, render, NULL, 0, NULL);
  DWORD end = GetTickCount() + seconds * 1000; long susp = 0, outside = 0, sets = 0;
  while (GetTickCount() < end && !stop) {
    MSG m; while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
    if (SuspendThread(t) != (DWORD)-1) {
      CONTEXT c; c.ContextFlags = CONTEXT_FULL;
      BOOL got = GetThreadContext(t, &c);
      if (got && set && SetThreadContext(t, &c)) sets++;
      ResumeThread(t); susp++;
      /* Only now: the lookup takes the loader lock, which the suspended thread may hold. */
      if (got) {
        HMODULE mod = NULL;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)c.Rip, &mod)) outside++;
      }
    }
    Sleep(1);
  }
  stop = 1; WaitForSingleObject(t, 5000);
  printf("frames %ld, suspensions %ld, of them with rip outside any module %ld, contexts set %ld\n", frames, susp, outside, sets);
  return 0;
}
