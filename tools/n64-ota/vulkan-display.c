/* Standalone N64 only: SDL dummy for input/events, PanVK direct KMS display
 * for video. Stock SDL2 KMSDRM exposes GLES, not SDL's Vulkan surface API. */
#define _GNU_SOURCE
#define VK_NO_PROTOTYPES
#include <SDL.h>
#include <SDL_vulkan.h>
#include <vulkan/vulkan.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void *loader;
static PFN_vkGetInstanceProcAddr gpa;
static int display_fd = -1;
static VkInstance display_instance;
static VkPhysicalDevice display_gpu;
static VkDisplayKHR display_handle;
static uint32_t display_connector;

int SDL_Vulkan_LoadLibrary(const char *path)
{
    if (!loader) loader = dlopen(path ? path : "libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    if (loader) gpa = (PFN_vkGetInstanceProcAddr)dlsym(loader, "vkGetInstanceProcAddr");
    return gpa ? 0 : SDL_SetError("Could not load the Vulkan loader");
}
void *SDL_Vulkan_GetVkGetInstanceProcAddr(void) { return (void *)gpa; }
void SDL_Vulkan_UnloadLibrary(void)
{
    if (display_fd >= 0) close(display_fd);
    display_fd = -1;
    display_instance = VK_NULL_HANDLE;
    display_gpu = VK_NULL_HANDLE;
    display_handle = VK_NULL_HANDLE;
    display_connector = 0;
    /* Keep the loader for the process lifetime: Granite caches functions. */
}
SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, Uint32 flags)
{
    SDL_Window *(*create)(const char *, int, int, int, int, Uint32) = dlsym(RTLD_NEXT, "SDL_CreateWindow");
    return create ? create(title, x, y, w, h, flags & ~SDL_WINDOW_VULKAN) : NULL;
}
SDL_bool SDL_Vulkan_GetInstanceExtensions(SDL_Window *w, unsigned *count, const char **names)
{
    (void)w;
    static const char *ext[] = { VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_DISPLAY_EXTENSION_NAME,
        VK_EXT_DIRECT_MODE_DISPLAY_EXTENSION_NAME, VK_EXT_ACQUIRE_DRM_DISPLAY_EXTENSION_NAME };
    const unsigned n = sizeof(ext) / sizeof(ext[0]);
    if (!count || (names && *count < n)) return SDL_FALSE;
    if (names) memcpy(names, ext, sizeof(ext));
    *count = n;
    return SDL_TRUE;
}
static int find_connector(uint32_t *id)
{
    const char *top = getenv("SDL_KMSDRM_FIRST");
    if (!top || !*top) top = "DSI-2";
    glob_t cards = {0};
    if (glob("/dev/dri/card[0-9]*", 0, NULL, &cards)) return -1;
    int selected = -1;
    for (size_t i = 0; i < cards.gl_pathc && selected < 0; ++i)
    {
        int fd = open(cards.gl_pathv[i], O_RDWR | O_CLOEXEC);
        if (fd < 0) continue;
        drmModeRes *res = drmModeGetResources(fd);
        if (res) {
            for (int j = 0; j < res->count_connectors; ++j) {
                drmModeConnector *c = drmModeGetConnector(fd, res->connectors[j]);
                if (!c) continue;
                char name[32];
                snprintf(name, sizeof(name), "DSI-%u", c->connector_type_id);
                if (c->connector_type == DRM_MODE_CONNECTOR_DSI && c->connection == DRM_MODE_CONNECTED &&
                    c->count_modes && !strcmp(top, name)) {
                    selected = fd;
                    *id = c->connector_id;
                }
                drmModeFreeConnector(c);
                if (selected >= 0) break;
            }
            drmModeFreeResources(res);
        }
        if (selected < 0) close(fd);
    }
    globfree(&cards);
    return selected;
}
#define GET(fn) PFN_##fn fn = (PFN_##fn)gpa(instance, #fn)
#define FAIL(s) do { fprintf(stderr, "N64 Vulkan: %s\n", s); SDL_SetError("N64 Vulkan: %s", s); goto done; } while (0)
SDL_bool SDL_Vulkan_CreateSurface(SDL_Window *w, VkInstance instance, VkSurfaceKHR *out)
{
    (void)w;
    if (!gpa || !out) return SDL_FALSE;
    *out = VK_NULL_HANDLE;
    GET(vkEnumeratePhysicalDevices);
    GET(vkGetPhysicalDeviceProperties);
    GET(vkGetDrmDisplayEXT);
    GET(vkAcquireDrmDisplayEXT);
    GET(vkReleaseDisplayEXT);
    GET(vkGetDisplayModePropertiesKHR);
    GET(vkGetPhysicalDeviceDisplayPlanePropertiesKHR);
    GET(vkGetDisplayPlaneSupportedDisplaysKHR);
    GET(vkGetDisplayPlaneCapabilitiesKHR);
    GET(vkCreateDisplayPlaneSurfaceKHR);
    uint32_t connector = 0, count = 0, modes = 0, planes = 0;
    VkPhysicalDevice *devices = NULL, gpu = VK_NULL_HANDLE;
    VkDisplayModePropertiesKHR *mode = NULL;
    VkDisplayPlanePropertiesKHR *plane = NULL;
    VkDisplayKHR display = VK_NULL_HANDLE;
    SDL_bool ok = SDL_FALSE, acquired = SDL_FALSE;
    int fd = -1;
    if (!vkEnumeratePhysicalDevices || !vkGetPhysicalDeviceProperties || !vkGetDrmDisplayEXT ||
        !vkAcquireDrmDisplayEXT || !vkReleaseDisplayEXT || !vkGetDisplayModePropertiesKHR ||
        !vkGetPhysicalDeviceDisplayPlanePropertiesKHR || !vkGetDisplayPlaneSupportedDisplaysKHR ||
        !vkGetDisplayPlaneCapabilitiesKHR || !vkCreateDisplayPlaneSurfaceKHR)
        FAIL("driver lacks Vulkan direct-display extensions");
    if (vkEnumeratePhysicalDevices(instance, &count, NULL) != VK_SUCCESS || !count ||
        !(devices = calloc(count, sizeof(*devices))) || vkEnumeratePhysicalDevices(instance, &count, devices) != VK_SUCCESS)
        FAIL("no Vulkan device");
    for (uint32_t i = 0; i < count; ++i) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(devices[i], &p);
        if (p.vendorID == 0x13b5 && p.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU) { gpu = devices[i]; break; }
    }
    if (!gpu) FAIL("Mali Vulkan device not found");
    if (display_fd >= 0) {
        // Granite asks twice: a temporary probe, then the swapchain surface.
        // Keep the same DRM master and acquisition across both surface calls.
        if (display_instance != instance || display_gpu != gpu)
            FAIL("Vulkan surface request changed its instance or GPU");
        connector = display_connector;
        display = display_handle;
    } else {
        fd = find_connector(&connector);
        if (fd < 0) FAIL("top DSI panel not found");
        VkResult res = vkGetDrmDisplayEXT(gpu, fd, connector, &display);
        if (res != VK_SUCCESS || !display) {
            fprintf(stderr, "N64 Vulkan: vkGetDrmDisplayEXT result %d\n", res);
            FAIL("driver did not expose the top panel");
        }
        res = vkAcquireDrmDisplayEXT(gpu, fd, display);
        if (res != VK_SUCCESS) {
            fprintf(stderr, "N64 Vulkan: vkAcquireDrmDisplayEXT result %d\n", res);
            FAIL("could not acquire the top panel from KMS");
        }
        acquired = SDL_TRUE;
    }
    if (vkGetDisplayModePropertiesKHR(gpu, display, &modes, NULL) != VK_SUCCESS || !modes ||
        !(mode = calloc(modes, sizeof(*mode))) || vkGetDisplayModePropertiesKHR(gpu, display, &modes, mode) != VK_SUCCESS)
        FAIL("could not enumerate panel modes");
    if (vkGetPhysicalDeviceDisplayPlanePropertiesKHR(gpu, &planes, NULL) != VK_SUCCESS || !planes ||
        !(plane = calloc(planes, sizeof(*plane))) || vkGetPhysicalDeviceDisplayPlanePropertiesKHR(gpu, &planes, plane) != VK_SUCCESS)
        FAIL("no KMS planes for Vulkan");
    for (uint32_t j = 0; j < planes; ++j) {
        uint32_t n = 0;
        if ((plane[j].currentDisplay && plane[j].currentDisplay != display) ||
            vkGetDisplayPlaneSupportedDisplaysKHR(gpu, j, &n, NULL) != VK_SUCCESS || n == 0)
            continue;
        VkDisplayKHR *supported = calloc(n, sizeof(*supported));
        if (!supported) continue;
        int match = 0;
        if (vkGetDisplayPlaneSupportedDisplaysKHR(gpu, j, &n, supported) == VK_SUCCESS)
            for (uint32_t i = 0; i < n; ++i) if (supported[i] == display) match = 1;
        free(supported);
        if (!match) continue;
        for (uint32_t i = 0; i < modes; ++i) {
            VkDisplayModeParametersKHR p = mode[i].parameters;
            if (p.visibleRegion.width != 640 || p.visibleRegion.height != 480) continue;
            VkDisplayPlaneCapabilitiesKHR cap;
            if (vkGetDisplayPlaneCapabilitiesKHR(gpu, mode[i].displayMode, j, &cap) != VK_SUCCESS ||
                !(cap.supportedAlpha & VK_DISPLAY_PLANE_ALPHA_OPAQUE_BIT_KHR)) continue;
            VkDisplaySurfaceCreateInfoKHR ci = {
                .sType = VK_STRUCTURE_TYPE_DISPLAY_SURFACE_CREATE_INFO_KHR, .displayMode = mode[i].displayMode,
                .planeIndex = j, .planeStackIndex = plane[j].currentStackIndex,
                .transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR, .globalAlpha = 1.0f,
                .alphaMode = VK_DISPLAY_PLANE_ALPHA_OPAQUE_BIT_KHR, .imageExtent = {640, 480},
            };
            if (vkCreateDisplayPlaneSurfaceKHR(instance, &ci, NULL, out) == VK_SUCCESS) {
                fprintf(stderr, "N64 Vulkan: direct KMS 640x480, connector %u\n", connector);
                if (acquired) {
                    display_fd = fd;
                    display_instance = instance;
                    display_gpu = gpu;
                    display_handle = display;
                    display_connector = connector;
                }
                ok = SDL_TRUE;
                goto done;
            }
        }
    }
    FAIL("no compatible 640x480 direct-display mode");
done:
    if (!ok) {
        if (acquired) vkReleaseDisplayEXT(gpu, display);
        if (fd >= 0) close(fd);
    }
    free(plane); free(mode); free(devices);
    return ok;
}
