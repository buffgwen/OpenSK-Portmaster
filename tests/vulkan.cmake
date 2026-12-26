# S-014: Vulkan capability probe (detection/selection only).
osk_add_test(test_vulkan_probe vulkan_probe_test.c ${OSK_ROOT}/engine/gfx/portmaster/vulkan_probe.c)
