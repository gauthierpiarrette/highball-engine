// Metal-only check of small sparse block-compressed textures, no Vulkan and no KosmicKrisp. Each texture is
// made ordinary, placement sparse (Metal 4, MTL4CommandQueue updateTextureMappings) and with the older sparse
// heap API (MTLHeapTypeSparse + MTLResourceStateCommandEncoder on an MTLCommandQueue). Every level is filled
// with its own bytes by a blit copy and read back the same way. Only textures whose levels are all in the
// mip tail are run, so one mapping covers the whole texture. Every command buffer waits for earlier mapping
// updates (barrier on MTLStageResourceState), and SLEEP_MS adds a wait after mapping to rule out a race.
// Run it with MTL_DEBUG_LAYER=1 as well, so Metal's validation checks every call.
// Build: clang -fobjc-arc -O2 metal_sparse_tail.m -framework Metal -framework Foundation -o metal_sparse_tail
// Usage: [MTL_DEBUG_LAYER=1] [SLEEP_MS=n] [PAGE=16|64|256] metal_sparse_tail [width height]...
#import <Metal/Metal.h>
#import <Foundation/Foundation.h>
#include <unistd.h>

enum { ORDINARY, PLACEMENT, LEGACY };
static const char *kinds[] = { "ordinary", "placement", "legacy" };
static id<MTLDevice> dev; static id<MTL4CommandQueue> queue; static id<MTL4CommandAllocator> cmdalloc;
static id<MTLCommandQueue> oldq; static id<MTLResidencySet> rset; static id<MTLBuffer> stage;
static MTLSparsePageSize page = MTLSparsePageSize64; static int sleep_ms;

static NSUInteger mini(NSUInteger v, NSUInteger l) { v >>= l; return v ? v : 1; }
static NSUInteger bw = 4, bh = 4;   // block size of the format under test
static NSUInteger blocks(NSUInteger px) { return (px + bw - 1) / bw; }
static NSUInteger blocks_h(NSUInteger px) { return (px + bh - 1) / bh; }

static void run4(void (^body)(id<MTL4ComputeCommandEncoder>)) {
    id<MTL4CommandBuffer> cb = [dev newCommandBuffer];
    [cb beginCommandBufferWithAllocator:cmdalloc];
    id<MTL4ComputeCommandEncoder> enc = [cb computeCommandEncoder];
    // Wait for mapping updates and earlier blits made on this queue.
    [enc barrierAfterQueueStages:MTLStageResourceState | MTLStageBlit beforeStages:MTLStageBlit visibilityOptions:MTL4VisibilityOptionDevice];
    body(enc);
    [enc barrierAfterStages:MTLStageBlit beforeQueueStages:MTLStageBlit | MTLStageResourceState visibilityOptions:MTL4VisibilityOptionDevice];
    [enc endEncoding]; [cb endCommandBuffer];
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    MTL4CommitOptions *opt = [MTL4CommitOptions new];
    [opt addFeedbackHandler:^(id<MTL4CommitFeedback> fb) { if (fb.error) NSLog(@"commit error %@", fb.error); dispatch_semaphore_signal(done); }];
    const id<MTL4CommandBuffer> cbs[1] = { cb };
    [queue commit:cbs count:1 options:opt];
    dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
    [cmdalloc reset];
}

static void copy_in(int kind, id<MTLTexture> tex, NSUInteger l, NSUInteger off, NSUInteger lw, NSUInteger lh, NSUInteger bytes) {
    NSUInteger row = blocks(lw) * bytes, n = row * blocks_h(lh);
    if (kind == LEGACY) {
        id<MTLCommandBuffer> cb = [oldq commandBuffer]; id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder];
        [b copyFromBuffer:stage sourceOffset:off sourceBytesPerRow:row sourceBytesPerImage:n sourceSize:MTLSizeMake(lw, lh, 1) toTexture:tex destinationSlice:0 destinationLevel:l destinationOrigin:MTLOriginMake(0, 0, 0)];
        [b endEncoding]; [cb commit]; [cb waitUntilCompleted];
        if (cb.error) NSLog(@"copy in error %@", cb.error);
    } else run4(^(id<MTL4ComputeCommandEncoder> enc) {
        [enc copyFromBuffer:stage sourceOffset:off sourceBytesPerRow:row sourceBytesPerImage:n sourceSize:MTLSizeMake(lw, lh, 1) toTexture:tex destinationSlice:0 destinationLevel:l destinationOrigin:MTLOriginMake(0, 0, 0)];
    });
}

static void copy_out(int kind, id<MTLTexture> tex, NSUInteger l, NSUInteger off, NSUInteger lw, NSUInteger lh, NSUInteger bytes) {
    NSUInteger row = blocks(lw) * bytes, n = row * blocks_h(lh);
    if (kind == LEGACY) {
        id<MTLCommandBuffer> cb = [oldq commandBuffer]; id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder];
        [b copyFromTexture:tex sourceSlice:0 sourceLevel:l sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(lw, lh, 1) toBuffer:stage destinationOffset:off destinationBytesPerRow:row destinationBytesPerImage:n];
        [b endEncoding]; [cb commit]; [cb waitUntilCompleted];
        if (cb.error) NSLog(@"copy out error %@", cb.error);
    } else run4(^(id<MTL4ComputeCommandEncoder> enc) {
        [enc copyFromTexture:tex sourceSlice:0 sourceLevel:l sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(lw, lh, 1) toBuffer:stage destinationOffset:off destinationBytesPerRow:row destinationBytesPerImage:n];
    });
}

