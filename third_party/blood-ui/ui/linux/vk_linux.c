// Venule's Vulkan renderer for Blood's ui on Linux: the device, the
// swapchain, the pipelines and the images. See vk_linux.h.
#define _POSIX_C_SOURCE 200809L
#include "vk_linux.h"

#if UI_LINUX_HAS_VULKAN
#include <dlfcn.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VK_UI_DEFINE(name) PFN_##name vk_ui_##name;
VK_UI_GLOBAL_FNS(VK_UI_DEFINE)
VK_UI_INSTANCE_FNS(VK_UI_DEFINE)
VK_UI_DEVICE_FNS(VK_UI_DEFINE)
#undef VK_UI_DEFINE

// Every window shares one instance, released with the last of them:
// NVIDIA's driver calls a null pointer when a window presents after
// another window's instance is gone.
static pthread_mutex_t g_vk_mu = PTHREAD_MUTEX_INITIALIZER;
static void *g_vk_lib;
static VkInstance g_vk_instance;
static uint32_t g_vk_refs;
static PFN_vkGetInstanceProcAddr g_vk_gipa;

float vk_ui_srgb_to_lin(uint8_t c) {
    float s = (float)c / 255.0f;
    return s <= 0.04045f ? s / 12.92f : powf((s + 0.055f) / 1.055f, 2.4f);
}

uint8_t vk_ui_lin_to_srgb_u8(float c) {
    if (!(c > 0.0f)) return 0u;
    if (c >= 1.0f) return 255u;
    float s = c <= 0.0031308f ? c * 12.92f
                              : 1.055f * powf(c, 1.0f / 2.4f) - 0.055f;
    if (!(s > 0.0f)) return 0u;
    if (s >= 1.0f) return 255u;
    return (uint8_t)roundf(s * 255.0f);
}

bool vk_ui_check(UiGpu *g, VkResult r) {
    if (r == VK_ERROR_DEVICE_LOST) g->lost = true;
    return r == VK_SUCCESS;
}

static bool has_extension(
    const VkExtensionProperties *ext, uint32_t n, const char *name) {
    for (uint32_t i = 0; i < n; i++) {
        if (strcmp(ext[i].extensionName, name) == 0) return true;
    }
    return false;
}

// Opens the loader and makes the instance, with the surface extensions the
// loader offers.
static bool open_instance_locked(void) {
    g_vk_lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!g_vk_lib) return false;
    g_vk_gipa = (PFN_vkGetInstanceProcAddr)dlsym(
        g_vk_lib, "vkGetInstanceProcAddr");
    if (!g_vk_gipa) return false;
#define VK_UI_LOAD(name)                                                      \
    vk_ui_##name = (PFN_##name)g_vk_gipa(NULL, #name);                        \
    if (!vk_ui_##name) return false;
    VK_UI_GLOBAL_FNS(VK_UI_LOAD)
#undef VK_UI_LOAD
    VkExtensionProperties ext[64];
    uint32_t n = 64;
    VkResult r = vk_ui_vkEnumerateInstanceExtensionProperties(NULL, &n, ext);
    if (r != VK_SUCCESS && r != VK_INCOMPLETE) n = 0;
    const char *want[3];
    uint32_t count = 0;
    if (has_extension(ext, n, VK_KHR_SURFACE_EXTENSION_NAME)) {
        want[count++] = VK_KHR_SURFACE_EXTENSION_NAME;
        if (has_extension(ext, n, VK_KHR_XCB_SURFACE_EXTENSION_NAME)) {
            want[count++] = VK_KHR_XCB_SURFACE_EXTENSION_NAME;
        }
        if (has_extension(ext, n, VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME)) {
            want[count++] = VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME;
        }
    }
    VkApplicationInfo app = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pEngineName = "blood-ui",
        .apiVersion = VK_API_VERSION_1_1,
    };
    VkInstanceCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &app,
        .enabledExtensionCount = count,
        .ppEnabledExtensionNames = want,
    };
    if (vk_ui_vkCreateInstance(&ci, NULL, &g_vk_instance) != VK_SUCCESS) {
        g_vk_instance = VK_NULL_HANDLE;
        return false;
    }
    // Surface and swapchain calls stay NULL where the loader lacks their
    // extension. Device calls go through the loader's own entry points,
    // which find each device's driver, so windows on two GPUs both work.
#define VK_UI_LOAD(name)                                                      \
    vk_ui_##name = (PFN_##name)g_vk_gipa(g_vk_instance, #name);
    VK_UI_INSTANCE_FNS(VK_UI_LOAD)
    VK_UI_DEVICE_FNS(VK_UI_LOAD)
