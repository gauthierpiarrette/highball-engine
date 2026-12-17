// Unbinding one layer of a sparse array texture must leave the other layers alone. Makes a sparse 2D array
// texture with a full mip chain, binds every layer's mip tail, uploads different data to every level of every
// layer, then unbinds one layer's tail and reads every level of every layer back: the unbound layer is reported
// (whether it reads zero), and every other layer must still read back what was uploaded. Then it binds that tail
// again, refills it and checks it. Usage: sparse_layers [width [height [layers [layer to unbind]]]]
// (default 4 4 4 2)
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define CHK(x) do{VkResult _r=(x); if(_r){printf("  vulkan error %d at line %d\n",_r,__LINE__); exit(1);}}while(0)

static VkDevice dev; static VkQueue queue; static VkCommandBuffer cb; static VkPhysicalDevice pd;
static VkBuffer buf; static unsigned char *map;

struct fmt { VkFormat f; const char *name; uint32_t bw, bh, bytes; };
static const struct fmt fmts[] = {
    { VK_FORMAT_BC1_RGBA_UNORM_BLOCK, "BC1 RGBA", 4, 4, 8 }, { VK_FORMAT_BC4_UNORM_BLOCK, "BC4", 4, 4, 8 },
    { VK_FORMAT_BC5_UNORM_BLOCK, "BC5", 4, 4, 16 },          { VK_FORMAT_BC7_UNORM_BLOCK, "BC7", 4, 4, 16 },
    { VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK, "ETC2", 4, 4, 8 }, { VK_FORMAT_EAC_R11_UNORM_BLOCK, "EAC", 4, 4, 8 },
    { VK_FORMAT_ASTC_4x4_UNORM_BLOCK, "ASTC 4x4", 4, 4, 16 }, { VK_FORMAT_ASTC_8x8_UNORM_BLOCK, "ASTC 8x8", 8, 8, 16 },
    { VK_FORMAT_R8G8B8A8_UNORM, "RGBA8", 1, 1, 4 },
};

static uint32_t mini(uint32_t v, uint32_t l) { v >>= l; return v ? v : 1; }
static VkDeviceSize level_bytes(const struct fmt *f, uint32_t w, uint32_t h) { return (VkDeviceSize)((w + f->bw - 1) / f->bw) * ((h + f->bh - 1) / f->bh) * f->bytes; }
static void fill(unsigned char *p, VkDeviceSize n, uint32_t level, uint32_t layer, uint32_t seed)
{
    uint32_t x = 0x9e3779b9u * (level + 1) + 0x85ebca6bu * (layer + 1) + seed;
    for (VkDeviceSize i = 0; i < n; i++) { x = x * 1664525u + 1013904223u; p[i] = (unsigned char)((x >> 24) | 1); }
}
static void run(void) {
    CHK(vkEndCommandBuffer(cb)); VkSubmitInfo si = { VK_STRUCTURE_TYPE_SUBMIT_INFO }; si.commandBufferCount = 1; si.pCommandBuffers = &cb;
    CHK(vkQueueSubmit(queue, 1, &si, 0)); CHK(vkQueueWaitIdle(queue));
    VkCommandBufferBeginInfo bi = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO }; CHK(vkBeginCommandBuffer(cb, &bi));
}
static void copy(VkImage img, uint32_t level, uint32_t layer, uint32_t w, uint32_t h, int to_image)
{
    VkBufferImageCopy r = { 0 }; r.imageSubresource = (VkImageSubresourceLayers){ VK_IMAGE_ASPECT_COLOR_BIT, level, layer, 1 }; r.imageExtent = (VkExtent3D){ w, h, 1 };
    if (to_image) vkCmdCopyBufferToImage(cb, buf, img, VK_IMAGE_LAYOUT_GENERAL, 1, &r);
    else vkCmdCopyImageToBuffer(cb, img, VK_IMAGE_LAYOUT_GENERAL, buf, 1, &r);
    run();
}
// 0 when the level reads back what fill() made, 1 when it differs, 2 when it reads all zero
static int check(const struct fmt *f, VkImage img, uint32_t W, uint32_t H, uint32_t level, uint32_t layer, uint32_t seed, unsigned char *want)
{
    uint32_t w = mini(W, level), h = mini(H, level); VkDeviceSize n = level_bytes(f, w, h);
    memset(map, 0xEE, n); copy(img, level, layer, w, h, 0); fill(want, n, level, layer, seed);
    if (!memcmp(map, want, n)) return 0;
    for (VkDeviceSize k = 0; k < n; k++) if (map[k]) return 1;
    return 2;
}

