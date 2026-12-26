/* S-014: Vulkan capability probe test. Without a Vulkan loader on the host
 * it reports skip (the probe is optional and the Vulkan backend is later). */
#include <stdio.h>
#include "gfx/portmaster/vulkan_probe.h"

int main(void)
{
    OskVulkanProbe p;
    if (!osk_vulkan_probe(&p)) {
        printf("vulkan: loader unavailable (skip)\n");
        return 0;
    }
    if (!p.available) { printf("vulkan: probe failed\n"); return 1; }
    if (p.max_api_version > 0x10300u) { printf("vulkan: max api version over 1.3\n"); return 1; }
    printf("vulkan: api version %04x (max %04x), surface=%d present=%d\n",
           (unsigned)p.instance_version, (unsigned)p.max_api_version,
           p.has_surface_ext, p.has_present_ext);
    return 0;
}
