# GPU identity through Vulkan

`vkid.c`: the test for `patches/0058`. It prints what a Windows program sees for the GPU: the Vulkan vendor ID,
device ID, driver version and driver properties through `vkGetPhysicalDeviceProperties` and
`vkGetPhysicalDeviceProperties2`, then `EnumDisplayDevices` and the registry's display keys.

On x64-crossover26.3-r35 (M1 Pro, macOS 27.0, 2026-12-25) Vulkan reports vendor 0x106b, device 0x1b000207, driver
version 0x28a2 and driverID 14 ("MoltenVK", "1.4.2") through both calls. With `0058` and `HB_VK_VENDOR_ID=0x1002`
both calls should report 0x1002 and everything else should stay as it was.

```sh
x86_64-w64-mingw32-gcc -O2 -o vkid.exe vkid.c
WINEPREFIX=/tmp/vkid wine vkid.exe
HB_VK_VENDOR_ID=0x1002 WINEPREFIX=/tmp/vkid wine vkid.exe
```
