# S-014: Vulkan capability probe (detection/selection only).
osk_add_test(test_vulkan_probe vulkan_probe_test.c ${OSK_ROOT}/engine/gfx/portmaster/vulkan_probe.c)
# S-014 step 1: Vulkan backend instance + device + queue + swapchain (needs SDL2).
osk_add_test(test_vulkan_backend vulkan_backend_test.c ${OSK_ROOT}/engine/gfx/portmaster/vulkan_backend.c LIBS osk_platform osk_core)
target_link_libraries(test_vulkan_backend PRIVATE /usr/lib/libSDL2-2.0.so.0)
