// Venule's Vulkan renderer for Blood's ui on Linux, in place of wgpu.
// vk_linux.c makes the device, the swapchain and the pipelines;
// vk_frame_linux.c draws a frame and reads it back. Both run
// shaders.wgsl.inc, compiled once to SPIR-V by tools/wgsl2spv, so a frame
// draws the same pixels it did through wgpu. libvulkan.so.1 is opened at
// run time, so the program links against no GPU library.
#pragma once
#include "ui_linux.h"

#if UI_LINUX_HAS_VULKAN
#define VK_NO_PROTOTYPES
#include "../ui_clips.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <vulkan/vulkan.h>
#include <xcb/xcb.h>
#include <vulkan/vulkan_xcb.h>
#include <wayland-client.h>
#include <vulkan/vulkan_wayland.h>

// Instances each buffer starts with; reserve_frame grows it for more.
#define VK_UI_QUADS 4096u
#define VK_UI_TRIS 4096u
#define VK_UI_STROKES 4096u
#define VK_UI_IMAGE_INSTS 1024u
#define VK_UI_GLYPHS 32768u
#define VK_UI_CLIPS 16384u
_Static_assert(VK_UI_CLIPS == UI_CLIP_CAP, "clip slots match ui_clips.h");
// Image ids are 1..UI_MAX_IMAGES, then the external slots.
#define VK_UI_IMAGE_SLOTS (UI_MAX_IMAGES + UI_MAX_EXTERNAL)
// Swapchain images kept at most.
#define VK_UI_MAX_SWAP 8u

// Every Vulkan call the renderer makes, loaded from libvulkan.so.1.
#define VK_UI_GLOBAL_FNS(X)                                                   \
    X(vkCreateInstance)                                                       \
    X(vkEnumerateInstanceExtensionProperties)

#define VK_UI_INSTANCE_FNS(X)                                                 \
    X(vkDestroyInstance)                                                      \
    X(vkEnumeratePhysicalDevices)                                             \
    X(vkGetPhysicalDeviceProperties)                                          \
    X(vkGetPhysicalDeviceQueueFamilyProperties)                               \
    X(vkGetPhysicalDeviceMemoryProperties)                                    \
    X(vkEnumerateDeviceExtensionProperties)                                   \
    X(vkCreateDevice)                                                         \
    X(vkDestroySurfaceKHR)                                                    \
    X(vkGetPhysicalDeviceSurfaceSupportKHR)                                   \
    X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR)                              \
    X(vkGetPhysicalDeviceSurfaceFormatsKHR)                                   \
    X(vkCreateXcbSurfaceKHR)                                                  \
    X(vkCreateWaylandSurfaceKHR)