static int test(const struct fmt *f, uint32_t W, uint32_t H, uint32_t layers, uint32_t drop)
{
    VkImageCreateInfo ii = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO }; ii.flags = VK_IMAGE_CREATE_SPARSE_BINDING_BIT | VK_IMAGE_CREATE_SPARSE_RESIDENCY_BIT;
    ii.imageType = VK_IMAGE_TYPE_2D; ii.format = f->f; ii.extent = (VkExtent3D){ W, H, 1 }; ii.arrayLayers = layers; ii.samples = 1;
    uint32_t big = W > H ? W : H, levels = 1; while ((big >> levels) > 0) levels++; ii.mipLevels = levels;
    ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    uint32_t pc = 0; vkGetPhysicalDeviceSparseImageFormatProperties(pd, f->f, VK_IMAGE_TYPE_2D, 1, ii.usage, VK_IMAGE_TILING_OPTIMAL, &pc, NULL);
    if (!pc) { printf("%-9s not offered as sparse\n", f->name); return 0; }
    VkImage img; if (vkCreateImage(dev, &ii, 0, &img)) { printf("%-9s image creation failed\n", f->name); return 0; }
    VkMemoryRequirements mr; vkGetImageMemoryRequirements(dev, img, &mr);
    uint32_t rc = 1; VkSparseImageMemoryRequirements sr; vkGetImageSparseMemoryRequirements(dev, img, &rc, &sr);
    if (sr.imageMipTailFirstLod != 0 || (sr.formatProperties.flags & VK_SPARSE_IMAGE_FORMAT_SINGLE_MIPTAIL_BIT)) {
        printf("%-9s %ux%u: mip tail starts at level %u%s; this test needs every level in a per-layer tail\n", f->name, W, H,
               sr.imageMipTailFirstLod, (sr.formatProperties.flags & VK_SPARSE_IMAGE_FORMAT_SINGLE_MIPTAIL_BIT) ? " (single mip tail)" : "");
        vkDestroyImage(dev, img, 0); return 0;
    }
    VkPhysicalDeviceMemoryProperties mp; vkGetPhysicalDeviceMemoryProperties(pd, &mp);
    VkMemoryAllocateInfo mi = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; mi.allocationSize = sr.imageMipTailSize * layers;
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++) if (mr.memoryTypeBits & (1u << i)) { mi.memoryTypeIndex = i; break; }
    VkDeviceMemory mem; CHK(vkAllocateMemory(dev, &mi, 0, &mem));
    unsigned char *want = malloc(1 << 20); int fails = 0;
    // 1. bind every layer's tail and upload every level of every layer
    VkSparseMemoryBind *ob = calloc(layers, sizeof(*ob));
    for (uint32_t a = 0; a < layers; a++)
        ob[a] = (VkSparseMemoryBind){ sr.imageMipTailOffset + a * sr.imageMipTailStride, sr.imageMipTailSize, mem, a * sr.imageMipTailSize, 0 };
    VkSparseImageOpaqueMemoryBindInfo oi = { img, layers, ob }; VkBindSparseInfo bs = { VK_STRUCTURE_TYPE_BIND_SPARSE_INFO }; bs.imageOpaqueBindCount = 1; bs.pImageOpaqueBinds = &oi;
    CHK(vkQueueBindSparse(queue, 1, &bs, 0)); CHK(vkQueueWaitIdle(queue));
    for (uint32_t a = 0; a < layers; a++) for (uint32_t l = 0; l < levels; l++) {
        uint32_t w = mini(W, l), h = mini(H, l); fill(map, level_bytes(f, w, h), l, a, f->f); copy(img, l, a, w, h, 1);
    }
    for (uint32_t a = 0; a < layers; a++) for (uint32_t l = 0; l < levels; l++)
        if (check(f, img, W, H, l, a, f->f, want)) { printf("  FAIL layer %u level %u after binding\n", a, l); fails++; }
    // 2. unbind one layer's tail: the other layers must keep their data
    VkSparseMemoryBind ub = { sr.imageMipTailOffset + drop * sr.imageMipTailStride, sr.imageMipTailSize, VK_NULL_HANDLE, 0, 0 };
    oi.bindCount = 1; oi.pBinds = &ub; CHK(vkQueueBindSparse(queue, 1, &bs, 0)); CHK(vkQueueWaitIdle(queue));
    int dropped_zero = 0;
    for (uint32_t a = 0; a < layers; a++) for (uint32_t l = 0; l < levels; l++) {
        int r = check(f, img, W, H, l, a, f->f, want);
        if (a == drop) dropped_zero += r == 2;
        else if (r) { printf("  FAIL layer %u level %u after unbinding layer %u: %s\n", a, l, drop, r == 2 ? "reads zero" : "wrong data"); fails++; }
    }
    // 3. bind that tail again, refill it, check it
    ub.memory = mem; ub.memoryOffset = drop * sr.imageMipTailSize; CHK(vkQueueBindSparse(queue, 1, &bs, 0)); CHK(vkQueueWaitIdle(queue));
    for (uint32_t l = 0; l < levels; l++) { uint32_t w = mini(W, l), h = mini(H, l); fill(map, level_bytes(f, w, h), l, drop, f->f ^ 0x5a); copy(img, l, drop, w, h, 1); }
    for (uint32_t l = 0; l < levels; l++) if (check(f, img, W, H, l, drop, f->f ^ 0x5a, want)) { printf("  FAIL layer %u level %u after binding it again\n", drop, l); fails++; }
    printf("%-9s %ux%u, %u layers, unbound layer %u: %s; its levels read zero %d of %u\n", f->name, W, H, layers, drop,
           fails ? "FAILED" : "other layers kept their data", dropped_zero, levels);
    free(ob); free(want); vkDestroyImage(dev, img, 0); vkFreeMemory(dev, mem, 0); return fails;
}