#undef VK_UI_LOAD
    return vk_ui_vkDestroyInstance && vk_ui_vkCreateDevice &&
           vk_ui_vkEnumeratePhysicalDevices && vk_ui_vkQueueSubmit &&
           vk_ui_vkCreateGraphicsPipelines;
}

static void close_instance_locked(void) {
    if (g_vk_instance && vk_ui_vkDestroyInstance) {
        vk_ui_vkDestroyInstance(g_vk_instance, NULL);
    }
    g_vk_instance = VK_NULL_HANDLE;
    if (g_vk_lib) dlclose(g_vk_lib);
    g_vk_lib = NULL;
}

static VkInstance acquire_instance(void) {
    pthread_mutex_lock(&g_vk_mu);
    if (!g_vk_instance && !open_instance_locked()) close_instance_locked();
    VkInstance inst = g_vk_instance;
    if (inst) g_vk_refs++;
    pthread_mutex_unlock(&g_vk_mu);
    return inst;
}

static void release_instance(void) {
    pthread_mutex_lock(&g_vk_mu);
    if (g_vk_refs > 0u && --g_vk_refs == 0u) close_instance_locked();
    pthread_mutex_unlock(&g_vk_mu);
}

// Integrated GPUs first, as wgpu's low-power choice does.
static uint32_t device_rank(VkPhysicalDeviceType type) {
    switch (type) {
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return 1u;
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: return 2u;
    case VK_PHYSICAL_DEVICE_TYPE_OTHER: return 3u;
    case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: return 4u;
    default: return 5u;
    }
}

// The queue family that draws, and presents to the surface if there is one.
static bool pick_family(UiGpu *g, VkPhysicalDevice pd, uint32_t *out) {
    VkQueueFamilyProperties fam[16];
    uint32_t n = 16;
    vk_ui_vkGetPhysicalDeviceQueueFamilyProperties(pd, &n, fam);
    for (uint32_t i = 0; i < n; i++) {
        if (!(fam[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
        VkBool32 present = VK_TRUE;
        if (g->surface) {
            present = VK_FALSE;
            vk_ui_vkGetPhysicalDeviceSurfaceSupportKHR(
                pd, i, g->surface, &present);
        }
        if (present) {
            *out = i;
            return true;
        }
    }
    return false;
}

static bool pick_device(UiGpu *g) {
    VkPhysicalDevice pds[16];
    uint32_t n = 16;
    VkResult r = vk_ui_vkEnumeratePhysicalDevices(g_vk_instance, &n, pds);
    if (r != VK_SUCCESS && r != VK_INCOMPLETE) return false;
    uint32_t best_rank = UINT32_MAX;
    for (uint32_t i = 0; i < n; i++) {
        VkPhysicalDeviceProperties p;
        vk_ui_vkGetPhysicalDeviceProperties(pds[i], &p);
        uint32_t fam;
        if (p.apiVersion < VK_API_VERSION_1_1) continue;
        if (!pick_family(g, pds[i], &fam)) continue;
        uint32_t rank = device_rank(p.deviceType);
        if (rank >= best_rank) continue;
        best_rank = rank;
        g->phys = pds[i];
        g->queue_family = fam;
        uint32_t dim = p.limits.maxImageDimension2D;
        g->max_dim = dim < UI_MAX_IMAGE_DIM ? dim : UI_MAX_IMAGE_DIM;
        g->max_storage = p.limits.maxStorageBufferRange;
    }
    if (!g->phys) return false;
    vk_ui_vkGetPhysicalDeviceMemoryProperties(g->phys, &g->mem_props);
    return g->max_dim >= UI_ATLAS_DIM;
}

static bool make_device(UiGpu *g) {
    float prio = 1.0f;
    VkDeviceQueueCreateInfo qi = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = g->queue_family,
        .queueCount = 1,
        .pQueuePriorities = &prio,
    };
    const char *ext[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    VkDeviceCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .queueCreateInfoCount = 1,
        .pQueueCreateInfos = &qi,
        .enabledExtensionCount = g->headless ? 0u : 1u,
        .ppEnabledExtensionNames = ext,
    };
    if (vk_ui_vkCreateDevice(g->phys, &ci, NULL, &g->device) != VK_SUCCESS) {
        g->device = VK_NULL_HANDLE;
        return false;
    }
    if (!g->headless && !vk_ui_vkCreateSwapchainKHR) return false;
    vk_ui_vkGetDeviceQueue(g->device, g->queue_family, 0, &g->queue);
    return true;
}

static uint32_t memory_type(
    const UiGpu *g, uint32_t bits, VkMemoryPropertyFlags want) {
    for (uint32_t i = 0; i < g->mem_props.memoryTypeCount; i++) {
        VkMemoryPropertyFlags f = g->mem_props.memoryTypes[i].propertyFlags;
        if ((bits & (1u << i)) && (f & want) == want) return i;
    }
    return UINT32_MAX;
}

static bool alloc_memory(
    UiGpu *g, VkMemoryRequirements req, VkMemoryPropertyFlags want,
    VkDeviceMemory *out) {
    uint32_t type = memory_type(g, req.memoryTypeBits, want);
    if (type == UINT32_MAX) return false;
    VkMemoryAllocateInfo ai = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = req.size,
        .memoryTypeIndex = type,
    };
    return vk_ui_check(g, vk_ui_vkAllocateMemory(g->device, &ai, NULL, out));
}

bool vk_ui_make_buffer(
    UiGpu *g, VkUiBuffer *b, VkBufferUsageFlags usage, VkDeviceSize size) {
    memset(b, 0, sizeof(*b));
    VkBufferCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = size,
        .usage = usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    };
    if (!vk_ui_check(g, vk_ui_vkCreateBuffer(g->device, &ci, NULL, &b->buf)))
        return false;
    VkMemoryRequirements req;
    vk_ui_vkGetBufferMemoryRequirements(g->device, b->buf, &req);
    VkMemoryPropertyFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                 VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    bool ok = alloc_memory(g, req, want, &b->mem) &&
              vk_ui_check(g, vk_ui_vkBindBufferMemory(
                                 g->device, b->buf, b->mem, 0)) &&
              vk_ui_check(g, vk_ui_vkMapMemory(
                                 g->device, b->mem, 0, size, 0, &b->map));
    b->size = size;
    if (!ok) vk_ui_drop_buffer(g, b);
    return ok;
}