#define VK_UI_DEVICE_FNS(X)                                                   \
    X(vkDestroyDevice)                                                        \
    X(vkGetDeviceQueue)                                                       \
    X(vkDeviceWaitIdle)                                                       \
    X(vkCreateBuffer)                                                         \
    X(vkDestroyBuffer)                                                        \
    X(vkGetBufferMemoryRequirements)                                          \
    X(vkAllocateMemory)                                                       \
    X(vkFreeMemory)                                                           \
    X(vkBindBufferMemory)                                                     \
    X(vkMapMemory)                                                            \
    X(vkCreateImage)                                                          \
    X(vkDestroyImage)                                                         \
    X(vkGetImageMemoryRequirements)                                           \
    X(vkBindImageMemory)                                                      \
    X(vkCreateImageView)                                                      \
    X(vkDestroyImageView)                                                     \
    X(vkCreateSampler)                                                        \
    X(vkDestroySampler)                                                       \
    X(vkCreateShaderModule)                                                   \
    X(vkDestroyShaderModule)                                                  \
    X(vkCreateDescriptorSetLayout)                                            \
    X(vkDestroyDescriptorSetLayout)                                           \
    X(vkCreatePipelineLayout)                                                 \
    X(vkDestroyPipelineLayout)                                                \
    X(vkCreateGraphicsPipelines)                                              \
    X(vkDestroyPipeline)                                                      \
    X(vkCreateDescriptorPool)                                                 \
    X(vkDestroyDescriptorPool)                                                \
    X(vkAllocateDescriptorSets)                                               \
    X(vkFreeDescriptorSets)                                                   \
    X(vkUpdateDescriptorSets)                                                 \
    X(vkCreateRenderPass)                                                     \
    X(vkDestroyRenderPass)                                                    \
    X(vkCreateFramebuffer)                                                    \
    X(vkDestroyFramebuffer)                                                   \
    X(vkCreateCommandPool)                                                    \
    X(vkDestroyCommandPool)                                                   \
    X(vkAllocateCommandBuffers)                                               \
    X(vkFreeCommandBuffers)                                                   \
    X(vkBeginCommandBuffer)                                                   \
    X(vkEndCommandBuffer)                                                     \
    X(vkCreateFence)                                                          \
    X(vkDestroyFence)                                                         \
    X(vkWaitForFences)                                                        \
    X(vkResetFences)                                                          \
    X(vkCreateSemaphore)                                                      \
    X(vkDestroySemaphore)                                                     \
    X(vkQueueSubmit)                                                          \
    X(vkCmdPipelineBarrier)                                                   \
    X(vkCmdCopyBufferToImage)                                                 \
    X(vkCmdCopyImageToBuffer)                                                 \
    X(vkCmdBeginRenderPass)                                                   \
    X(vkCmdEndRenderPass)                                                     \
    X(vkCmdBindPipeline)                                                      \
    X(vkCmdBindDescriptorSets)                                                \
    X(vkCmdSetViewport)                                                       \
    X(vkCmdSetScissor)                                                        \
    X(vkCmdDraw)                                                              \
    X(vkCreateSwapchainKHR)                                                   \
    X(vkDestroySwapchainKHR)                                                  \
    X(vkGetSwapchainImagesKHR)                                                \
    X(vkAcquireNextImageKHR)                                                  \
    X(vkQueuePresentKHR)

#define VK_UI_DECLARE(name) extern PFN_##name vk_ui_##name;
VK_UI_GLOBAL_FNS(VK_UI_DECLARE)
VK_UI_INSTANCE_FNS(VK_UI_DECLARE)
VK_UI_DEVICE_FNS(VK_UI_DECLARE)
#undef VK_UI_DECLARE

// A buffer with its own memory, mapped for as long as it lives.
typedef struct {
    VkBuffer buf;
    VkDeviceMemory mem;
    void *map;
    VkDeviceSize size;
} VkUiBuffer;

// An image with its own memory and a view of the whole of it.
typedef struct {
    VkImage img;
    VkDeviceMemory mem;
    VkImageView view;
    VkDescriptorSet set;
} VkUiImage;

// One storage buffer of instances and its CPU copy.
typedef struct {
    VkUiBuffer gpu;
    void *cpu;
    uint32_t cap;
    uint32_t stride;
    uint32_t binding;
} VkUiInstances;

// The pipelines, in the order of their entry points in shaders.wgsl.inc.
enum {
    VK_UI_PSO_QUAD,
    VK_UI_PSO_VIBRANCY,
    VK_UI_PSO_GLYPH,
    VK_UI_PSO_STROKE,
    VK_UI_PSO_IMAGE,
    VK_UI_PSO_TRI,
    VK_UI_PSO_COLOR_GLYPH,
    VK_UI_PSO_COUNT,
};

