/* Vulkan backend layer (S-014 step 1): instance + device enumeration.
 * Uses the vendored Vulkan headers for the structs/types and dlsym for the
 * entry points, so the port still does not link against libvulkan. */
#include "vulkan_backend.h"
#include <vulkan/vulkan.h>
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

typedef VkResult (*PFN_vkEnumerateInstanceVersion)(uint32_t *);
typedef VkResult (*PFN_vkCreateInstance)(const VkInstanceCreateInfo *, const VkAllocationCallbacks *, VkInstance *);
typedef VkResult (*PFN_vkEnumeratePhysicalDevices)(VkInstance, uint32_t *, VkPhysicalDevice *);

static PFN_vkEnumerateInstanceVersion s_enum_instance_version;
static PFN_vkCreateInstance s_create_instance;
static PFN_vkEnumeratePhysicalDevices s_enum_physical_devices;

static OskVulkanBackend s_backend;
static int s_init_done;

int osk_vulkan_backend_init(void)
{
    if (s_init_done) return 1;
    void *h = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!h) h = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    if (!h) return 0;
    s_enum_instance_version = (PFN_vkEnumerateInstanceVersion)dlsym(h, "vkEnumerateInstanceVersion");
    s_create_instance = (PFN_vkCreateInstance)dlsym(h, "vkCreateInstance");
    s_enum_physical_devices = (PFN_vkEnumeratePhysicalDevices)dlsym(h, "vkEnumeratePhysicalDevices");
    if (!s_enum_instance_version || !s_create_instance || !s_enum_physical_devices) {
        dlclose(h);
        return 0;
    }

    /* instance version, clamped to 1.3 */
    uint32_t iv = 0;
    if (s_enum_instance_version(&iv) != VK_SUCCESS) { dlclose(h); return 0; }
    uint32_t api = iv < VK_API_VERSION_1_3 ? iv : VK_API_VERSION_1_3;

    VkApplicationInfo ai;
    memset(&ai, 0, sizeof ai);
    ai.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    ai.pApplicationName = "OpenSK-Portmaster";
    ai.apiVersion = api;
    VkInstanceCreateInfo ici;
    memset(&ici, 0, sizeof ici);
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &ai;
    VkInstance inst;
    memset(&inst, 0, sizeof inst);
    if (s_create_instance(&ici, NULL, &inst) != VK_SUCCESS) { dlclose(h); return 0; }

    uint32_t dc = 0;
    VkPhysicalDevice *devices = NULL;
    if (s_enum_physical_devices(inst, &dc, devices) != VK_SUCCESS || dc == 0) { dlclose(h); return 0; }

    memset(&s_backend, 0, sizeof s_backend);
    s_backend.instance = (void *)inst;
    s_backend.device_count = dc;
    s_init_done = 1;
    return 1;
}

int osk_vulkan_backend_available(void)
{
    return s_init_done ? 1 : 0;
}

uint32_t osk_vulkan_backend_device_count(void)
{
    return s_backend.device_count;
}

void osk_vulkan_backend_shutdown(void)
{
    s_init_done = 0;
    s_backend.instance = NULL;
    s_backend.device = NULL;
    s_backend.queue = NULL;
    s_backend.device_count = 0;
}
