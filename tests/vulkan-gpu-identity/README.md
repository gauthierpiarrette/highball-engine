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

`vkfeat.c`: what DOOM Eternal is reported to check after the vendor (highball#666). It prints the geometryShader,
depthBounds, wideLines and shaderCullDistance features through `vkGetPhysicalDeviceFeatures` and
`vkGetPhysicalDeviceFeatures2`, the subgroup properties (`subgroupSupportedStages` among them), the subgroup size
range, and the result of `vkCreateDevice` with those features, all four and each alone.

On x64-crossover26.3-r35 (M1 Pro, macOS 27.0, 2026-12-25) the four features read 0, `supportedStages` is 0x32
(tessellation control, fragment, compute), and `vkCreateDevice` with any of them fails with
`VK_ERROR_FEATURE_NOT_PRESENT`. With the app's MoltenVK patch `idtech-features` (highball#985, built by its CI) in a
copy of r35 the output is the same when `HB_MVK_IDTECH_FEATURES` is unset, and with `HB_MVK_IDTECH_FEATURES=1` the
four features read 1, `supportedStages` is 0x3f (vertex and geometry and tessellation evaluation added),
`lineWidthRange` is 1 to 8, and `vkCreateDevice` succeeds with all four.

```sh
x86_64-w64-mingw32-gcc -O1 -I<Vulkan-Headers>/include vkfeat.c -o vkfeat.exe
WINEPREFIX=/tmp/vkid wine vkfeat.exe
HB_MVK_IDTECH_FEATURES=1 HB_VK_VENDOR_ID=0x1002 WINEPREFIX=/tmp/vkid wine vkfeat.exe
```
