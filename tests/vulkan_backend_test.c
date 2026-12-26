/* S-014 step 1: Vulkan backend instance + device enumeration test. */
#include <stdio.h>
#include "gfx/portmaster/vulkan_backend.h"

int main(void)
{
    if (!osk_vulkan_backend_init()) {
        printf("vulkan backend init failed\n");
        return 1;
    }
    printf("vulkan backend ready (instance, %u device(s))\n", (unsigned)osk_vulkan_backend_device_count());
    osk_vulkan_backend_shutdown();
    if (osk_vulkan_backend_available()) { printf("available after shutdown (bad)\n"); return 1; }
    printf("shutdown ok\n");
    return 0;
}
