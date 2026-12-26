/* Vulkan backend layer (S-014): instance + physical device + graphics queue
 * family + logical device + queue + SDL Vulkan window + surface + swapchain +
 * image views + render pass + framebuffers + command pool/buffers + sync
 * objects + a basic clear+present frame. Uses the vendored Vulkan headers
 * for structs/types and dlsym for the entry points, so the port still does
 * not link against libvulkan. The renderer itself still runs on GLES until
 * the SceGxm->Vulkan backend lands. */
#include "vulkan_backend.h"
#include <vulkan/vulkan.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_vulkan.h>
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

/* function pointer types */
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
typedef VkResult (*PFN_vkCreateRenderPass)(VkDevice, const VkRenderPassCreateInfo *, const VkAllocationCallbacks *, VkRenderPass *);
typedef void (*PFN_vkDestroyRenderPass)(VkDevice, VkRenderPass, const VkAllocationCallbacks *);
typedef VkResult (*PFN_vkCreateFramebuffer)(VkDevice, const VkFramebufferCreateInfo *, const VkAllocationCallbacks *, VkFramebuffer *);
typedef void (*PFN_vkDestroyFramebuffer)(VkDevice, VkFramebuffer, const VkAllocationCallbacks *);
typedef VkResult (*PFN_vkCreateCommandPool)(VkDevice, const VkCommandPoolCreateInfo *, const VkAllocationCallbacks *, VkCommandPool *);
typedef void (*PFN_vkDestroyCommandPool)(VkDevice, VkCommandPool, const VkAllocationCallbacks *);
typedef VkResult (*PFN_vkAllocateCommandBuffers)(VkDevice, const VkCommandBufferAllocateInfo *, VkCommandBuffer *);
typedef void (*PFN_vkFreeCommandBuffers)(VkDevice, VkCommandPool, uint32_t, const VkCommandBuffer *);
typedef VkResult (*PFN_vkBeginCommandBuffer)(VkCommandBuffer, const VkCommandBufferBeginInfo *);
typedef VkResult (*PFN_vkEndCommandBuffer)(VkCommandBuffer);
typedef void (*PFN_vkCmdBeginRenderPass)(VkCommandBuffer, const VkRenderPassBeginInfo *, VkSubpassContents);
typedef void (*PFN_vkCmdEndRenderPass)(VkCommandBuffer);
typedef VkResult (*PFN_vkQueueSubmit)(VkQueue, uint32_t, const VkSubmitInfo *, VkFence);
typedef VkResult (*PFN_vkWaitForFences)(VkDevice, uint32_t, const VkFence *, VkBool32, uint64_t);
typedef VkResult (*PFN_vkResetFences)(VkDevice, uint32_t, const VkFence *);
typedef VkResult (*PFN_vkAcquireNextImageKHR)(VkDevice, VkSwapchainKHR, uint64_t, VkSemaphore, VkFence, uint32_t *);
typedef VkResult (*PFN_vkQueuePresentKHR)(VkQueue, const VkPresentInfoKHR *);
typedef VkResult (*PFN_vkCreateSemaphore)(VkDevice, const VkSemaphoreCreateInfo *, const VkAllocationCallbacks *, VkSemaphore *);
typedef void (*PFN_vkDestroySemaphore)(VkDevice, VkSemaphore, const VkAllocationCallbacks *);
typedef VkResult (*PFN_vkCreateFence)(VkDevice, const VkFenceCreateInfo *, const VkAllocationCallbacks *, VkFence *);
typedef void (*PFN_vkDestroyFence)(VkDevice, VkFence, const VkAllocationCallbacks *);