struct UiGpu {
    UiLinuxPostPass post_next;
    void *post_ctx;
    VkSurfaceKHR surface;
    VkPhysicalDevice phys;
    VkPhysicalDeviceMemoryProperties mem_props;
    VkDevice device;
    VkQueue queue;
    uint32_t queue_family;
    VkCommandPool pool;
    VkCommandBuffer cmd;
    VkFence frame_fence;
    bool frame_pending;
    VkSemaphore acquired;
    VkShaderModule shader;
    VkDescriptorSetLayout frame_dsl;
    VkDescriptorSetLayout image_dsl;
    VkPipelineLayout frame_pl;
    VkPipelineLayout image_pl;
    VkRenderPass pass;
    VkPipeline pso[VK_UI_PSO_COUNT];
    VkDescriptorPool frame_pool;
    VkDescriptorPool image_pool;
    VkDescriptorSet frame_set;
    VkSampler nearest;
    VkSampler linear;
    VkUiBuffer uni;
    VkUiBuffer target_px;
    VkUiBuffer glyph_buf;
    VkUiBuffer clip_buf;
    VkUiBuffer atlas_stage;
    VkUiBuffer readback;
    VkUiImage atlas;
    // Colour emoji, made with the first one a frame draws.
    VkUiImage color_atlas;
    VkUiBuffer color_stage;
    bool color_atlas_failed;
    VkUiInstances quads, tris, strokes, imgs;
    VkUiImage images[VK_UI_IMAGE_SLOTS];
    // Headless: the offscreen target every frame draws into.
    VkUiImage target;
    VkFramebuffer target_fb;
    // Windowed: the swapchain, its views, framebuffers and semaphores.
    VkSwapchainKHR swapchain;
    uint32_t swap_count;
    VkImage swap_img[VK_UI_MAX_SWAP];
    VkImageView swap_view[VK_UI_MAX_SWAP];
    VkFramebuffer swap_fb[VK_UI_MAX_SWAP];
    VkSemaphore rendered[VK_UI_MAX_SWAP];
    VkFormat format;
    VkCompositeAlphaFlagBitsKHR alpha_mode;
    VkCompositeAlphaFlagBitsKHR panel_alpha_mode;
    bool transparent;
    bool surface_ok;
    bool headless;
    bool theme_light;
    bool lost;
    bool short_reported;
    uint32_t width_pt, height_pt;
    // The size in pixels that the shell asks for; 0 = points * scale.
    uint32_t target_px_w, target_px_h;
    uint32_t px_w, px_h;
    float scale;
    uint32_t frame_ix;
    uint32_t max_dim;
    VkDeviceSize max_storage;
    UiText *text;
    GlyphInst *glyphs;
    ClipRect *clips;
    uint32_t prev_clip_count;
    uint32_t icon_run_prefix;
};

// vk_linux.c, for the other vk_*_linux.c.
bool vk_ui_check(UiGpu *g, VkResult r);
bool vk_ui_make_image(
    UiGpu *g, VkUiImage *im, VkFormat fmt, uint32_t w, uint32_t h,
    VkImageUsageFlags usage);
bool vk_ui_fill_image(
    UiGpu *g, VkImage img, const VkUiBuffer *src, uint32_t row_px,
    uint32_t w, uint32_t h);
void vk_ui_drop_image(UiGpu *g, VkUiImage *im);
void vk_ui_wait_frame(UiGpu *g);
bool vk_ui_configure(UiGpu *g);

// vk_pipe_linux.c, for vk_linux.c and vk_frame_linux.c.
bool vk_ui_make_pipelines(UiGpu *g);
bool vk_ui_make_resources(UiGpu *g);
void vk_ui_make_color_atlas(UiGpu *g);
VkDescriptorSet vk_ui_alloc_set(
    UiGpu *g, VkDescriptorPool pool, VkDescriptorSetLayout dsl);
void vk_ui_write_image_desc(
    UiGpu *g, VkDescriptorSet set, uint32_t binding, VkImageView view,
    VkSampler sampler);
void vk_ui_reserve_frame(
    UiGpu *g, uint64_t quads, uint64_t tris, uint64_t strokes,
    uint64_t images);
bool vk_ui_make_buffer(
    UiGpu *g, VkUiBuffer *b, VkBufferUsageFlags usage, VkDeviceSize size);
void vk_ui_drop_buffer(UiGpu *g, VkUiBuffer *b);
void vk_ui_image_barrier(
    VkCommandBuffer cmd, VkImage img, VkImageLayout from, VkImageLayout to,
    VkAccessFlags src_access, VkAccessFlags dst_access,
    VkPipelineStageFlags src_stage, VkPipelineStageFlags dst_stage);
uint32_t vk_ui_image_index(uint32_t id);
float vk_ui_srgb_to_lin(uint8_t c);
uint8_t vk_ui_lin_to_srgb_u8(float c);
#endif
