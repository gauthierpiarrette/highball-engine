/* vkfeat.c: prints what a Windows Vulkan program sees of the checks DOOM Eternal makes (highball#666): for each
 * physical device its identity, the geometryShader, depthBounds, wideLines and shaderCullDistance features from
 * vkGetPhysicalDeviceFeatures and vkGetPhysicalDeviceFeatures2, the subgroup properties from
 * vkGetPhysicalDeviceProperties2 (VkPhysicalDeviceSubgroupProperties, and VkPhysicalDeviceVulkan11Properties when
 * the device is Vulkan 1.2 or newer), the subgroup size range when VK_EXT_subgroup_size_control is listed, and
 * then the VkResult of vkCreateDevice with no features, with the four features (through pEnabledFeatures and
 * through VkPhysicalDeviceFeatures2), and with each of them alone.
 * Build: x86_64-w64-mingw32-gcc -O1 -I<Vulkan-Headers>/include vkfeat.c -o vkfeat.exe (headers v1.4.357, the tag
 * MoltenVK 1.4.2 pins; no Vulkan SDK, vulkan-1.dll is loaded at run time). */
#define VK_NO_PROTOTYPES
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <vulkan/vulkan_core.h>

static PFN_vkGetInstanceProcAddr gipa;
static VkInstance inst;

#define LOAD(name) PFN_##name p_##name = (PFN_##name)gipa(inst, #name)

static const char *result_name(VkResult r)
{
    switch (r)
    {
    case VK_SUCCESS: return "VK_SUCCESS";
    case VK_ERROR_OUT_OF_HOST_MEMORY: return "VK_ERROR_OUT_OF_HOST_MEMORY";
    case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
    case VK_ERROR_INITIALIZATION_FAILED: return "VK_ERROR_INITIALIZATION_FAILED";
    case VK_ERROR_DEVICE_LOST: return "VK_ERROR_DEVICE_LOST";
    case VK_ERROR_EXTENSION_NOT_PRESENT: return "VK_ERROR_EXTENSION_NOT_PRESENT";
    case VK_ERROR_FEATURE_NOT_PRESENT: return "VK_ERROR_FEATURE_NOT_PRESENT";
    case VK_ERROR_TOO_MANY_OBJECTS: return "VK_ERROR_TOO_MANY_OBJECTS";
    default: return "other";
    }
}

static const char *stage_names(VkShaderStageFlags f, char *buf, size_t len)
{
    static const struct { VkShaderStageFlags bit; const char *name; } names[] = {
        { VK_SHADER_STAGE_VERTEX_BIT, "vertex" },
        { VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT, "tess-control" },
        { VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT, "tess-eval" },
        { VK_SHADER_STAGE_GEOMETRY_BIT, "geometry" },
        { VK_SHADER_STAGE_FRAGMENT_BIT, "fragment" },
        { VK_SHADER_STAGE_COMPUTE_BIT, "compute" },
    };
    size_t i;
    buf[0] = 0;
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (f & names[i].bit) { if (buf[0]) strncat(buf, " ", len - strlen(buf) - 1); strncat(buf, names[i].name, len - strlen(buf) - 1); }
    if (f & ~0x3fu) strncat(buf, " +other", len - strlen(buf) - 1);
    return buf;
}

static const char *op_names(VkSubgroupFeatureFlags f, char *buf, size_t len)
{
    static const struct { VkSubgroupFeatureFlags bit; const char *name; } names[] = {
        { VK_SUBGROUP_FEATURE_BASIC_BIT, "basic" },
        { VK_SUBGROUP_FEATURE_VOTE_BIT, "vote" },
        { VK_SUBGROUP_FEATURE_ARITHMETIC_BIT, "arithmetic" },
        { VK_SUBGROUP_FEATURE_BALLOT_BIT, "ballot" },
        { VK_SUBGROUP_FEATURE_SHUFFLE_BIT, "shuffle" },
        { VK_SUBGROUP_FEATURE_SHUFFLE_RELATIVE_BIT, "shuffle-relative" },
        { VK_SUBGROUP_FEATURE_CLUSTERED_BIT, "clustered" },
        { VK_SUBGROUP_FEATURE_QUAD_BIT, "quad" },
        { VK_SUBGROUP_FEATURE_ROTATE_BIT, "rotate" },
        { VK_SUBGROUP_FEATURE_ROTATE_CLUSTERED_BIT, "rotate-clustered" },
    };
    size_t i;
    buf[0] = 0;
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (f & names[i].bit) { if (buf[0]) strncat(buf, " ", len - strlen(buf) - 1); strncat(buf, names[i].name, len - strlen(buf) - 1); }
    return buf;
}

