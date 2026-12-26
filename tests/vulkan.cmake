# S-014: Vulkan capability probe (detection/selection only).
osk_add_test(test_vulkan_probe vulkan_probe_test.c ${OSK_ROOT}/engine/gfx/portmaster/vulkan_probe.c)
# S-014 step 1: Vulkan backend instance + device enumeration.
osk_add_test(test_vulkan_backend vulkan_backend_test.c ${OSK_ROOT}/engine/gfx/portmaster/vulkan_backend.c)