void vk_ui_drop_buffer(UiGpu *g, VkUiBuffer *b) {
    if (b->buf) vk_ui_vkDestroyBuffer(g->device, b->buf, NULL);
    if (b->mem) vk_ui_vkFreeMemory(g->device, b->mem, NULL);
    memset(b, 0, sizeof(*b));
}

bool vk_ui_make_image(
    UiGpu *g, VkUiImage *im, VkFormat fmt, uint32_t w, uint32_t h,
    VkImageUsageFlags usage) {
    memset(im, 0, sizeof(*im));
    VkImageCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = fmt,
        .extent = { w, h, 1 },
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = usage,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
    if (!vk_ui_check(g, vk_ui_vkCreateImage(g->device, &ci, NULL, &im->img)))
        return false;
    VkMemoryRequirements req;
    vk_ui_vkGetImageMemoryRequirements(g->device, im->img, &req);
    VkImageViewCreateInfo vi = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = im->img,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = fmt,
        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
    };
    return alloc_memory(g, req, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                        &im->mem) &&
           vk_ui_check(g, vk_ui_vkBindImageMemory(
                              g->device, im->img, im->mem, 0)) &&
           vk_ui_check(g, vk_ui_vkCreateImageView(
                              g->device, &vi, NULL, &im->view));
}

void vk_ui_drop_image(UiGpu *g, VkUiImage *im) {
    if (im->set) {
        vk_ui_vkFreeDescriptorSets(g->device, g->image_pool, 1, &im->set);
    }
    if (im->view) vk_ui_vkDestroyImageView(g->device, im->view, NULL);
    if (im->img) vk_ui_vkDestroyImage(g->device, im->img, NULL);
    if (im->mem) vk_ui_vkFreeMemory(g->device, im->mem, NULL);
    memset(im, 0, sizeof(*im));
}

void vk_ui_image_barrier(
    VkCommandBuffer cmd, VkImage img, VkImageLayout from, VkImageLayout to,
    VkAccessFlags src_access, VkAccessFlags dst_access,
    VkPipelineStageFlags src_stage, VkPipelineStageFlags dst_stage) {
    VkImageMemoryBarrier b = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = src_access,
        .dstAccessMask = dst_access,
        .oldLayout = from,
        .newLayout = to,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = img,
        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
    };
    vk_ui_vkCmdPipelineBarrier(
        cmd, src_stage, dst_stage, 0, 0, NULL, 0, NULL, 1, &b);
}

// Waits for the last submitted frame, so its buffers can be written again.
void vk_ui_wait_frame(UiGpu *g) {
    if (!g->frame_pending) return;
    vk_ui_check(g, vk_ui_vkWaitForFences(
                       g->device, 1, &g->frame_fence, VK_TRUE, UINT64_MAX));
    g->frame_pending = false;
}