static void print_four(const char *from, const VkPhysicalDeviceFeatures *f)
{
    printf("  %-26s geometryShader %u depthBounds %u wideLines %u shaderCullDistance %u\n", from,
           f->geometryShader, f->depthBounds, f->wideLines, f->shaderCullDistance);
}

/* which: 0 none, 1 all four through pEnabledFeatures, 2 all four through VkPhysicalDeviceFeatures2,
 * 3 to 6 one feature alone through pEnabledFeatures. */
static void try_device(VkPhysicalDevice pd, int which)
{
    static const char *labels[] = { "no features", "all four (pEnabledFeatures)", "all four (VkPhysicalDeviceFeatures2)",
                                    "geometryShader alone", "depthBounds alone", "wideLines alone", "shaderCullDistance alone" };
    LOAD(vkCreateDevice);
    LOAD(vkDestroyDevice);
    float prio = 1.0f;
    VkDeviceQueueCreateInfo q = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
    VkPhysicalDeviceFeatures feats;
    VkPhysicalDeviceFeatures2 feats2 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    VkDeviceCreateInfo dci = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
    VkDevice dev = VK_NULL_HANDLE;
    VkResult r;

    memset(&feats, 0, sizeof(feats));
    q.queueFamilyIndex = 0;
    q.queueCount = 1;
    q.pQueuePriorities = &prio;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &q;
    if (which == 1 || which == 2) feats.geometryShader = feats.depthBounds = feats.wideLines = feats.shaderCullDistance = VK_TRUE;
    if (which == 3) feats.geometryShader = VK_TRUE;
    if (which == 4) feats.depthBounds = VK_TRUE;
    if (which == 5) feats.wideLines = VK_TRUE;
    if (which == 6) feats.shaderCullDistance = VK_TRUE;
    if (which == 2) { feats2.features = feats; dci.pNext = &feats2; }
    else if (which != 0) dci.pEnabledFeatures = &feats;
    r = p_vkCreateDevice(pd, &dci, NULL, &dev);
    printf("  vkCreateDevice %-38s %d %s\n", labels[which], r, result_name(r));
    if (r == VK_SUCCESS && dev) p_vkDestroyDevice(dev, NULL);
}