/* function pointers */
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
static PFN_vkCreateRenderPass s_create_render_pass;
static PFN_vkDestroyRenderPass s_destroy_render_pass;
static PFN_vkCreateFramebuffer s_create_framebuffer;
static PFN_vkDestroyFramebuffer s_destroy_framebuffer;
static PFN_vkCreateCommandPool s_create_command_pool;
static PFN_vkDestroyCommandPool s_destroy_command_pool;
static PFN_vkAllocateCommandBuffers s_allocate_command_buffers;
static PFN_vkFreeCommandBuffers s_free_command_buffers;
static PFN_vkBeginCommandBuffer s_begin_command_buffer;
static PFN_vkEndCommandBuffer s_end_command_buffer;
static PFN_vkCmdBeginRenderPass s_cmd_begin_render_pass;
static PFN_vkCmdEndRenderPass s_cmd_end_render_pass;
static PFN_vkQueueSubmit s_queue_submit;
static PFN_vkWaitForFences s_wait_for_fences;
static PFN_vkResetFences s_reset_fences;
static PFN_vkAcquireNextImageKHR s_acquire_next_image;
static PFN_vkQueuePresentKHR s_queue_present;
static PFN_vkCreateSemaphore s_create_semaphore;
static PFN_vkDestroySemaphore s_destroy_semaphore;
static PFN_vkCreateFence s_create_fence;
static PFN_vkDestroyFence s_destroy_fence;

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
    s_create_render_pass = (PFN_vkCreateRenderPass)dlsym(h, "vkCreateRenderPass");
    s_destroy_render_pass = (PFN_vkDestroyRenderPass)dlsym(h, "vkDestroyRenderPass");
    s_create_framebuffer = (PFN_vkCreateFramebuffer)dlsym(h, "vkCreateFramebuffer");
    s_destroy_framebuffer = (PFN_vkDestroyFramebuffer)dlsym(h, "vkDestroyFramebuffer");
    s_create_command_pool = (PFN_vkCreateCommandPool)dlsym(h, "vkCreateCommandPool");
    s_destroy_command_pool = (PFN_vkDestroyCommandPool)dlsym(h, "vkDestroyCommandPool");
    s_allocate_command_buffers = (PFN_vkAllocateCommandBuffers)dlsym(h, "vkAllocateCommandBuffers");
    s_free_command_buffers = (PFN_vkFreeCommandBuffers)dlsym(h, "vkFreeCommandBuffers");
    s_begin_command_buffer = (PFN_vkBeginCommandBuffer)dlsym(h, "vkBeginCommandBuffer");
    s_end_command_buffer = (PFN_vkEndCommandBuffer)dlsym(h, "vkEndCommandBuffer");
    s_cmd_begin_render_pass = (PFN_vkCmdBeginRenderPass)dlsym(h, "vkCmdBeginRenderPass");
    s_cmd_end_render_pass = (PFN_vkCmdEndRenderPass)dlsym(h, "vkCmdEndRenderPass");
    s_queue_submit = (PFN_vkQueueSubmit)dlsym(h, "vkQueueSubmit");
    s_wait_for_fences = (PFN_vkWaitForFences)dlsym(h, "vkWaitForFences");
    s_reset_fences = (PFN_vkResetFences)dlsym(h, "vkResetFences");
    s_acquire_next_image = (PFN_vkAcquireNextImageKHR)dlsym(h, "vkAcquireNextImageKHR");
    s_queue_present = (PFN_vkQueuePresentKHR)dlsym(h, "vkQueuePresentKHR");
    s_create_semaphore = (PFN_vkCreateSemaphore)dlsym(h, "vkCreateSemaphore");
    s_destroy_semaphore = (PFN_vkDestroySemaphore)dlsym(h, "vkDestroySemaphore");
    s_create_fence = (PFN_vkCreateFence)dlsym(h, "vkCreateFence");
    s_destroy_fence = (PFN_vkDestroyFence)dlsym(h, "vkDestroyFence");
    if (!s_enum_instance_version || !s_create_instance || !s_destroy_instance || !s_enum_physical_devices ||
        !s_queue_family_props || !s_create_device || !s_destroy_device || !s_get_device_queue ||
        !s_surf_caps || !s_surf_formats || !s_surf_present_modes || !s_create_swapchain ||
        !s_destroy_swapchain || !s_get_swapchain_images || !s_create_image_view || !s_destroy_image_view ||
        !s_create_render_pass || !s_destroy_render_pass || !s_create_framebuffer || !s_destroy_framebuffer ||
        !s_create_command_pool || !s_destroy_command_pool || !s_allocate_command_buffers || !s_free_command_buffers ||
        !s_begin_command_buffer || !s_end_command_buffer || !s_cmd_begin_render_pass || !s_cmd_end_render_pass ||
        !s_queue_submit || !s_wait_for_fences || !s_reset_fences || !s_acquire_next_image || !s_queue_present ||
        !s_create_semaphore || !s_destroy_semaphore || !s_create_fence || !s_destroy_fence) {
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

    /* render pass (single color attachment, clear+store) */
    VkAttachmentDescription colorAttachment;
    memset(&colorAttachment, 0, sizeof colorAttachment);
    colorAttachment.format = swapFormat;
    colorAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colorAttachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    VkAttachmentReference colorRef;
    memset(&colorRef, 0, sizeof colorRef);
    colorRef.attachment = 0;
    colorRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkSubpassDescription subpass;
    memset(&subpass, 0, sizeof subpass);
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;
    VkRenderPassCreateInfo rpci;
    memset(&rpci, 0, sizeof rpci);
    rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpci.attachmentCount = 1;
    rpci.pAttachments = &colorAttachment;
    rpci.subpassCount = 1;
    rpci.pSubpasses = &subpass;
    VkRenderPass renderPass;
    memset(&renderPass, 0, sizeof renderPass);
    if (s_create_render_pass(dev, &rpci, NULL, &renderPass) != VK_SUCCESS) {
        for (uint32_t i = 0; i < imgCount; i++) s_destroy_image_view(dev, views[i], NULL);
        free(views);
        free(images);
        s_destroy_swapchain(dev, swapchain, NULL);
        s_destroy_device(dev, NULL);
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }

    /* framebuffers (one per swapchain image) */
    VkFramebuffer *fbs = (VkFramebuffer *)malloc((size_t)imgCount * sizeof *fbs);
    if (!fbs) {
        s_destroy_render_pass(dev, renderPass, NULL);
        for (uint32_t i = 0; i < imgCount; i++) s_destroy_image_view(dev, views[i], NULL);
        free(views);
        free(images);
        s_destroy_swapchain(dev, swapchain, NULL);
        s_destroy_device(dev, NULL);
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }
    for (uint32_t i = 0; i < imgCount; i++) {
        VkImageView iv = views[i];
        VkFramebufferCreateInfo fci;
        memset(&fci, 0, sizeof fci);
        fci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fci.renderPass = renderPass;
        fci.attachmentCount = 1;
        fci.pAttachments = &iv;
        fci.width = extent.width;
        fci.height = extent.height;
        fci.layers = 1;
        if (s_create_framebuffer(dev, &fci, NULL, &fbs[i]) != VK_SUCCESS) {
            for (uint32_t j = 0; j < i; j++) s_destroy_framebuffer(dev, fbs[j], NULL);
            free(fbs);
            s_destroy_render_pass(dev, renderPass, NULL);
            for (uint32_t j = 0; j < imgCount; j++) s_destroy_image_view(dev, views[j], NULL);
            free(views);
            free(images);
            s_destroy_swapchain(dev, swapchain, NULL);
            s_destroy_device(dev, NULL);
            s_destroy_instance(inst, NULL);
            dlclose(h);
            return 0;
        }
    }

    /* command pool (graphics queue family) */
    VkCommandPoolCreateInfo cpci;
    memset(&cpci, 0, sizeof cpci);
    cpci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    cpci.queueFamilyIndex = qfam;
    cpci.flags = 0;
    VkCommandPool cmdPool;
    memset(&cmdPool, 0, sizeof cmdPool);
    if (s_create_command_pool(dev, &cpci, NULL, &cmdPool) != VK_SUCCESS) {
        for (uint32_t i = 0; i < imgCount; i++) s_destroy_framebuffer(dev, fbs[i], NULL);
        free(fbs);
        s_destroy_render_pass(dev, renderPass, NULL);
        for (uint32_t i = 0; i < imgCount; i++) s_destroy_image_view(dev, views[i], NULL);
        free(views);
        free(images);
        s_destroy_swapchain(dev, swapchain, NULL);
        s_destroy_device(dev, NULL);
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }

    /* allocate command buffers (one per swapchain image) */
    VkCommandBuffer *cmdBufs = (VkCommandBuffer *)malloc((size_t)imgCount * sizeof *cmdBufs);
    if (!cmdBufs) {
        s_destroy_command_pool(dev, cmdPool, NULL);
        for (uint32_t i = 0; i < imgCount; i++) s_destroy_framebuffer(dev, fbs[i], NULL);
        free(fbs);
        s_destroy_render_pass(dev, renderPass, NULL);
        for (uint32_t i = 0; i < imgCount; i++) s_destroy_image_view(dev, views[i], NULL);
        free(views);
        free(images);
        s_destroy_swapchain(dev, swapchain, NULL);
        s_destroy_device(dev, NULL);
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }
    VkCommandBufferAllocateInfo cbai;
    memset(&cbai, 0, sizeof cbai);
    cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cbai.commandPool = cmdPool;
    cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbai.commandBufferCount = imgCount;
    if (s_allocate_command_buffers(dev, &cbai, cmdBufs) != VK_SUCCESS) {
        free(cmdBufs);
        s_destroy_command_pool(dev, cmdPool, NULL);
        for (uint32_t i = 0; i < imgCount; i++) s_destroy_framebuffer(dev, fbs[i], NULL);
        free(fbs);
        s_destroy_render_pass(dev, renderPass, NULL);
        for (uint32_t i = 0; i < imgCount; i++) s_destroy_image_view(dev, views[i], NULL);
        free(views);
        free(images);
        s_destroy_swapchain(dev, swapchain, NULL);
        s_destroy_device(dev, NULL);
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }

    /* record command buffers: clear to a color */
    for (uint32_t i = 0; i < imgCount; i++) {
        VkCommandBufferBeginInfo cbbi;
        memset(&cbbi, 0, sizeof cbbi);
        cbbi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        if (s_begin_command_buffer(cmdBufs[i], &cbbi) != VK_SUCCESS) continue;
        VkRenderPassBeginInfo rpbi;
        memset(&rpbi, 0, sizeof rpbi);
        rpbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rpbi.renderPass = renderPass;
        rpbi.framebuffer = fbs[i];
        rpbi.renderArea.offset.x = 0;
        rpbi.renderArea.offset.y = 0;
        rpbi.renderArea.extent = extent;
        VkClearValue clearVal;
        memset(&clearVal, 0, sizeof clearVal);
        clearVal.color.float32[0] = 0.1f;
        clearVal.color.float32[1] = 0.2f;
        clearVal.color.float32[2] = 0.4f;
        clearVal.color.float32[3] = 1.0f;
        rpbi.clearValueCount = 1;
        rpbi.pClearValues = &clearVal;
        s_cmd_begin_render_pass(cmdBufs[i], &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        s_cmd_end_render_pass(cmdBufs[i]);
        s_end_command_buffer(cmdBufs[i]);
    }

    /* sync objects */
    VkSemaphoreCreateInfo sci_sem;
    memset(&sci_sem, 0, sizeof sci_sem);
    sci_sem.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    VkSemaphore imgAvail, renderDone;
    memset(&imgAvail, 0, sizeof imgAvail);
    memset(&renderDone, 0, sizeof renderDone);
    if (s_create_semaphore(dev, &sci_sem, NULL, &imgAvail) != VK_SUCCESS ||
        s_create_semaphore(dev, &sci_sem, NULL, &renderDone) != VK_SUCCESS) {
        s_destroy_command_pool(dev, cmdPool, NULL);
        for (uint32_t i = 0; i < imgCount; i++) s_destroy_framebuffer(dev, fbs[i], NULL);
        free(fbs);
        s_destroy_render_pass(dev, renderPass, NULL);
        for (uint32_t i = 0; i < imgCount; i++) s_destroy_image_view(dev, views[i], NULL);
        free(views);
        free(images);
        s_destroy_swapchain(dev, swapchain, NULL);
        s_destroy_device(dev, NULL);
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }
    VkFenceCreateInfo fci_fence;
    memset(&fci_fence, 0, sizeof fci_fence);
    fci_fence.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fci_fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    VkFence inFlight;
    memset(&inFlight, 0, sizeof inFlight);
    if (s_create_fence(dev, &fci_fence, NULL, &inFlight) != VK_SUCCESS) {
        s_destroy_semaphore(dev, imgAvail, NULL);
        s_destroy_semaphore(dev, renderDone, NULL);
        s_destroy_command_pool(dev, cmdPool, NULL);
        for (uint32_t i = 0; i < imgCount; i++) s_destroy_framebuffer(dev, fbs[i], NULL);
        free(fbs);
        s_destroy_render_pass(dev, renderPass, NULL);
        for (uint32_t i = 0; i < imgCount; i++) s_destroy_image_view(dev, views[i], NULL);
        free(views);
        free(images);
        s_destroy_swapchain(dev, swapchain, NULL);
        s_destroy_device(dev, NULL);
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }

    /* store */
    memset(&s_backend, 0, sizeof s_backend);
    s_backend.instance = (void *)inst;
    s_backend.device = (void *)dev;
    s_backend.queue = (void *)queue;
    s_backend.surface = (void *)surface;
    s_backend.swapchain = (void *)swapchain;
    s_backend.render_pass = (void *)renderPass;
    s_backend.command_pool = (void *)cmdPool;
    s_backend.image_available_sem = (void *)imgAvail;
    s_backend.render_finished_sem = (void *)renderDone;
    s_backend.in_flight_fence = (void *)inFlight;
    s_backend.swapchain_images = (void *)images;
    s_backend.swapchain_image_views = (void *)views;
    s_backend.framebuffers = (void *)fbs;
    s_backend.command_buffers = (void *)cmdBufs;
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

int osk_vulkan_backend_render_frame(void)
{
    if (!s_init_done) return 0;
    VkDevice dev = (VkDevice)s_backend.device;
    VkQueue queue = (VkQueue)s_backend.queue;
    VkSwapchainKHR swapchain = (VkSwapchainKHR)s_backend.swapchain;
    VkSemaphore imgAvail = (VkSemaphore)s_backend.image_available_sem;
    VkSemaphore renderDone = (VkSemaphore)s_backend.render_finished_sem;
    VkFence inFlight = (VkFence)s_backend.in_flight_fence;
    VkCommandBuffer *cmdBufs = (VkCommandBuffer *)s_backend.command_buffers;
    uint32_t imgCount = s_backend.swapchain_image_count;

    s_wait_for_fences(dev, 1, &inFlight, VK_TRUE, UINT64_MAX);
    s_reset_fences(dev, 1, &inFlight);

    uint32_t imageIndex = 0;
    VkResult r = s_acquire_next_image(dev, swapchain, UINT64_MAX, imgAvail, VK_NULL_HANDLE, &imageIndex);
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) return 0;

    VkSubmitInfo si;
    memset(&si, 0, sizeof si);
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.waitSemaphoreCount = 1;
    si.pWaitSemaphores = &imgAvail;
    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    si.pWaitDstStageMask = &waitStage;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmdBufs[imageIndex];
    si.signalSemaphoreCount = 1;
    si.pSignalSemaphores = &renderDone;
    if (s_queue_submit(queue, 1, &si, inFlight) != VK_SUCCESS) return 0;

    VkPresentInfoKHR pi;
    memset(&pi, 0, sizeof pi);
    pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &renderDone;
    pi.swapchainCount = 1;
    pi.pSwapchains = &swapchain;
    pi.pImageIndices = &imageIndex;
    r = s_queue_present(queue, &pi);
    return (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) ? 1 : 0;
}

void osk_vulkan_backend_shutdown(void)
{
    if (!s_init_done) return;
    VkDevice dev = (VkDevice)s_backend.device;
    if (dev) {
        if (s_destroy_fence && s_backend.in_flight_fence) s_destroy_fence(dev, (VkFence)s_backend.in_flight_fence, NULL);
        if (s_destroy_semaphore) {
            if (s_backend.image_available_sem) s_destroy_semaphore(dev, (VkSemaphore)s_backend.image_available_sem, NULL);
            if (s_backend.render_finished_sem) s_destroy_semaphore(dev, (VkSemaphore)s_backend.render_finished_sem, NULL);
        }
        if (s_free_command_buffers && s_backend.command_buffers && s_backend.command_pool && s_backend.swapchain_image_count) {
            s_free_command_buffers(dev, (VkCommandPool)s_backend.command_pool, s_backend.swapchain_image_count, (VkCommandBuffer *)s_backend.command_buffers);
            free(s_backend.command_buffers);
        }
        if (s_destroy_command_pool && s_backend.command_pool) s_destroy_command_pool(dev, (VkCommandPool)s_backend.command_pool, NULL);
        if (s_destroy_framebuffer && s_backend.framebuffers && s_backend.swapchain_image_count) {
            VkFramebuffer *fbs = (VkFramebuffer *)s_backend.framebuffers;
            for (uint32_t i = 0; i < s_backend.swapchain_image_count; i++) s_destroy_framebuffer(dev, fbs[i], NULL);
            free(fbs);
        }
        if (s_destroy_render_pass && s_backend.render_pass) s_destroy_render_pass(dev, (VkRenderPass)s_backend.render_pass, NULL);
        if (s_backend.swapchain_image_views && s_destroy_image_view && s_backend.swapchain_image_count) {
            VkImageView *vs = (VkImageView *)s_backend.swapchain_image_views;
            for (uint32_t i = 0; i < s_backend.swapchain_image_count; i++) s_destroy_image_view(dev, vs[i], NULL);
            free(vs);
        }
        if (s_backend.swapchain_images) free(s_backend.swapchain_images);
        if (s_destroy_swapchain && s_backend.swapchain) s_destroy_swapchain(dev, (VkSwapchainKHR)s_backend.swapchain, NULL);
        if (s_destroy_device) s_destroy_device(dev, NULL);
    }
    if (s_backend.instance && s_destroy_instance) s_destroy_instance((VkInstance)s_backend.instance, NULL);
    if (s_window) { SDL_DestroyWindow(s_window); s_window = NULL; }
    memset(&s_backend, 0, sizeof s_backend);
    s_init_done = 0;
}