static bool begin_once(UiGpu *g) {
    vk_ui_wait_frame(g);
    VkCommandBufferBeginInfo bi = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    return !g->lost &&
           vk_ui_check(g, vk_ui_vkBeginCommandBuffer(g->cmd, &bi));
}

// Submits what begin_once recorded and waits for it.
static bool submit_once(UiGpu *g) {
    if (!vk_ui_check(g, vk_ui_vkEndCommandBuffer(g->cmd))) return false;
    VkSubmitInfo si = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1,
        .pCommandBuffers = &g->cmd,
    };
    if (!vk_ui_check(g, vk_ui_vkResetFences(g->device, 1, &g->frame_fence)))
        return false;
    if (!vk_ui_check(g, vk_ui_vkQueueSubmit(
                            g->queue, 1, &si, g->frame_fence)))
        return false;
    g->frame_pending = true;
    vk_ui_wait_frame(g);
    return !g->lost;
}

// Copies tight rows from a mapped buffer into a whole image, which is then
// read by fragment shaders.
bool vk_ui_fill_image(
    UiGpu *g, VkImage img, const VkUiBuffer *src, uint32_t row_px,
    uint32_t w, uint32_t h) {
    if (!begin_once(g)) return false;
    vk_ui_image_barrier(
        g->cmd, img, VK_IMAGE_LAYOUT_UNDEFINED,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
        VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkBufferImageCopy copy = {
        .bufferRowLength = row_px,
        .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
        .imageExtent = { w, h, 1 },
    };
    vk_ui_vkCmdCopyBufferToImage(
        g->cmd, src->buf, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
        &copy);
    vk_ui_image_barrier(
        g->cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    return submit_once(g);
}

static bool make_commands(UiGpu *g) {
    VkCommandPoolCreateInfo pi = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = g->queue_family,
    };
    if (!vk_ui_check(g, vk_ui_vkCreateCommandPool(
                            g->device, &pi, NULL, &g->pool)))
        return false;
    VkCommandBufferAllocateInfo ai = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = g->pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    VkFenceCreateInfo fi = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    VkSemaphoreCreateInfo si = {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO
    };
    return vk_ui_check(g, vk_ui_vkAllocateCommandBuffers(
                              g->device, &ai, &g->cmd)) &&
           vk_ui_check(g, vk_ui_vkCreateFence(
                              g->device, &fi, NULL, &g->frame_fence)) &&
           vk_ui_check(g, vk_ui_vkCreateSemaphore(
                              g->device, &si, NULL, &g->acquired));
}

static bool is_srgb(VkFormat f) {
    return f == VK_FORMAT_B8G8R8A8_SRGB || f == VK_FORMAT_R8G8B8A8_SRGB;
}

// An sRGB swapchain format, and the alpha modes an opaque window and a
// translucent panel present with.
static bool choose_surface_format(UiGpu *g, UiSurfaceKind kind) {
    VkSurfaceFormatKHR fmts[64];
    uint32_t n = 64;
    VkResult r = vk_ui_vkGetPhysicalDeviceSurfaceFormatsKHR(
        g->phys, g->surface, &n, fmts);
    if ((r != VK_SUCCESS && r != VK_INCOMPLETE) || n == 0) return false;
    g->format = fmts[0].format;
    for (uint32_t i = 0; i < n; i++) {
        if (is_srgb(fmts[i].format) &&
            fmts[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            g->format = fmts[i].format;
            break;
        }
    }
    VkSurfaceCapabilitiesKHR caps;
    if (!vk_ui_check(g, vk_ui_vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
                            g->phys, g->surface, &caps)))
        return false;
    VkCompositeAlphaFlagsKHR have = caps.supportedCompositeAlpha;
    g->alpha_mode = (have & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)
                        ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
                        : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    if (!(have & g->alpha_mode)) {
        g->alpha_mode = (VkCompositeAlphaFlagBitsKHR)(have & (~have + 1u));
    }
    // Vulkan on X11 often offers only Opaque and Inherit. Inherit lets the
    // compositor use the ARGB visual's premultiplied pixels.
    g->panel_alpha_mode = 0;
    if (have & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR) {
        g->panel_alpha_mode = VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR;
    } else if (kind == UI_SURFACE_XCB &&
               (have & VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR)) {
        g->panel_alpha_mode = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    }
    return true;
}

static void drop_swapchain_views(UiGpu *g) {
    for (uint32_t i = 0; i < g->swap_count; i++) {
        if (g->swap_fb[i]) {
            vk_ui_vkDestroyFramebuffer(g->device, g->swap_fb[i], NULL);
        }
        if (g->swap_view[i]) {
            vk_ui_vkDestroyImageView(g->device, g->swap_view[i], NULL);
        }
        if (g->rendered[i]) {
            vk_ui_vkDestroySemaphore(g->device, g->rendered[i], NULL);
        }
        g->swap_fb[i] = VK_NULL_HANDLE;
        g->swap_view[i] = VK_NULL_HANDLE;
        g->rendered[i] = VK_NULL_HANDLE;
    }
    g->swap_count = 0;
}

static VkFramebuffer make_framebuffer(UiGpu *g, VkImageView view) {
    VkFramebufferCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
        .renderPass = g->pass,
        .attachmentCount = 1,
        .pAttachments = &view,
        .width = g->px_w,
        .height = g->px_h,
        .layers = 1,
    };
    VkFramebuffer out = VK_NULL_HANDLE;
    vk_ui_check(g, vk_ui_vkCreateFramebuffer(g->device, &ci, NULL, &out));
    return out;
}