int main(void)
{
    HMODULE vk;
    PFN_vkCreateInstance p_vkCreateInstance;
    VkApplicationInfo app = { VK_STRUCTURE_TYPE_APPLICATION_INFO };
    VkInstanceCreateInfo ici = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    VkPhysicalDevice pds[8];
    uint32_t n = 8, i, j;
    VkResult r;
    char b1[256], b2[256];

    setvbuf(stdout, NULL, _IONBF, 0);
    vk = LoadLibraryA("vulkan-1.dll");
    if (!vk) { printf("no vulkan-1.dll (error %lu)\n", GetLastError()); return 1; }
    gipa = (PFN_vkGetInstanceProcAddr)(void *)GetProcAddress(vk, "vkGetInstanceProcAddr");
    if (!gipa) { printf("no vkGetInstanceProcAddr\n"); return 1; }
    p_vkCreateInstance = (PFN_vkCreateInstance)gipa(NULL, "vkCreateInstance");
    app.pApplicationName = "vkfeat";
    app.pEngineName = "vkfeat";
    app.apiVersion = VK_API_VERSION_1_2;
    ici.pApplicationInfo = &app;
    r = p_vkCreateInstance(&ici, NULL, &inst);
    printf("vkCreateInstance (apiVersion 1.2) %d %s\n", r, result_name(r));
    if (r != VK_SUCCESS) return 1;
    {
        LOAD(vkEnumeratePhysicalDevices);
        r = p_vkEnumeratePhysicalDevices(inst, &n, pds);
        printf("vkEnumeratePhysicalDevices %d, %u device(s)\n", r, n);
    }
    for (i = 0; i < n; i++)
    {
        LOAD(vkGetPhysicalDeviceProperties);
        LOAD(vkGetPhysicalDeviceProperties2);
        LOAD(vkGetPhysicalDeviceFeatures);
        LOAD(vkGetPhysicalDeviceFeatures2);
        LOAD(vkEnumerateDeviceExtensionProperties);
        VkPhysicalDeviceProperties props;
        VkPhysicalDeviceFeatures feats;
        VkPhysicalDeviceFeatures2 feats2 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
        VkPhysicalDeviceProperties2 props2 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 };
        VkPhysicalDeviceSubgroupProperties sg = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES };
        VkPhysicalDeviceVulkan11Properties p11 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_PROPERTIES };
        VkPhysicalDeviceDriverProperties drv = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES };
        VkPhysicalDeviceSubgroupSizeControlPropertiesEXT sgsc = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_PROPERTIES_EXT };
        VkExtensionProperties exts[512];
        uint32_t next = 512;
        int has_sgsc = 0, has_drv = 0, is12;

        p_vkGetPhysicalDeviceProperties(pds[i], &props);
        printf("device %u: vendorID %#x deviceID %#x deviceName '%s' type %d apiVersion %u.%u.%u driverVersion %#x\n", i,
               props.vendorID, props.deviceID, props.deviceName, props.deviceType, VK_API_VERSION_MAJOR(props.apiVersion),
               VK_API_VERSION_MINOR(props.apiVersion), VK_API_VERSION_PATCH(props.apiVersion), props.driverVersion);
        printf("  limits: lineWidthRange %g..%g lineWidthGranularity %g maxCullDistances %u maxClipDistances %u maxGeometryOutputVertices %u\n",
               props.limits.lineWidthRange[0], props.limits.lineWidthRange[1], props.limits.lineWidthGranularity,
               props.limits.maxCullDistances, props.limits.maxClipDistances, props.limits.maxGeometryOutputVertices);
        r = p_vkEnumerateDeviceExtensionProperties(pds[i], NULL, &next, exts);
        for (j = 0; j < next; j++)
        {
            if (!strcmp(exts[j].extensionName, "VK_EXT_subgroup_size_control")) has_sgsc = 1;
            if (!strcmp(exts[j].extensionName, "VK_KHR_driver_properties")) has_drv = 1;
        }
        is12 = VK_API_VERSION_MINOR(props.apiVersion) >= 2 || VK_API_VERSION_MAJOR(props.apiVersion) > 1;
        printf("  extensions %u (%d), VK_EXT_subgroup_size_control %s\n", next, r, has_sgsc ? "listed" : "not listed");

        p_vkGetPhysicalDeviceFeatures(pds[i], &feats);
        print_four("vkGetPhysicalDeviceFeatures", &feats);
        p_vkGetPhysicalDeviceFeatures2(pds[i], &feats2);
        print_four("vkGetPhysicalDeviceFeatures2", &feats2.features);

        props2.pNext = &sg;
        if (is12) { sg.pNext = &p11; p11.pNext = (has_drv || is12) ? (void *)&drv : NULL; drv.pNext = has_sgsc ? (void *)&sgsc : NULL; }
        else sg.pNext = has_sgsc ? (void *)&sgsc : NULL;
        p_vkGetPhysicalDeviceProperties2(pds[i], &props2);
        printf("  VkPhysicalDeviceSubgroupProperties: subgroupSize %u supportedStages %#x (%s) supportedOperations %#x (%s) quadOperationsInAllStages %u\n",
               sg.subgroupSize, sg.supportedStages, stage_names(sg.supportedStages, b1, sizeof(b1)),
               sg.supportedOperations, op_names(sg.supportedOperations, b2, sizeof(b2)), sg.quadOperationsInAllStages);
        if (is12)
        {
            printf("  VkPhysicalDeviceVulkan11Properties: subgroupSize %u subgroupSupportedStages %#x (%s) subgroupSupportedOperations %#x\n",
                   p11.subgroupSize, p11.subgroupSupportedStages, stage_names(p11.subgroupSupportedStages, b1, sizeof(b1)),
                   p11.subgroupSupportedOperations);
            printf("  driver: id %d name '%s' info '%s'\n", drv.driverID, drv.driverName, drv.driverInfo);
        }
        else printf("  VkPhysicalDeviceVulkan11Properties: not queried, device is below Vulkan 1.2\n");
        if (has_sgsc)
            printf("  subgroup size control: minSubgroupSize %u maxSubgroupSize %u maxComputeWorkgroupSubgroups %u requiredSubgroupSizeStages %#x\n",
                   sgsc.minSubgroupSize, sgsc.maxSubgroupSize, sgsc.maxComputeWorkgroupSubgroups, sgsc.requiredSubgroupSizeStages);

        for (j = 0; j <= 6; j++) try_device(pds[i], (int)j);
    }
    {
        LOAD(vkDestroyInstance);
        p_vkDestroyInstance(inst, NULL);
    }
    return 0;
}
