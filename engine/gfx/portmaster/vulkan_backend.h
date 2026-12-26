/* Vulkan backend layer (S-014 step 1): creates a Vulkan instance, picks the
 * first physical device, finds a graphics queue family, creates the logical
 * device and its queue. The renderer itself still runs on GLES until the
 * SceGxm->Vulkan backend lands. */
#ifndef OSK_VULKAN_BACKEND_H
#define OSK_VULKAN_BACKEND_H

#include <stdint.h>

typedef struct OskVulkanBackend {
    void *instance;
    void *device;
    void *queue;
    uint32_t device_count;
    uint32_t queue_family;
} OskVulkanBackend;

/* Create an instance (apiVersion clamped to 1.3), enumerate the physical
 * devices and create a logical device with one graphics queue. Returns 1 on
 * success (all handles valid). */
int osk_vulkan_backend_init(void);

/* Destroy the created Vulkan objects (no-op if never created). */
void osk_vulkan_backend_shutdown(void);

/* Non-zero once a successful init has been stored (cached). */
int osk_vulkan_backend_available(void);

/* Number of physical devices enumerated (0 until init succeeds). */
uint32_t osk_vulkan_backend_device_count(void);

#endif
