/* Vulkan backend layer (S-014): instance + physical device + graphics queue
 * family + logical device + queue + SDL Vulkan window + surface + swapchain +
 * image views. Uses the vendored Vulkan headers for structs/types and dlsym
 * for the entry points, so the port still does not link against libvulkan.
 * The renderer itself still runs on GLES until the SceGxm->Vulkan backend
 * lands. */
#include "vulkan_backend.h"
#include <vulkan/vulkan.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_vulkan.h>
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

typedef VkResult (*PFN_vkEnumerateInstanceVersion)(uint32_t *);
typedef VkResult (*PFN_vkCreateInstance)(const VkInstanceCreateInfo *, const VkAllocationCallbacks *, VkInstance *);
typedef void (*PFN_vkDestroyInstance)(VkInstance, const VkAllocationCallbacks *);
typedef VkResult (*PFN_vkEnumeratePhysicalDevices)(VkInstance, uint32_t *, VkPhysicalDevice *);
typedef void (*PFN_vkGetPhysicalDeviceQueueFamilyProperties)(VkPhysicalDevice, uint32_t *, VkQueueFamilyProperties *);
typedef VkResult (*PFN_vkCreateDevice)(VkPhysicalDevice, const VkDeviceCreateInfo *, const VkAllocationCallbacks *, VkDevice *);
typedef void (*PFN_vkDestroyDevice)(VkDevice, const VkAllocationCallbacks *);
typedef void (*PFN_vkGetDeviceQueue)(VkDevice, uint32_t, uint32_t, VkQueue *);
typedef VkResult (*PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR)(VkPhysicalDevice, VkSurfaceKHR, VkSurfaceCapabilitiesKHR *);
typedef VkResult (*PFN_vkGetPhysicalDeviceSurfaceFormatsKHR)(VkPhysicalDevice, VkSurfaceKHR, uint32_t *, VkSurfaceFormatKHR *);
typedef VkResult (*PFN_vkGetPhysicalDeviceSurfacePresentModesKHR)(VkPhysicalDevice, VkSurfaceKHR, uint32_t *, VkPresentModeKHR *);
typedef VkResult (*PFN_vkCreateSwapchainKHR)(VkDevice, const VkSwapchainCreateInfoKHR *, const VkAllocationCallbacks *, VkSwapchainKHR *);
typedef void (*PFN_vkDestroySwapchainKHR)(VkDevice, VkSwapchainKHR, const VkAllocationCallbacks *);
typedef VkResult (*PFN_vkGetSwapchainImagesKHR)(VkDevice, VkSwapchainKHR, uint32_t *, VkImage *);
typedef VkResult (*PFN_vkCreateImageView)(VkDevice, const VkImageViewCreateInfo *, const VkAllocationCallbacks *, VkImageView *);
typedef void (*PFN_vkDestroyImageView)(VkDevice, VkImageView, const VkAllocationCallbacks *);

static PFN_vkEnumerateInstanceVersion s_enum_instance_version;
static PFN_vkCreateInstance s_create_instance;
static PFN_vkDestroyInstance s_destroy_instance;
static PFN_vkEnumeratePhysicalDevices s_enum_physical_devices;
static PFN_vkGetPhysicalDeviceQueueFamilyProperties s_queue_family_props;
static PFN_vkCreateDevice s_create_device;
static PFN_vkDestroyDevice s_destroy_device;
static PFN_vkGetDeviceQueue s_get_device_queue;
static PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR s_surf_caps;
static PFN_vkGetPhysicalDeviceSurfaceFormatsKHR s_surf_formats;
static PFN_vkGetPhysicalDeviceSurfacePresentModesKHR s_surf_present_modes;
static PFN_vkCreateSwapchainKHR s_create_swapchain;
static PFN_vkDestroySwapchainKHR s_destroy_swapchain;
static PFN_vkGetSwapchainImagesKHR s_get_swapchain_images;
static PFN_vkCreateImageView s_create_image_view;
static PFN_vkDestroyImageView s_destroy_image_view;

