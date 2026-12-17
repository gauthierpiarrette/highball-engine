# Sparse texture tests for KosmicKrisp

Three native Vulkan programs that exercise sparse residency textures the way a D3D12 game that streams
textures does. They need the Vulkan headers and loader, and `VK_DRIVER_FILES` pointing at an ICD file for the
driver build under test.

```sh
cc -O2 sparse.c -o sparse -lvulkan
cc -O2 sparse_sample.c -o sparse_sample -lvulkan
cc -O2 sparse_layers.c -o sparse_layers -lvulkan
```

`samp_spv.h` is `samp.comp` compiled (`glslangValidator -V samp.comp -o samp.spv; xxd -i samp.spv > samp_spv.h`).

- `sparse [width [height]]` (default 2048) binds a mip chain, mip tail first and then each level tile by tile,
  in both orders, and reads every level back by copy after each step. Then it unbinds levels finest first, and
  last the mip tail, which it binds again and refills. How many unbound levels read zero is reported, not judged.
  Formats: BC1 (RGB, RGBA, sRGB), BC3, BC4, BC5, BC6H, BC7 (and sRGB), RGBA8, R8, RGBA16F.
- `sparse_sample [size [sampler LOD bias]]` samples in a compute shader (`textureLod`, `texelFetch`, level
  count) through views that start at mips 0 to 6, fully bound and in streaming order, for RGBA8, BC1, BC1 sRGB
  and BC4.
- `sparse_layers [width [height [layers [layer]]]]` (default 4 4 4 2) binds the mip tail of every layer of a sparse
  2D array, uploads different data to every level of every layer, unbinds one layer's tail, and checks that every
  other layer still reads back. Then it binds that tail again and refills it. Formats: BC1, BC4, BC5, BC7, ETC2,
  EAC, ASTC 4x4, ASTC 8x8, RGBA8. Only sizes whose levels are all in the mip tail are run.

Each prints one line per case and ends with a pass or failure count.

## What they found (base M5, macOS 27.3, builds 26C5035r and 26C60)

Without highball patch `0008` (`HB_KK_SPARSE_ONE_BLOCK=0`), a sparse texture in a compressed format whose base level
is a single block and that has more than one level fails: `sparse 4 4` and `sparse 4 2` report 72 failures and
`sparse 2 2` 36, in every run, and `sparse_sample 4` 159 wrong samples. The levels written read back wrong or zero.
`sparse_layers 4 4 4 2` fails for BC, ETC2, EAC and ASTC alike (128), and `sparse_layers 8 8 2 1` for ASTC 8x8 (one
8x8 block). Two blocks or more pass: 4x8, 4x16, 4x32, 8x4, 16x4, 8x8 and up to 4096, and uncompressed 4x4. With
`0008` every size passes, and in `sparse_layers` the unbound layer reads zero while the others keep their data.
Three runs of each `sparse` size gave the same counts. Not run on other chips or macOS versions.

Unbinding: with `0008` a one-block texture reads zero at every level once its tail is unbound. Real placement sparse
textures do so only in part, with or without the patch: an 8x8 BC texture 2 of 4 tail levels, a 256 or larger BC
texture 6 of 8 or 7 of 9, RGBA8, R8 and RGBA16F none. That is not looked into.

## Metal only

`metal_sparse_tail.m` fills and reads back every level of small textures with Metal alone, no Vulkan and no
KosmicKrisp: as an ordinary texture, as a placement sparse texture (Metal 4) and through the older sparse heap API
(`MTLHeapTypeSparse` with `MTLResourceStateCommandEncoder`). Every command buffer waits for earlier mapping updates
(`MTLStageResourceState`). Formats: BC1, BC4, BC7, ETC2, EAC, ASTC 4x4, ASTC 8x8 and RGBA8.

```sh
clang -fobjc-arc -O2 metal_sparse_tail.m -framework Metal -framework Foundation -o metal_sparse_tail
MTL_DEBUG_LAYER=1 ./metal_sparse_tail
```

On the same machine the ordinary textures always read back. Both sparse kinds fail for every compressed format
exactly when the base level is a single block and there is more than one level (2x2, 4x2, 2x4, 4x4; for ASTC 8x8
also 4x8, 8x4 and 8x8), in every run, in both write orders, with Metal's validation on and silent, with a wait after
mapping, and at 16, 64 and 256 KiB pages. One level only, two blocks or more, and RGBA8 pass. So the fault is below the
driver. An earlier version of this test had no barrier after the mapping update, which made 4x8, 4x16 and 16x4 fail
in some runs; with the barrier they always pass.