static bool make_swap_views(UiGpu *g) {
    VkSemaphoreCreateInfo si = {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO
    };
    uint32_t n = VK_UI_MAX_SWAP;
    VkResult r = vk_ui_vkGetSwapchainImagesKHR(
        g->device, g->swapchain, &n, g->swap_img);
    if (r != VK_SUCCESS && r != VK_INCOMPLETE) return false;
    g->swap_count = n;
    for (uint32_t i = 0; i < n; i++) {
        VkImageViewCreateInfo vi = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = g->swap_img[i],
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = g->format,
            .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
        };
        if (!vk_ui_check(g, vk_ui_vkCreateImageView(
                                g->device, &vi, NULL, &g->swap_view[i])) ||
            !vk_ui_check(g, vk_ui_vkCreateSemaphore(
                                g->device, &si, NULL, &g->rendered[i])))
            return false;
        g->swap_fb[i] = make_framebuffer(g, g->swap_view[i]);
        if (!g->swap_fb[i]) return false;
    }
    return true;
}

static uint32_t clamp_u32(uint32_t v, uint32_t lo, uint32_t hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static bool make_swapchain(UiGpu *g) {
    VkSurfaceCapabilitiesKHR caps;
    if (!vk_ui_check(g, vk_ui_vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
                            g->phys, g->surface, &caps)))
        return false;
    if (caps.currentExtent.width != UINT32_MAX) {
        g->px_w = caps.currentExtent.width;
        g->px_h = caps.currentExtent.height;
    }
    g->px_w = clamp_u32(g->px_w, caps.minImageExtent.width,
                        caps.maxImageExtent.width);
    g->px_h = clamp_u32(g->px_h, caps.minImageExtent.height,
                        caps.maxImageExtent.height);
    if (g->px_w == 0u || g->px_h == 0u) return false;
    uint32_t count = caps.minImageCount > 3u ? caps.minImageCount : 3u;
    if (caps.maxImageCount && count > caps.maxImageCount) {
        count = caps.maxImageCount;
    }
    VkSwapchainKHR old = g->swapchain;
    VkSwapchainCreateInfoKHR ci = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
        .surface = g->surface,
        .minImageCount = count,
        .imageFormat = g->format,
        .imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR,
        .imageExtent = { g->px_w, g->px_h },
        .imageArrayLayers = 1,
        .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
        .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR,
        .compositeAlpha = g->alpha_mode,
        .presentMode = VK_PRESENT_MODE_FIFO_KHR,
        .clipped = VK_TRUE,
        .oldSwapchain = old,
    };
    if (!(caps.supportedTransforms & ci.preTransform)) {
        ci.preTransform = caps.currentTransform;
    }
    VkResult r = vk_ui_vkCreateSwapchainKHR(
        g->device, &ci, NULL, &g->swapchain);
    if (old) vk_ui_vkDestroySwapchainKHR(g->device, old, NULL);
    if (!vk_ui_check(g, r)) {
        g->swapchain = VK_NULL_HANDLE;
        return false;
    }
    return make_swap_views(g);
}

static bool make_target(UiGpu *g) {
    if (g->target_fb) {
        vk_ui_vkDestroyFramebuffer(g->device, g->target_fb, NULL);
    }
    g->target_fb = VK_NULL_HANDLE;
    vk_ui_drop_image(g, &g->target);
    VkImageUsageFlags use = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                            VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                            VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                            VK_IMAGE_USAGE_SAMPLED_BIT;
    if (!vk_ui_make_image(g, &g->target, g->format, g->px_w, g->px_h, use)) {
        vk_ui_drop_image(g, &g->target);
        return false;
    }
    g->target_fb = make_framebuffer(g, g->target.view);
    return g->target_fb != VK_NULL_HANDLE;
}

