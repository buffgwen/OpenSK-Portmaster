/* Vulkan backend layer (S-014 step 1): creates a Vulkan instance and
 * enumerates the physical devices (device + queue creation is the next
 * step; the renderer itself still runs on GLES). */
#ifndef OSK_VULKAN_BACKEND_H
#define OSK_VULKAN_BACKEND_H

#include <stdint.h>

typedef struct OskVulkanBackend {
    void *instance;
    void *device;          /* may be NULL until the device step lands */
    void *queue;          /* may be NULL until the device step lands */
    uint32_t device_count;
} OskVulkanBackend;

/* Create an instance (apiVersion clamped to 1.3) and enumerate the
 * physical devices. Returns 1 on success. */
int osk_vulkan_backend_init(void);

/* Release the created Vulkan objects (no-op if never created). */
void osk_vulkan_backend_shutdown(void);

/* Non-zero once a successful init has been stored (cached). */
int osk_vulkan_backend_available(void);

/* Number of physical devices enumerated (0 until init succeeds). */
uint32_t osk_vulkan_backend_device_count(void);

#endif