int main(int argc, char **argv)
{
    uint32_t W = argc > 1 ? (uint32_t)atoi(argv[1]) : 4, H = argc > 2 ? (uint32_t)atoi(argv[2]) : W;
    uint32_t layers = argc > 3 ? (uint32_t)atoi(argv[3]) : 4, drop = argc > 4 ? (uint32_t)atoi(argv[4]) : 2;
    if (drop >= layers) { printf("layer to unbind must be below the layer count\n"); return 2; }
    VkApplicationInfo ai = { VK_STRUCTURE_TYPE_APPLICATION_INFO }; ai.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ici = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO }; ici.pApplicationInfo = &ai; const char *ext[] = { "VK_KHR_portability_enumeration" };
    ici.enabledExtensionCount = 1; ici.ppEnabledExtensionNames = ext; ici.flags = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    VkInstance inst; CHK(vkCreateInstance(&ici, 0, &inst)); uint32_t n = 1; vkEnumeratePhysicalDevices(inst, &n, &pd);
    VkPhysicalDeviceFeatures have; vkGetPhysicalDeviceFeatures(pd, &have);
    if (!have.sparseBinding || !have.sparseResidencyImage2D) { printf("no sparse support reported\n"); return 2; }
    uint32_t qn = 8; VkQueueFamilyProperties qf[8]; vkGetPhysicalDeviceQueueFamilyProperties(pd, &qn, qf); uint32_t fam = 0;
    for (uint32_t i = 0; i < qn; i++) if (qf[i].queueFlags & VK_QUEUE_SPARSE_BINDING_BIT) { fam = i; break; }
    float q = 1; VkDeviceQueueCreateInfo qi = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO }; qi.queueFamilyIndex = fam; qi.queueCount = 1; qi.pQueuePriorities = &q;
    VkPhysicalDeviceFeatures want = { 0 }; want.sparseBinding = 1; want.sparseResidencyImage2D = 1; want.textureCompressionBC = have.textureCompressionBC;
    want.textureCompressionETC2 = have.textureCompressionETC2; want.textureCompressionASTC_LDR = have.textureCompressionASTC_LDR;
    VkDeviceCreateInfo di = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO }; di.queueCreateInfoCount = 1; di.pQueueCreateInfos = &qi; di.pEnabledFeatures = &want;
    CHK(vkCreateDevice(pd, &di, 0, &dev)); vkGetDeviceQueue(dev, fam, 0, &queue);
    VkPhysicalDeviceMemoryProperties mp; vkGetPhysicalDeviceMemoryProperties(pd, &mp);
    VkBufferCreateInfo bci = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO }; bci.size = 1 << 20; bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    CHK(vkCreateBuffer(dev, &bci, 0, &buf)); VkMemoryRequirements mr; vkGetBufferMemoryRequirements(dev, buf, &mr);
    VkMemoryAllocateInfo mi = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; mi.allocationSize = mr.size;
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++) if ((mr.memoryTypeBits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) { mi.memoryTypeIndex = i; break; }
    VkDeviceMemory bm; CHK(vkAllocateMemory(dev, &mi, 0, &bm)); CHK(vkBindBufferMemory(dev, buf, bm, 0)); CHK(vkMapMemory(dev, bm, 0, VK_WHOLE_SIZE, 0, (void **)&map));
    VkCommandPoolCreateInfo cpi = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO }; cpi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; cpi.queueFamilyIndex = fam; VkCommandPool cp; CHK(vkCreateCommandPool(dev, &cpi, 0, &cp));
    VkCommandBufferAllocateInfo cai = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO }; cai.commandPool = cp; cai.commandBufferCount = 1; CHK(vkAllocateCommandBuffers(dev, &cai, &cb));
    VkCommandBufferBeginInfo bi = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO }; CHK(vkBeginCommandBuffer(cb, &bi));
    int fails = 0;
    for (size_t i = 0; i < sizeof(fmts) / sizeof(fmts[0]); i++) fails += test(&fmts[i], W, H, layers, drop);
    printf("%s (%d failures)\n", fails ? "FAILURES" : "all formats passed", fails);
    return fails ? 1 : 0;
}