static uint32_t target_size(
    uint32_t pt, float scale, uint32_t asked_px, uint32_t max_dim) {
    if (asked_px > 0u) return asked_px > max_dim ? max_dim : asked_px;
    float f = roundf((float)pt * scale);
    if (!(f >= 1.0f)) return 1u;
    return f > (float)max_dim ? max_dim : (uint32_t)f;
}

// Sizes the swapchain (windowed) or the offscreen target (headless) to the
// window in pixels.
bool vk_ui_configure(UiGpu *g) {
    if (g->lost) return false;
    uint32_t pw = target_size(
        g->width_pt, g->scale, g->target_px_w, g->max_dim);
    uint32_t ph = target_size(
        g->height_pt, g->scale, g->target_px_h, g->max_dim);
    if (g->headless && g->target.img && g->px_w == pw && g->px_h == ph) {
        return true;
    }
    if (!g->headless && g->surface_ok) return true;
    // A presented image may still wait on its semaphore: let it finish.
    if (g->headless) {
        vk_ui_wait_frame(g);
    } else {
        vk_ui_check(g, vk_ui_vkDeviceWaitIdle(g->device));
        g->frame_pending = false;
    }
    g->px_w = pw;
    g->px_h = ph;
    if (g->headless) return make_target(g);
    drop_swapchain_views(g);
    g->surface_ok = make_swapchain(g);
    return g->surface_ok;
}

static bool make_surface(UiGpu *g, const UiSurface *surf) {
    VkResult r = VK_ERROR_INITIALIZATION_FAILED;
    if (surf->kind == UI_SURFACE_WAYLAND && surf->display &&
        surf->wl_surface && vk_ui_vkCreateWaylandSurfaceKHR) {
        VkWaylandSurfaceCreateInfoKHR ci = {
            .sType = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR,
            .display = surf->display,
            .surface = surf->wl_surface,
        };
        r = vk_ui_vkCreateWaylandSurfaceKHR(
            g_vk_instance, &ci, NULL, &g->surface);
    } else if (surf->kind == UI_SURFACE_XCB && surf->display &&
               surf->xcb_window != 0u && vk_ui_vkCreateXcbSurfaceKHR) {
        VkXcbSurfaceCreateInfoKHR ci = {
            .sType = VK_STRUCTURE_TYPE_XCB_SURFACE_CREATE_INFO_KHR,
            .connection = surf->display,
            .window = surf->xcb_window,
        };
        r = vk_ui_vkCreateXcbSurfaceKHR(
            g_vk_instance, &ci, NULL, &g->surface);
    }
    if (r == VK_SUCCESS) return true;
    g->surface = VK_NULL_HANDLE;
    fprintf(stderr, "ui vulkan: no surface for the window (kind=%d)\n",
            (int)surf->kind);
    return false;
}

UiGpu *ui_gpu_create(
    const UiSurface *surf, uint32_t width_pt, uint32_t height_pt,
    float scale) {
    UiGpu *g = calloc(1, sizeof(UiGpu));
    if (!g) return NULL;
    g->width_pt = width_pt > 0 ? width_pt : 1u;
    g->height_pt = height_pt > 0 ? height_pt : 1u;
    g->scale = (isfinite(scale) && scale >= 0.25f) ? scale : 1.0f;
    g->headless = !surf || surf->kind == UI_SURFACE_HEADLESS;
    g->format = VK_FORMAT_B8G8R8A8_SRGB;
    if (!acquire_instance()) {
        fprintf(stderr, "ui vulkan: no Vulkan driver; install one and "
                        "its loader (libvulkan.so.1)\n");
        free(g);
        return NULL;
    }
    bool ok = (g->headless || make_surface(g, surf)) && pick_device(g) &&
              make_device(g) &&
              (g->headless || choose_surface_format(g, surf->kind));
    g->text = ok ? ui_text_create(g->scale) : NULL;
    // Windowed targets are configured on first render, after the shell has
    // chosen the compositing mode. Headless readback needs its target now.
    ok = ok && g->text && make_commands(g) && vk_ui_make_pipelines(g) &&
         vk_ui_make_resources(g) && (!g->headless || vk_ui_configure(g));
    if (!ok) {
        fprintf(stderr, "ui vulkan: could not build the renderer\n");
        ui_gpu_destroy(g);
        return NULL;
    }
    return g;
}

void ui_gpu_enable_transparency(UiGpu *g) {
    if (!g || !g->panel_alpha_mode) return;
    g->transparent = true;
    if (g->alpha_mode != g->panel_alpha_mode) {
        g->alpha_mode = g->panel_alpha_mode;
        // A resize may have made the swapchain already: the next frame
        // makes it again.
        g->surface_ok = false;
    }
}