static OskVulkanBackend s_backend;
static SDL_Window *s_window;
static int s_init_done;

int osk_vulkan_backend_init(void)
{
    if (s_init_done) return 1;
    void *h = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!h) h = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    if (!h) return 0;
    s_enum_instance_version = (PFN_vkEnumerateInstanceVersion)dlsym(h, "vkEnumerateInstanceVersion");
    s_create_instance = (PFN_vkCreateInstance)dlsym(h, "vkCreateInstance");
    s_destroy_instance = (PFN_vkDestroyInstance)dlsym(h, "vkDestroyInstance");
    s_enum_physical_devices = (PFN_vkEnumeratePhysicalDevices)dlsym(h, "vkEnumeratePhysicalDevices");
    s_queue_family_props = (PFN_vkGetPhysicalDeviceQueueFamilyProperties)dlsym(h, "vkGetPhysicalDeviceQueueFamilyProperties");
    s_create_device = (PFN_vkCreateDevice)dlsym(h, "vkCreateDevice");
    s_destroy_device = (PFN_vkDestroyDevice)dlsym(h, "vkDestroyDevice");
    s_get_device_queue = (PFN_vkGetDeviceQueue)dlsym(h, "vkGetDeviceQueue");
    s_surf_caps = (PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR)dlsym(h, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
    s_surf_formats = (PFN_vkGetPhysicalDeviceSurfaceFormatsKHR)dlsym(h, "vkGetPhysicalDeviceSurfaceFormatsKHR");
    s_surf_present_modes = (PFN_vkGetPhysicalDeviceSurfacePresentModesKHR)dlsym(h, "vkGetPhysicalDeviceSurfacePresentModesKHR");
    s_create_swapchain = (PFN_vkCreateSwapchainKHR)dlsym(h, "vkCreateSwapchainKHR");
    s_destroy_swapchain = (PFN_vkDestroySwapchainKHR)dlsym(h, "vkDestroySwapchainKHR");
    s_get_swapchain_images = (PFN_vkGetSwapchainImagesKHR)dlsym(h, "vkGetSwapchainImagesKHR");
    s_create_image_view = (PFN_vkCreateImageView)dlsym(h, "vkCreateImageView");
    s_destroy_image_view = (PFN_vkDestroyImageView)dlsym(h, "vkDestroyImageView");
    if (!s_enum_instance_version || !s_create_instance || !s_destroy_instance || !s_enum_physical_devices ||
        !s_queue_family_props || !s_create_device || !s_destroy_device || !s_get_device_queue ||
        !s_surf_caps || !s_surf_formats || !s_surf_present_modes || !s_create_swapchain ||
        !s_destroy_swapchain || !s_get_swapchain_images || !s_create_image_view || !s_destroy_image_view) {
        dlclose(h);
        return 0;
    }

    /* SDL Vulkan: init video, load loader, create window, get required instance extensions. */
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { dlclose(h); return 0; }
    if (SDL_Vulkan_LoadLibrary(NULL) != 0) { dlclose(h); return 0; }
    s_window = SDL_CreateWindow("OpenSK-Vulkan", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                640, 480, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);
    if (!s_window) { dlclose(h); return 0; }

    uint32_t extCount = 0;
    if (!SDL_Vulkan_GetInstanceExtensions(s_window, &extCount, NULL)) { dlclose(h); return 0; }
    const char **extNames = (const char **)malloc((size_t)extCount * sizeof(const char *));
    if (extCount && !extNames) { dlclose(h); return 0; }
    if (!SDL_Vulkan_GetInstanceExtensions(s_window, &extCount, extNames)) {
        free((void *)extNames);
        dlclose(h);
        return 0;
    }

    /* instance version, clamped to 1.3 */
    uint32_t iv = 0;
    if (s_enum_instance_version(&iv) != VK_SUCCESS) {
        free((void *)extNames);
        dlclose(h);
        return 0;
    }
    uint32_t api = iv < VK_API_VERSION_1_3 ? iv : VK_API_VERSION_1_3;

    VkApplicationInfo ai;
    memset(&ai, 0, sizeof ai);
    ai.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    ai.pApplicationName = "OpenSK-Portmaster";
    ai.apiVersion = api;
    VkInstanceCreateInfo ici;
    memset(&ici, 0, sizeof ici);
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &ai;
    ici.enabledExtensionCount = extCount;
    ici.ppEnabledExtensionNames = extNames;
    VkInstance inst;
    memset(&inst, 0, sizeof inst);
    if (s_create_instance(&ici, NULL, &inst) != VK_SUCCESS) {
        free((void *)extNames);
        dlclose(h);
        return 0;
    }
    free((void *)extNames);

    VkSurfaceKHR surface;
    memset(&surface, 0, sizeof surface);
    if (!SDL_Vulkan_CreateSurface(s_window, inst, &surface)) {
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }

    /* physical devices: count then fill */
    uint32_t dc = 0;
    if (s_enum_physical_devices(inst, &dc, NULL) != VK_SUCCESS || dc == 0) {
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }
    VkPhysicalDevice *devs = (VkPhysicalDevice *)malloc((size_t)dc * sizeof *devs);
    if (!devs) { s_destroy_instance(inst, NULL); dlclose(h); return 0; }
    if (s_enum_physical_devices(inst, &dc, devs) != VK_SUCCESS || dc == 0) {
        free(devs);
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }
    VkPhysicalDevice pd = devs[0];
    free(devs);

    /* find the first queue family supporting graphics */
    uint32_t qc = 0;
    s_queue_family_props(pd, &qc, NULL);
    if (qc == 0) { s_destroy_instance(inst, NULL); dlclose(h); return 0; }
    VkQueueFamilyProperties *qprops = (VkQueueFamilyProperties *)malloc((size_t)qc * sizeof *qprops);
    if (!qprops) { s_destroy_instance(inst, NULL); dlclose(h); return 0; }
    s_queue_family_props(pd, &qc, qprops);
    uint32_t qfam = UINT32_MAX;
    for (uint32_t i = 0; i < qc; i++) {
        if (qprops[i].queueCount > 0 && (qprops[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) { qfam = i; break; }
    }
    free(qprops);
    if (qfam == UINT32_MAX) { s_destroy_instance(inst, NULL); dlclose(h); return 0; }

    /* device with VK_KHR_swapchain enabled */
    const char *devExts[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    float prio = 1.0f;
    VkDeviceQueueCreateInfo dq;
    memset(&dq, 0, sizeof dq);
    dq.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    dq.queueFamilyIndex = qfam;
    dq.queueCount = 1;
    dq.pQueuePriorities = &prio;
    VkDeviceCreateInfo dci;
    memset(&dci, 0, sizeof dci);
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &dq;
    dci.enabledExtensionCount = 1;
    dci.ppEnabledExtensionNames = devExts;
    VkDevice dev;
    memset(&dev, 0, sizeof dev);
    if (s_create_device(pd, &dci, NULL, &dev) != VK_SUCCESS) {
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }
    VkQueue queue;
    memset(&queue, 0, sizeof queue);
    s_get_device_queue(dev, qfam, 0, &queue);

    /* surface capabilities */
    VkSurfaceCapabilitiesKHR caps;
    memset(&caps, 0, sizeof caps);
    if (s_surf_caps(pd, surface, &caps) != VK_SUCCESS) {
        s_destroy_device(dev, NULL);
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }

    /* surface formats */
    uint32_t fcount = 0;
    if (s_surf_formats(pd, surface, &fcount, NULL) != VK_SUCCESS || fcount == 0) {
        s_destroy_device(dev, NULL);
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }
    VkSurfaceFormatKHR *formats = (VkSurfaceFormatKHR *)malloc((size_t)fcount * sizeof *formats);
    if (!formats) { s_destroy_device(dev, NULL); s_destroy_instance(inst, NULL); dlclose(h); return 0; }
    if (s_surf_formats(pd, surface, &fcount, formats) != VK_SUCCESS) {
        free(formats);
        s_destroy_device(dev, NULL);
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }
    VkFormat swapFormat = formats[0].format;
    VkColorSpaceKHR swapColorSpace = formats[0].colorSpace;
    for (uint32_t i = 0; i < fcount; i++) {
        if (formats[i].format == VK_FORMAT_B8G8R8A8_SRGB || formats[i].format == VK_FORMAT_R8G8B8A8_SRGB) {
            swapFormat = formats[i].format;
            swapColorSpace = formats[i].colorSpace;
            break;
        }
    }
    free(formats);

    /* present modes */
    uint32_t pmcount = 0;
    if (s_surf_present_modes(pd, surface, &pmcount, NULL) != VK_SUCCESS || pmcount == 0) {
        s_destroy_device(dev, NULL);
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }
    VkPresentModeKHR *pmodes = (VkPresentModeKHR *)malloc((size_t)pmcount * sizeof *pmodes);
    if (!pmodes) { s_destroy_device(dev, NULL); s_destroy_instance(inst, NULL); dlclose(h); return 0; }
    if (s_surf_present_modes(pd, surface, &pmcount, pmodes) != VK_SUCCESS) {
        free(pmodes);
        s_destroy_device(dev, NULL);
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }
    VkPresentModeKHR swapPresentMode = VK_PRESENT_MODE_FIFO_KHR;
    for (uint32_t i = 0; i < pmcount; i++) {
        if (pmodes[i] == VK_PRESENT_MODE_MAILBOX_KHR) { swapPresentMode = VK_PRESENT_MODE_MAILBOX_KHR; break; }
    }
    free(pmodes);

    /* extent */
    VkExtent2D extent;
    if (caps.currentExtent.width != UINT32_MAX) {
        extent = caps.currentExtent;
    } else {
        int w = 0, h = 0;
        SDL_GetWindowSize(s_window, &w, &h);
        extent.width = (uint32_t)w;
        extent.height = (uint32_t)h;
        if (extent.width < caps.minImageExtent.width) extent.width = caps.minImageExtent.width;
        if (extent.height < caps.minImageExtent.height) extent.height = caps.minImageExtent.height;
        if (extent.width > caps.maxImageExtent.width) extent.width = caps.maxImageExtent.width;
        if (extent.height > caps.maxImageExtent.height) extent.height = caps.maxImageExtent.height;
    }

    /* min image count */
    uint32_t minImages = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && minImages > caps.maxImageCount) minImages = caps.maxImageCount;

    /* create swapchain */
    VkSwapchainCreateInfoKHR sci;
    memset(&sci, 0, sizeof sci);
    sci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    sci.surface = surface;
    sci.minImageCount = minImages;
    sci.imageFormat = swapFormat;
    sci.imageColorSpace = swapColorSpace;
    sci.imageExtent = extent;
    sci.imageArrayLayers = 1;
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    sci.preTransform = caps.currentTransform;
    sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    sci.presentMode = swapPresentMode;
    sci.clipped = VK_TRUE;
    sci.oldSwapchain = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain;
    memset(&swapchain, 0, sizeof swapchain);
    if (s_create_swapchain(dev, &sci, NULL, &swapchain) != VK_SUCCESS) {
        s_destroy_device(dev, NULL);
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }

    /* get swapchain images */
    uint32_t imgCount = 0;
    if (s_get_swapchain_images(dev, swapchain, &imgCount, NULL) != VK_SUCCESS || imgCount == 0) {
        s_destroy_swapchain(dev, swapchain, NULL);
        s_destroy_device(dev, NULL);
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }
    VkImage *images = (VkImage *)malloc((size_t)imgCount * sizeof *images);
    if (!images) { s_destroy_swapchain(dev, swapchain, NULL); s_destroy_device(dev, NULL); s_destroy_instance(inst, NULL); dlclose(h); return 0; }
    if (s_get_swapchain_images(dev, swapchain, &imgCount, images) != VK_SUCCESS) {
        free(images);
        s_destroy_swapchain(dev, swapchain, NULL);
        s_destroy_device(dev, NULL);
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }

    /* create image views */
    VkImageView *views = (VkImageView *)malloc((size_t)imgCount * sizeof *views);
    if (!views) { free(images); s_destroy_swapchain(dev, swapchain, NULL); s_destroy_device(dev, NULL); s_destroy_instance(inst, NULL); dlclose(h); return 0; }
    for (uint32_t i = 0; i < imgCount; i++) {
        VkImageViewCreateInfo ivci;
        memset(&ivci, 0, sizeof ivci);
        ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        ivci.image = images[i];
        ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        ivci.format = swapFormat;
        ivci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        ivci.subresourceRange.baseMipLevel = 0;
        ivci.subresourceRange.levelCount = 1;
        ivci.subresourceRange.baseArrayLayer = 0;
        ivci.subresourceRange.layerCount = 1;
        if (s_create_image_view(dev, &ivci, NULL, &views[i]) != VK_SUCCESS) {
            for (uint32_t j = 0; j < i; j++) s_destroy_image_view(dev, views[j], NULL);
            free(views);
            free(images);
            s_destroy_swapchain(dev, swapchain, NULL);
            s_destroy_device(dev, NULL);
            s_destroy_instance(inst, NULL);
            dlclose(h);
            return 0;
        }
    }

    /* store */
    memset(&s_backend, 0, sizeof s_backend);
    s_backend.instance = (void *)inst;
    s_backend.device = (void *)dev;
    s_backend.queue = (void *)queue;
    s_backend.surface = (void *)surface;
    s_backend.swapchain = (void *)swapchain;
    s_backend.swapchain_images = (void *)images;
    s_backend.swapchain_image_views = (void *)views;
    s_backend.device_count = dc;
    s_backend.queue_family = qfam;
    s_backend.swapchain_image_count = imgCount;
    s_backend.swapchain_format = (uint32_t)swapFormat;
    s_backend.swapchain_extent_w = extent.width;
    s_backend.swapchain_extent_h = extent.height;
    s_init_done = 1;
    return 1;
}

int osk_vulkan_backend_available(void)
{
    return s_init_done ? 1 : 0;
}

uint32_t osk_vulkan_backend_device_count(void)
{
    return s_backend.device_count;
}

uint32_t osk_vulkan_backend_swapchain_image_count(void)
{
    return s_backend.swapchain_image_count;
}

void osk_vulkan_backend_shutdown(void)
{
    if (!s_init_done) return;
    if (s_backend.swapchain_image_views && s_destroy_image_view && s_backend.device && s_backend.swapchain_image_count) {
        VkImageView *vs = (VkImageView *)s_backend.swapchain_image_views;
        for (uint32_t i = 0; i < s_backend.swapchain_image_count; i++) s_destroy_image_view((VkDevice)s_backend.device, vs[i], NULL);
        free(vs);
    }
    if (s_backend.swapchain_images) free(s_backend.swapchain_images);
    if (s_backend.swapchain && s_destroy_swapchain && s_backend.device) {
        s_destroy_swapchain((VkDevice)s_backend.device, (VkSwapchainKHR)s_backend.swapchain, NULL);
    }
    if (s_backend.device && s_destroy_device) s_destroy_device((VkDevice)s_backend.device, NULL);
    if (s_backend.instance && s_destroy_instance) s_destroy_instance((VkInstance)s_backend.instance, NULL);
    if (s_window) { SDL_DestroyWindow(s_window); s_window = NULL; }
    memset(&s_backend, 0, sizeof s_backend);
    s_init_done = 0;
}
