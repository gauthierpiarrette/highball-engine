/* Prints what a Windows program sees for the GPU identity: Vulkan properties, EnumDisplayDevices and the
 * registry GPU keys. Used to measure the baseline on an unpatched engine. */
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
typedef struct { uint32_t sType; const void *pNext; uint32_t flags; const void *pApp; uint32_t lc; const char *const *ln; uint32_t ec; const char *const *en; } ICI;
typedef struct { uint32_t sType; const void *pNext; const char *an; uint32_t av; const char *en; uint32_t ev; uint32_t api; } AI;
typedef int (WINAPI *PFN_CI)(const ICI *, const void *, void **);
typedef int (WINAPI *PFN_EPD)(void *, uint32_t *, void **);
typedef void (WINAPI *PFN_GPDP)(void *, void *);
typedef void *(WINAPI *PFN_GIPA)(void *, const char *);
typedef struct { uint32_t sType; void *pNext; uint8_t props[4096]; } P2;
typedef struct { uint32_t sType; void *pNext; uint32_t driverID; char driverName[256]; char driverInfo[256]; uint8_t conf[4]; } DRVP;
int main(void)
{
    HMODULE vk = LoadLibraryA("vulkan-1.dll");
    PFN_GIPA gipa; PFN_CI ci; PFN_EPD epd; PFN_GPDP gpdp, gpdp2; void *inst = NULL, *pd[8]; uint32_t n = 8, i; int r;
    DISPLAY_DEVICEA dd = { sizeof(dd) };
    if (!vk) { printf("no vulkan-1.dll\n"); return 1; }
    gipa = (PFN_GIPA)GetProcAddress(vk, "vkGetInstanceProcAddr");
    ci = (PFN_CI)gipa(NULL, "vkCreateInstance");
    { AI a = { 0, NULL, "vkid", 1, "vkid", 1, (1u<<22)|(1u<<12) }; ICI c = { 1 }; c.pApp = &a; r = ci(&c, NULL, &inst); printf("vkCreateInstance %d\n", r); if (r) return 1; }
    epd = (PFN_EPD)gipa(inst, "vkEnumeratePhysicalDevices");
    gpdp = (PFN_GPDP)gipa(inst, "vkGetPhysicalDeviceProperties");
    gpdp2 = (PFN_GPDP)gipa(inst, "vkGetPhysicalDeviceProperties2");
    r = epd(inst, &n, pd); printf("vkEnumeratePhysicalDevices %d count %u\n", r, n);
    for (i = 0; i < n; i++)
    {
        static uint8_t p[8192]; uint32_t *u = (uint32_t *)p;
        P2 p2 = { 1000059001 }; DRVP drv = { 1000196000 }; uint32_t *u2 = (uint32_t *)p2.props;
        gpdp(pd[i], p);
        printf("props:  api %#x driverVersion %#x vendorID %#x deviceID %#x type %u name '%s'\n", u[0], u[1], u[2], u[3], u[4], (char *)p + 20);
        p2.pNext = &drv; gpdp2(pd[i], &p2);
        printf("props2: api %#x driverVersion %#x vendorID %#x deviceID %#x name '%s' driverID %u driverName '%s' driverInfo '%s'\n", u2[0], u2[1], u2[2], u2[3], (char *)p2.props + 20, drv.driverID, drv.driverName, drv.driverInfo);
    }
    for (i = 0; EnumDisplayDevicesA(NULL, i, &dd, 0); i++) printf("display %u: '%s' id '%s'\n", i, dd.DeviceString, dd.DeviceID);
    {
        HKEY k; char name[512]; DWORD len, idx;
        if (!RegOpenKeyExA(HKEY_LOCAL_MACHINE, "System\\CurrentControlSet\\Enum\\PCI", 0, KEY_READ, &k))
        { for (idx = 0; len = sizeof(name), !RegEnumKeyExA(k, idx, name, &len, 0, 0, 0, 0); idx++) printf("Enum\\PCI\\%s\n", name); RegCloseKey(k); }
        if (!RegOpenKeyExA(HKEY_LOCAL_MACHINE, "System\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}\\0000", 0, KEY_READ, &k))
        { char v[256]; len = sizeof(v); if (!RegQueryValueExA(k, "DriverVersion", 0, 0, (BYTE *)v, &len)) printf("Class 0000 DriverVersion '%s'\n", v);
          len = sizeof(v); if (!RegQueryValueExA(k, "ProviderName", 0, 0, (BYTE *)v, &len)) printf("Class 0000 ProviderName '%s'\n", v); RegCloseKey(k); }
    }
    return 0;
}