void ui_gpu_set_theme(UiGpu *g, bool light) {
    if (g) g->theme_light = light;
}

uint32_t ui_gpu_max_dim(const UiGpu *g) {
    return g ? g->max_dim : UI_MAX_IMAGE_DIM;
}

void ui_gpu_resize_px(
    UiGpu *g, uint32_t width_pt, uint32_t height_pt, uint32_t px_w,
    uint32_t px_h, float scale) {
    if (!g) return;
    uint32_t next_w = width_pt > 0 ? width_pt : g->width_pt;
    uint32_t next_h = height_pt > 0 ? height_pt : g->height_pt;
    uint32_t next_pw = px_w > g->max_dim ? g->max_dim : px_w;
    uint32_t next_ph = px_h > g->max_dim ? g->max_dim : px_h;
    float next_sc = (isfinite(scale) && scale >= 0.25f) ? scale : g->scale;
    bool ready = g->headless ? g->target.img != VK_NULL_HANDLE
                             : g->surface_ok;
    if (next_w == g->width_pt && next_h == g->height_pt &&
        next_pw == g->target_px_w && next_ph == g->target_px_h &&
        next_sc == g->scale && ready)
        return;
    g->width_pt = next_w;
    g->height_pt = next_h;
    g->target_px_w = next_pw;
    g->target_px_h = next_ph;
    if (next_sc != g->scale) {
        g->scale = next_sc;
        ui_text_set_scale(g->text, next_sc);
    }
    g->surface_ok = false;
    // Windowed surfaces are made again once, in ui_gpu_render_scene, so a
    // burst of resizes makes one swapchain.
    if (g->headless) vk_ui_configure(g);
}

void ui_gpu_resize(
    UiGpu *g, uint32_t width_pt, uint32_t height_pt, float scale) {
    ui_gpu_resize_px(g, width_pt, height_pt, 0u, 0u, scale);
}

void ui_gpu_retire_swapchain(UiGpu *g) {
    if (g) g->surface_ok = false;
}

bool ui_gpu_register_face(
    UiGpu *g, uint32_t face, const uint8_t *spec, uint64_t spec_len,
    uint32_t weight) {
    if (!g) return false;
    bool ok = ui_text_register_face(g->text, face, spec, spec_len, weight);
    ui_linux_measure_note_face(g->text, face, spec, spec_len, weight, ok);
    return ok;
}

// External slots are disjoint from persistent still images.
uint32_t vk_ui_image_index(uint32_t id) {
    uint32_t slot = id & ~UI_IMAGE_EXTERNAL;
    if ((id & UI_IMAGE_EXTERNAL) && slot && slot <= UI_MAX_EXTERNAL) {
        return UI_MAX_IMAGES + slot - 1;
    }
    return id && id <= UI_MAX_IMAGES ? id - 1 : UINT32_MAX;
}

static uint32_t free_image_slot(const UiGpu *g) {
    for (uint32_t i = 0; i < UI_MAX_IMAGES; i++) {
        if (!g->images[i].img) return i;
    }
    return UINT32_MAX;
}

uint32_t ui_gpu_upload_image(
    UiGpu *g, uint32_t image, const uint8_t *rgba, uint64_t len, uint32_t w,
    uint32_t h) {
    if (!g || !g->device || g->lost || !rgba || w == 0 || h == 0 ||
        w > g->max_dim || h > g->max_dim)
        return 0;
    uint64_t bytes = (uint64_t)w * h * 4u;
    if (bytes > len) return 0;
    uint32_t slot = image ? vk_ui_image_index(image) : free_image_slot(g);
    if (slot == UINT32_MAX) return 0;
    VkUiBuffer stage;
    if (!vk_ui_make_buffer(g, &stage, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                           bytes))
        return 0;
    memcpy(stage.map, rgba, (size_t)bytes);
    VkUiImage im;
    VkImageUsageFlags use = VK_IMAGE_USAGE_SAMPLED_BIT |
                            VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    bool ok = vk_ui_make_image(g, &im, VK_FORMAT_R8G8B8A8_SRGB, w, h, use) &&
              vk_ui_fill_image(g, im.img, &stage, w, w, h);
    vk_ui_drop_buffer(g, &stage);
    im.set = ok ? vk_ui_alloc_set(g, g->image_pool, g->image_dsl) : NULL;
    if (!im.set) {
        vk_ui_drop_image(g, &im);
        return 0;
    }
    vk_ui_write_image_desc(g, im.set, 0, im.view, g->linear);
    // fill_image waited for every frame, so the old image is free.
    vk_ui_drop_image(g, &g->images[slot]);
    g->images[slot] = im;
    return image ? image : slot + 1;
}

