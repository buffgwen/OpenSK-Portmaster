/* Vulkan capability probe (S-014).
 * Detection only: loads the system Vulkan loader (dlopen), reads the
 * instance API version (clamped to 1.3, the G31 max via Mesa/PanVK) and
 * enumerates instance extensions (VK_KHR_surface / VK_KHR_present).
 * The SceGxm->Vulkan backend lands later in this fork-only directory.
 */
#include "vulkan_probe.h"
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

#define VK_MAX_EXTENSION_NAME_SIZE 256u

typedef struct VkExtensionProperties {
    char extensionName[VK_MAX_EXTENSION_NAME_SIZE];
    uint32_t specVersion;
} VkExtensionProperties;
typedef int (*PFN_vkEnumerateInstanceVersion)(uint32_t *);
typedef int (*PFN_vkEnumerateInstanceExtensionProperties)(const char *, uint32_t *, VkExtensionProperties *);

static int (*s_enum_instance_version)(uint32_t *);
static int (*s_enum_instance_ext_props)(const char *, uint32_t *, VkExtensionProperties *);
static OskVulkanProbe s_info;
static int s_ready;

int osk_vulkan_probe(OskVulkanProbe *out)
{
    if (!out) return 0;
    if (s_ready) { *out = s_info; return 1; }

    void *h = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!h) h = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    if (!h) return 0;

    s_enum_instance_version = (PFN_vkEnumerateInstanceVersion)dlsym(h, "vkEnumerateInstanceVersion");
    s_enum_instance_ext_props = (PFN_vkEnumerateInstanceExtensionProperties)dlsym(h, "vkEnumerateInstanceExtensionProperties");
    if (!s_enum_instance_version || !s_enum_instance_ext_props) {
        dlclose(h);
        return 0;
    }

    OskVulkanProbe p;
    memset(&p, 0, sizeof p);
    uint32_t iv = 0;
    if (s_enum_instance_version(&iv) != 0) { dlclose(h); return 0; }
    p.available = 1;
    p.instance_version = iv;
    p.max_api_version = iv < 0x10300u ? iv : 0x10300u; /* clamp to 1.3 */

    uint32_t n_ext = 0;
    if (s_enum_instance_ext_props(NULL, &n_ext, NULL) != 0) { dlclose(h); return 0; }
    VkExtensionProperties *exts = NULL;
    if (n_ext) {
        exts = (VkExtensionProperties *)malloc((size_t)n_ext * sizeof(VkExtensionProperties));
        if (!exts) { dlclose(h); return 0; }
        if (s_enum_instance_ext_props(NULL, &n_ext, exts) != 0) {
            free(exts);
            dlclose(h);
            return 0;
        }
    }
    for (uint32_t i = 0; i < n_ext; i++) {
        if (strcmp(exts[i].extensionName, "VK_KHR_surface") == 0) p.has_surface_ext = 1;
        if (strcmp(exts[i].extensionName, "VK_KHR_present") == 0) p.has_present_ext = 1;
    }
    free(exts);

    s_info = p;
    s_ready = 1;
    *out = p;
    return 1;
}

int osk_vulkan_probe_available(void)
{
    OskVulkanProbe p;
    if (!osk_vulkan_probe(&p)) return 0;
    return 1;
}

void osk_vulkan_probe_cleanup(void)
{
    s_ready = 0;
}
