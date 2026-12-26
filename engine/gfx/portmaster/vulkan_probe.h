/* Vulkan capability probe (S-014).
 *
 * Detects a usable Vulkan loader (libvulkan) and reports the loader
 * instance API version (clamped to 1.3, the maximum the G31 supports via
 * Mesa/PanVK) plus whether the VK_KHR_surface / VK_KHR_present instance
 * extensions are exposed.
 *
 * This is detection/selection only: the SceGxm->Vulkan backend lands later
 * (fork-only location engine/gfx/portmaster/), so the GLES 3.1 backend
 * remains the default until then.
 */
#ifndef OSK_VULKAN_PROBE_H
#define OSK_VULKAN_PROBE_H

#include <stdint.h>

typedef struct OskVulkanProbe {
    int available;            /* loader + vkEnumerateInstanceVersion OK */
    uint32_t instance_version; /* loader-reported instance API version */
    uint32_t max_api_version;  /* min(instance_version, VK_API_VERSION_1_3) */
    int has_surface_ext;
    int has_present_ext;
} OskVulkanProbe;

/* Probe the system Vulkan loader (dlopen libvulkan.so.1 / libvulkan.so).
 * Returns 1 and fills *out on success; returns 0 if the loader or the
 * instance version query is unavailable. Safe to call repeatedly. */
int osk_vulkan_probe(OskVulkanProbe *out);

/* Non-zero once a successful probe has been stored (cached). */
int osk_vulkan_probe_available(void);

/* Release the cached handle (no-op if never loaded). */
void osk_vulkan_probe_cleanup(void);

#endif