void ui_gpu_release_image(UiGpu *g, uint32_t image) {
    uint32_t slot = vk_ui_image_index(image);
    if (!g || slot == UINT32_MAX || !g->images[slot].img) return;
    vk_ui_wait_frame(g);
    vk_ui_drop_image(g, &g->images[slot]);
}

void ui_gpu_set_icon_run_prefix(UiGpu *g, uint32_t count) {
    if (g) g->icon_run_prefix = count;
}

UiText *ui_gpu_text(UiGpu *g) {
    return g ? g->text : NULL;
}

static void drop_instances(UiGpu *g, VkUiInstances *in) {
    vk_ui_drop_buffer(g, &in->gpu);
    free(in->cpu);
    in->cpu = NULL;
}

static void drop_device_objects(UiGpu *g) {
    VkDevice d = g->device;
    for (uint32_t i = 0; i < VK_UI_IMAGE_SLOTS; i++) {
        vk_ui_drop_image(g, &g->images[i]);
    }
    vk_ui_drop_image(g, &g->atlas);
    vk_ui_drop_image(g, &g->color_atlas);
    vk_ui_drop_image(g, &g->target);
    if (g->target_fb) vk_ui_vkDestroyFramebuffer(d, g->target_fb, NULL);
    drop_swapchain_views(g);
    if (g->swapchain) vk_ui_vkDestroySwapchainKHR(d, g->swapchain, NULL);
    VkUiBuffer *bufs[] = {
        &g->uni, &g->target_px, &g->glyph_buf, &g->clip_buf,
        &g->atlas_stage, &g->color_stage, &g->readback,
    };
    for (size_t i = 0; i < sizeof(bufs) / sizeof(bufs[0]); i++) {
        vk_ui_drop_buffer(g, bufs[i]);
    }
    drop_instances(g, &g->quads);
    drop_instances(g, &g->tris);
    drop_instances(g, &g->strokes);
    drop_instances(g, &g->imgs);
    for (uint32_t i = 0; i < VK_UI_PSO_COUNT; i++) {
        if (g->pso[i]) vk_ui_vkDestroyPipeline(d, g->pso[i], NULL);
    }
    if (g->nearest) vk_ui_vkDestroySampler(d, g->nearest, NULL);
    if (g->linear) vk_ui_vkDestroySampler(d, g->linear, NULL);
    if (g->frame_pool) vk_ui_vkDestroyDescriptorPool(d, g->frame_pool, NULL);
    if (g->image_pool) vk_ui_vkDestroyDescriptorPool(d, g->image_pool, NULL);
    if (g->pass) vk_ui_vkDestroyRenderPass(d, g->pass, NULL);
    if (g->frame_pl) vk_ui_vkDestroyPipelineLayout(d, g->frame_pl, NULL);
    if (g->image_pl) vk_ui_vkDestroyPipelineLayout(d, g->image_pl, NULL);
    if (g->frame_dsl) {
        vk_ui_vkDestroyDescriptorSetLayout(d, g->frame_dsl, NULL);
    }
    if (g->image_dsl) {
        vk_ui_vkDestroyDescriptorSetLayout(d, g->image_dsl, NULL);
    }
    if (g->shader) vk_ui_vkDestroyShaderModule(d, g->shader, NULL);
    if (g->acquired) vk_ui_vkDestroySemaphore(d, g->acquired, NULL);
    if (g->frame_fence) vk_ui_vkDestroyFence(d, g->frame_fence, NULL);
    if (g->pool) vk_ui_vkDestroyCommandPool(d, g->pool, NULL);
    vk_ui_vkDestroyDevice(d, NULL);
}

void ui_gpu_destroy(UiGpu *g) {
    if (!g) return;
    // Every submitted frame finishes before its buffers and images go.
    if (g->device) {
        vk_ui_vkDeviceWaitIdle(g->device);
        drop_device_objects(g);
    }
    if (g->surface) {
        vk_ui_vkDestroySurfaceKHR(g_vk_instance, g->surface, NULL);
    }
    ui_linux_measure_forget_text(g->text);
    ui_text_destroy(g->text);
    free(g->glyphs);
    free(g->clips);
    free(g);
    release_instance();
}

bool ui_gpu_post_next(UiGpu *g, UiLinuxPostPass fn, void *ctx) {
    if (!g || !g->headless) return false;
    g->post_next = fn;
    g->post_ctx = fn ? ctx : NULL;
    return true;
}
#endif
