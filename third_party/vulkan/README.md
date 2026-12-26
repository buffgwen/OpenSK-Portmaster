# Vulkan headers (1.3, vendored)

Official Khronos Vulkan-Headers 1.3.296.0 headers, vendored for the fork-only Vulkan
backend (`engine/gfx/portmaster/vulkan_backend.c`). They are ABI-stable C headers;
only `vulkan.h`, `vulkan_core.h` and `vk_platform.h` are needed (the rest are
platform-specific and are not required on Linux host builds).

Source: https://github.com/KhronosGroup/Vulkan-Headers (tag vulkan-sdk-1.3.296.0).
License: Apache-2.0.
