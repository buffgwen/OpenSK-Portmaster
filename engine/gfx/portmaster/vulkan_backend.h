/* Vulkan backend layer (S-014): creates a Vulkan instance, picks the first
 * physical device, finds a graphics queue family, creates the logical device
 * and its queue, then creates an SDL Vulkan window, surface, swapchain and
 * image views. The renderer itself still runs on GLES until the
 * SceGxm->Vulkan backend lands. */
#ifndef OSK_VULKAN_BACKEND_H
#define OSK_VULKAN_BACKEND_H

#include <stdint.h>

typedef struct OskVulkanBackend {
    void *instance;
    void *device;
    void *queue;
    void *surface;
    void *swapchain;
    void *swapchain_images;
    void *swapchain_image_views;
    uint32_t device_count;
    uint32_t queue_family;
    uint32_t swapchain_image_count;
    uint32_t swapchain_format;
    uint32_t swapchain_extent_w;
    uint32_t swapchain_extent_h;
} OskVulkanBackend;

/* Create instance (apiVersion clamped to 1.3) + surface extensions from SDL,
 * SDL Vulkan window + surface, logical device with VK_KHR_swapchain and one
 * graphics queue, plus a swapchain with image views. Returns 1 on success. */
int osk_vulkan_backend_init(void);

/* Destroy the created Vulkan objects (no-op if never created). */
void osk_vulkan_backend_shutdown(void);

/* Non-zero once a successful init has been stored (cached). */
int osk_vulkan_backend_available(void);

/* Number of physical devices enumerated (0 until init succeeds). */
uint32_t osk_vulkan_backend_device_count(void);

/* Number of swapchain images (0 until init succeeds). */
uint32_t osk_vulkan_backend_swapchain_image_count(void);

#endif
