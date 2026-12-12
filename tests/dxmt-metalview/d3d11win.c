/* D3D11 on DXMT: a window with a swapchain, cleared to magenta and presented; prints what failed.
 * x86_64-w64-mingw32-clang -O2 -o d3d11win.exe d3d11win.c -ld3d11 -ldxgi -ldxguid -luser32
 * d3d11win.exe [seconds] [child]   ("child": the swapchain on a child window) */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <stdio.h>
#include <stdlib.h>
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) { return DefWindowProcA(w, m, a, b); }
int main(int argc, char **argv) {
  int seconds = argc > 1 ? atoi(argv[1]) : 4;
  WNDCLASSA wc = {0}; wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "dxmtprobe"; RegisterClassA(&wc);
  HWND w = CreateWindowExA(WS_EX_TOPMOST, "dxmtprobe", "dxmtprobe", WS_POPUP | WS_VISIBLE, 200, 200, 400, 300, 0, 0, wc.hInstance, 0);
  if (argc > 2) w = CreateWindowExA(0, "dxmtprobe", "child", WS_CHILD | WS_VISIBLE, 20, 20, 200, 150, w, 0, wc.hInstance, 0);
  DXGI_SWAP_CHAIN_DESC sd = {0}; sd.BufferDesc.Width = 400; sd.BufferDesc.Height = 300; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2; sd.OutputWindow = w; sd.Windowed = TRUE;
  sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  ID3D11Device *dev = 0; ID3D11DeviceContext *ctx = 0; IDXGISwapChain *sc = 0;
  HRESULT hr = D3D11CreateDeviceAndSwapChain(0, D3D_DRIVER_TYPE_HARDWARE, 0, 0, 0, 0, D3D11_SDK_VERSION, &sd, &sc, &dev, 0, &ctx);
  printf("create device and swapchain: %08lx\n", hr); fflush(stdout); if (FAILED(hr)) return 1;
  IDXGIDevice *gd = 0; IDXGIAdapter *ad = 0; DXGI_ADAPTER_DESC desc;
  ID3D11Device_QueryInterface(dev, &IID_IDXGIDevice, (void **)&gd); IDXGIDevice_GetAdapter(gd, &ad); IDXGIAdapter_GetDesc(ad, &desc);
  printf("adapter: %ls, d3d11 from %p\n", desc.Description, (void *)GetModuleHandleA("winemetal.dll"));
  ID3D11Texture2D *bb = 0; ID3D11RenderTargetView *rtv = 0;
  IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&bb); ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)bb, 0, &rtv);
  float magenta[4] = {1, 0, 1, 1}; int frames = 0, failed = 0; DWORD end = GetTickCount() + seconds * 1000;
  while (GetTickCount() < end) { MSG m; while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    ID3D11DeviceContext_ClearRenderTargetView(ctx, rtv, magenta); hr = IDXGISwapChain_Present(sc, 1, 0); if (FAILED(hr)) failed++; frames++; }
  printf("presented %d frames, %d failed\n", frames, failed);
  return failed != 0;
}