static int test(MTLPixelFormat fmt, const char *name, NSUInteger bytes, NSUInteger w, NSUInteger h, int kind, bool fine_first) {
    NSUInteger levels = 1; while ((w >> levels) || (h >> levels)) levels++;
    MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:fmt width:w height:h mipmapped:YES];
    d.mipmapLevelCount = levels; d.usage = MTLTextureUsageShaderRead;
    d.resourceOptions = MTLResourceStorageModePrivate | MTLResourceHazardTrackingModeUntracked;
    id<MTLTexture> tex = nil; id<MTLHeap> heap = nil;
    NSUInteger tile = [dev sparseTileSizeInBytesForSparsePageSize:page];
    if (kind == ORDINARY) tex = [dev newTextureWithDescriptor:d];
    else if (kind == PLACEMENT) {
        d.placementSparsePageSize = page; tex = [dev newTextureWithDescriptor:d];
        MTLHeapDescriptor *hd = [MTLHeapDescriptor new]; hd.type = MTLHeapTypePlacement; hd.size = 4 << 20;
        hd.resourceOptions = MTLResourceStorageModePrivate | MTLResourceHazardTrackingModeUntracked;
        hd.sparsePageSize = MTLSparsePageSize16; hd.maxCompatiblePlacementSparsePageSize = MTLSparsePageSize256;
        heap = [dev newHeapWithDescriptor:hd]; [rset addAllocation:heap];
    } else {
        MTLHeapDescriptor *hd = [MTLHeapDescriptor new]; hd.type = MTLHeapTypeSparse; hd.size = 4 << 20;
        hd.storageMode = MTLStorageModePrivate; hd.sparsePageSize = page;
        heap = [dev newHeapWithDescriptor:hd]; tex = [heap newTextureWithDescriptor:d];
    }
    if (!tex) { printf("%-5s %lux%lu %-9s: could not create the texture\n", name, (unsigned long)w, (unsigned long)h, kinds[kind]); return 0; }
    if (kind != LEGACY) { [rset addAllocation:tex]; [rset commit]; [rset requestResidency]; }
    NSUInteger tail = kind == ORDINARY ? 0 : tex.firstMipmapInTail, tailbytes = kind == ORDINARY ? 0 : tex.tailSizeInBytes;
    NSUInteger tiles = tailbytes ? (tailbytes + tile - 1) / tile : 1;
    if (kind != ORDINARY && tail != 0) { printf("%-5s %lux%lu %-9s: tail starts at level %lu, skipped (this test covers all-tail textures)\n", name, (unsigned long)w, (unsigned long)h, kinds[kind], (unsigned long)tail); return 0; }
    if (kind == PLACEMENT) {
        MTL4UpdateSparseTextureMappingOperation op = { .mode = MTLSparseTextureMappingModeMap, .textureRegion = MTLRegionMake3D(0, 0, 0, tiles, 1, 1), .textureLevel = tail, .textureSlice = 0, .heapOffset = 0 };
        [queue updateTextureMappings:tex heap:heap operations:&op count:1];
    } else if (kind == LEGACY) {
        id<MTLCommandBuffer> cb = [oldq commandBuffer];
        id<MTLResourceStateCommandEncoder> rs = [cb resourceStateCommandEncoder];
        [rs updateTextureMapping:tex mode:MTLSparseTextureMappingModeMap region:MTLRegionMake3D(0, 0, 0, tiles, 1, 1) mipLevel:tail slice:0];
        [rs endEncoding]; [cb commit]; [cb waitUntilCompleted];
        if (cb.error) NSLog(@"mapping error %@", cb.error);
    }
    if (sleep_ms) usleep(sleep_ms * 1000);
    uint8_t *p = stage.contents; const NSUInteger slot = 16384;   // one slot per level in the staging buffer
    for (NSUInteger s = 0; s < levels; s++) {
        NSUInteger l = fine_first ? s : levels - 1 - s, lw = mini(w, l), lh = mini(h, l), n = blocks(lw) * blocks_h(lh) * bytes;
        for (NSUInteger k = 0; k < n; k++) p[l * slot + k] = (uint8_t)(0x11 * (l + 1) + k * 7 + 1);
        copy_in(kind, tex, l, l * slot, lw, lh, bytes);
    }
    int fails = 0; const NSUInteger back = levels * slot; char detail[2048] = ""; size_t dl = 0;
    for (NSUInteger l = 0; l < levels; l++) {
        NSUInteger lw = mini(w, l), lh = mini(h, l), n = blocks(lw) * blocks_h(lh) * bytes;
        memset(p + back, 0xEE, n);
        copy_out(kind, tex, l, back, lw, lh, bytes);
        if (memcmp(p + back, p + l * slot, n)) {
            int zero = 1, other = -1; for (NSUInteger k = 0; k < n; k++) if (p[back + k]) zero = 0;
            for (NSUInteger o = 0; o < levels; o++) if (o != l && !memcmp(p + back, p + o * slot, bytes)) other = (int)o;
            dl += snprintf(detail + dl, sizeof detail - dl, " L%lu=%s", (unsigned long)l, zero ? "zero" : other >= 0 ? [[NSString stringWithFormat:@"L%d's data", other] UTF8String] : "other");
            if (getenv("DUMP")) { dl += snprintf(detail + dl, sizeof detail - dl, " [wrote"); for (NSUInteger k = 0; k < 8 && k < n; k++) dl += snprintf(detail + dl, sizeof detail - dl, " %02x", p[l * slot + k]);
                dl += snprintf(detail + dl, sizeof detail - dl, ", read"); for (NSUInteger k = 0; k < 8 && k < n; k++) dl += snprintf(detail + dl, sizeof detail - dl, " %02x", p[back + k]); dl += snprintf(detail + dl, sizeof detail - dl, "]"); }
            fails++;
        }
    }
    printf("%-5s %lux%lu %-9s %-14s", name, (unsigned long)w, (unsigned long)h, kinds[kind], fine_first ? "fine to coarse" : "coarse to fine");
    if (kind != ORDINARY) printf(" tail %lu B in %lu tile(s) of %lu", (unsigned long)tailbytes, (unsigned long)tiles, (unsigned long)tile);
    printf(": %s%s\n", fails ? "FAILED" : "ok", detail);
    if (kind != LEGACY) { [rset removeAllocation:tex]; if (heap) [rset removeAllocation:heap]; [rset commit]; }
    return fails;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        dev = MTLCreateSystemDefaultDevice(); queue = [dev newMTL4CommandQueue]; cmdalloc = [dev newCommandAllocator]; oldq = [dev newCommandQueue];
        NSError *err = nil; rset = [dev newResidencySetWithDescriptor:[MTLResidencySetDescriptor new] error:&err];
        stage = [dev newBufferWithLength:16 << 20 options:MTLResourceStorageModeShared | MTLResourceHazardTrackingModeUntracked];
        [rset addAllocation:stage]; [rset commit]; [queue addResidencySet:rset];
        const char *e = getenv("SLEEP_MS"); if (e) sleep_ms = atoi(e);
        e = getenv("PAGE"); if (e) page = atoi(e) == 16 ? MTLSparsePageSize16 : atoi(e) == 256 ? MTLSparsePageSize256 : MTLSparsePageSize64;
        printf("%s, macOS %s, validation %s, sleep %d ms, page %s\n", dev.name.UTF8String, [[NSProcessInfo processInfo] operatingSystemVersionString].UTF8String,
               getenv("MTL_DEBUG_LAYER") ? "on" : "off", sleep_ms, page == MTLSparsePageSize16 ? "16K" : page == MTLSparsePageSize256 ? "256K" : "64K");
        NSUInteger def[] = { 2, 2, 4, 4, 4, 2, 2, 4, 4, 8, 8, 4, 8, 8, 16, 4, 16, 16 }, sizes[64], ns = 0;
        if (argc > 2) for (int i = 1; i + 1 < argc && ns < 64; i += 2) { sizes[ns++] = atoi(argv[i]); sizes[ns++] = atoi(argv[i + 1]); }
        else { memcpy(sizes, def, sizeof(def)); ns = sizeof(def) / sizeof(def[0]); }
        struct { MTLPixelFormat f; const char *n; NSUInteger b, w, h; } fmts[] = {
            { MTLPixelFormatBC1_RGBA, "BC1", 8, 4, 4 }, { MTLPixelFormatBC4_RUnorm, "BC4", 8, 4, 4 }, { MTLPixelFormatBC7_RGBAUnorm, "BC7", 16, 4, 4 },
            { MTLPixelFormatETC2_RGB8, "ETC2", 8, 4, 4 }, { MTLPixelFormatEAC_R11Unorm, "EAC", 8, 4, 4 },
            { MTLPixelFormatASTC_4x4_LDR, "ASTC4", 16, 4, 4 }, { MTLPixelFormatASTC_8x8_LDR, "ASTC8", 16, 8, 8 },
            { MTLPixelFormatRGBA8Unorm, "RGBA8", 4, 1, 1 } };
        const int nf = sizeof(fmts) / sizeof(fmts[0]);
        int fails[3] = { 0 }, runs[3] = { 0 };
        for (NSUInteger i = 0; i < ns; i += 2) for (int f = 0; f < nf; f++) for (int kind = 0; kind < 3; kind++) for (int o = 0; o < 2; o++) {
            bw = fmts[f].w; bh = fmts[f].h;
            int r = test(fmts[f].f, fmts[f].n, fmts[f].b, sizes[i], sizes[i + 1], kind, o); fails[kind] += r; runs[kind]++;
        }
        for (int k = 0; k < 3; k++) printf("%s: %d levels read back wrong in %d runs\n", kinds[k], fails[k], runs[k]);
        return fails[PLACEMENT] != 0;
    }
}
