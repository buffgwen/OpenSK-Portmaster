/* Vulkan backend layer (S-014 step 1): instance + physical device + graphics
 * queue family + logical device + queue. Uses the vendored Vulkan headers for
 * the structs/types and dlsym for the entry points, so the port still does
 * not link against libvulkan. */
#include "vulkan_backend.h"
#include <vulkan/vulkan.h>
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

typedef VkResult (*PFN_vkEnumerateInstanceVersion)(uint32_t *);
typedef VkResult (*PFN_vkCreateInstance)(const VkInstanceCreateInfo *, const VkAllocationCallbacks *, VkInstance *);
typedef void (*PFN_vkDestroyInstance)(VkInstance, const VkAllocationCallbacks *);
typedef VkResult (*PFN_vkEnumeratePhysicalDevices)(VkInstance, uint32_t *, VkPhysicalDevice *);
typedef void (*PFN_vkGetPhysicalDeviceQueueFamilyProperties)(VkPhysicalDevice, uint32_t *, VkQueueFamilyProperties *);
typedef VkResult (*PFN_vkCreateDevice)(VkPhysicalDevice, const VkDeviceCreateInfo *, const VkAllocationCallbacks *, VkDevice *);
typedef void (*PFN_vkDestroyDevice)(VkDevice, const VkAllocationCallbacks *);
typedef void (*PFN_vkGetDeviceQueue)(VkDevice, uint32_t, uint32_t, VkQueue *);

static PFN_vkEnumerateInstanceVersion s_enum_instance_version;
static PFN_vkCreateInstance s_create_instance;
static PFN_vkDestroyInstance s_destroy_instance;
static PFN_vkEnumeratePhysicalDevices s_enum_physical_devices;
static PFN_vkGetPhysicalDeviceQueueFamilyProperties s_queue_family_props;
static PFN_vkCreateDevice s_create_device;
static PFN_vkDestroyDevice s_destroy_device;
static PFN_vkGetDeviceQueue s_get_device_queue;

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
    s_destroy_instance = (PFN_vkDestroyInstance)dlsym(h, "vkDestroyInstance");
    s_enum_physical_devices = (PFN_vkEnumeratePhysicalDevices)dlsym(h, "vkEnumeratePhysicalDevices");
    s_queue_family_props = (PFN_vkGetPhysicalDeviceQueueFamilyProperties)dlsym(h, "vkGetPhysicalDeviceQueueFamilyProperties");
    s_create_device = (PFN_vkCreateDevice)dlsym(h, "vkCreateDevice");
    s_destroy_device = (PFN_vkDestroyDevice)dlsym(h, "vkDestroyDevice");
    s_get_device_queue = (PFN_vkGetDeviceQueue)dlsym(h, "vkGetDeviceQueue");
    if (!s_enum_instance_version || !s_create_instance || !s_destroy_instance || !s_enum_physical_devices ||
        !s_queue_family_props || !s_create_device || !s_destroy_device || !s_get_device_queue) {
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

    /* physical devices: count then fill */
    uint32_t dc = 0;
    if (s_enum_physical_devices(inst, &dc, NULL) != VK_SUCCESS || dc == 0) {
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }
    VkPhysicalDevice *devs = (VkPhysicalDevice *)malloc((size_t)dc * sizeof *devs);
    if (!devs) { s_destroy_instance(inst, NULL); dlclose(h); return 0; }
    if (s_enum_physical_devices(inst, &dc, devs) != VK_SUCCESS || dc == 0) {
        free(devs);
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }
    VkPhysicalDevice pd = devs[0];
    free(devs);

    /* find the first queue family supporting graphics */
    uint32_t qc = 0;
    s_queue_family_props(pd, &qc, NULL);
    if (qc == 0) { s_destroy_instance(inst, NULL); dlclose(h); return 0; }
    VkQueueFamilyProperties *qprops = (VkQueueFamilyProperties *)malloc((size_t)qc * sizeof *qprops);
    if (!qprops) { s_destroy_instance(inst, NULL); dlclose(h); return 0; }
    s_queue_family_props(pd, &qc, qprops);
    uint32_t qfam = UINT32_MAX;
    for (uint32_t i = 0; i < qc; i++) {
        if (qprops[i].queueCount > 0 && (qprops[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) { qfam = i; break; }
    }
    free(qprops);
    if (qfam == UINT32_MAX) { s_destroy_instance(inst, NULL); dlclose(h); return 0; }

    float prio = 1.0f;
    VkDeviceQueueCreateInfo dq;
    memset(&dq, 0, sizeof dq);
    dq.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    dq.queueFamilyIndex = qfam;
    dq.queueCount = 1;
    dq.pQueuePriorities = &prio;
    VkDeviceCreateInfo dci;
    memset(&dci, 0, sizeof dci);
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &dq;
    VkDevice dev;
    memset(&dev, 0, sizeof dev);
    if (s_create_device(pd, &dci, NULL, &dev) != VK_SUCCESS) {
        s_destroy_instance(inst, NULL);
        dlclose(h);
        return 0;
    }
    VkQueue queue;
    memset(&queue, 0, sizeof queue);
    s_get_device_queue(dev, qfam, 0, &queue);

    memset(&s_backend, 0, sizeof s_backend);
    s_backend.instance = (void *)inst;
    s_backend.device = (void *)dev;
    s_backend.queue = (void *)queue;
    s_backend.device_count = dc;
    s_backend.queue_family = qfam;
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
    if (!s_init_done) return;
    if (s_backend.device && s_destroy_device) s_destroy_device((VkDevice)s_backend.device, NULL);
    if (s_backend.instance && s_destroy_instance) s_destroy_instance((VkInstance)s_backend.instance, NULL);
    memset(&s_backend, 0, sizeof s_backend);
    s_init_done = 0;
}
