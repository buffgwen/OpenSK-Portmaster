/* S-014 step 3a: Vulkan backend instance + device + queue + swapchain + render pass + frame. */
#include <stdio.h>
#include "gfx/portmaster/vulkan_backend.h"

int main(void)
{
    if (!osk_vulkan_backend_init()) {
        printf("vulkan backend init failed\n");
        return 1;
    }
    if (!osk_vulkan_backend_available()) { printf("not available after init (bad)\n"); return 1; }
    if (osk_vulkan_backend_device_count() == 0) { printf("0 devices (bad)\n"); return 1; }
    if (osk_vulkan_backend_swapchain_image_count() == 0) { printf("0 swapchain images (bad)\n"); return 1; }
    if (!osk_vulkan_backend_render_frame()) { printf("render_frame failed\n"); return 1; }
    printf("vulkan backend ready (instance + device + queue + swapchain + render pass + frame, %u device(s), %u swapchain image(s))\n",
           (unsigned)osk_vulkan_backend_device_count(),
           (unsigned)osk_vulkan_backend_swapchain_image_count());
    osk_vulkan_backend_shutdown();
    if (osk_vulkan_backend_available()) { printf("available after shutdown (bad)\n"); return 1; }
    printf("shutdown ok\n");
    return 0;
}
