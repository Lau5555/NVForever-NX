// nvforever switch, block 2: deko3d's device, a 2-image swapchain on the default window, and one
// clear + present a frame. The command list of a frame is waited for at the start of the next
// one, so the GPU works while the CPU runs the simulation.
#include <deko3d.h>
#include <switch.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

enum { NUM_IMAGES = 2, CMD_MEM_SIZE = 64 * 1024, DEFAULT_W = 1280, DEFAULT_H = 720 };

typedef struct {
    DkDevice device;
    DkQueue queue;
    DkCmdBuf cmd;
    DkMemBlock cmd_mem;
    DkMemBlock img_mem[NUM_IMAGES];
    DkImage images[NUM_IMAGES];
    DkImage const *ptrs[NUM_IMAGES];
    DkSwapchain swapchain;
    uint32_t width, height;
    bool pending;
} Nvs;

static DkMemBlock make_memory(DkDevice device, uint64_t size, uint32_t flags) {
    const uint64_t mask = DK_MEMBLOCK_ALIGNMENT - 1;
    if (!size || size > UINT32_MAX - mask)
        return NULL;
    DkMemBlockMaker maker;
    dkMemBlockMakerDefaults(&maker, device, (uint32_t)((size + mask) & ~mask));
    maker.flags = flags;
    return dkMemBlockCreate(&maker);
}

void nvs_close(void *ptr) {
    Nvs *p = ptr;
    if (!p)
        return;
    if (p->queue)
        dkQueueWaitIdle(p->queue);
    if (p->swapchain)
        dkSwapchainDestroy(p->swapchain);
    for (uint32_t i = 0; i < NUM_IMAGES; ++i)
        if (p->img_mem[i])
            dkMemBlockDestroy(p->img_mem[i]);
    if (p->cmd)
        dkCmdBufDestroy(p->cmd);
    if (p->cmd_mem)
        dkMemBlockDestroy(p->cmd_mem);
    if (p->queue)
        dkQueueDestroy(p->queue);
    if (p->device)
        dkDeviceDestroy(p->device);
    free(p);
}

// Opens everything on libnx's default window. *step says how far it got (for the log):
// 1 device, 2 queue, 3 command buffer, 4 images, 5 swapchain (5 = all done). NULL on failure.
void *nvs_open(uint32_t *width, uint32_t *height, int *step) {
    *step = 0;
    Nvs *p = calloc(1, sizeof(*p));
    if (!p)
        return NULL;
    DkDeviceMaker device_maker;
    dkDeviceMakerDefaults(&device_maker);
    device_maker.flags = DkDeviceFlags_DepthZeroToOne | DkDeviceFlags_OriginUpperLeft;
    p->device = dkDeviceCreate(&device_maker);
    if (!p->device)
        goto fail;
    *step = 1;
    DkQueueMaker queue_maker;
    dkQueueMakerDefaults(&queue_maker, p->device);
    queue_maker.flags = DkQueueFlags_Graphics;
    p->queue = dkQueueCreate(&queue_maker);
    if (!p->queue)
        goto fail;
    *step = 2;
    DkCmdBufMaker cmd_maker;
    dkCmdBufMakerDefaults(&cmd_maker, p->device);
    p->cmd = dkCmdBufCreate(&cmd_maker);
    p->cmd_mem = make_memory(p->device, CMD_MEM_SIZE, DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuUncached);
    if (!p->cmd || !p->cmd_mem)
        goto fail;
    dkCmdBufAddMemory(p->cmd, p->cmd_mem, 0, CMD_MEM_SIZE);
    *step = 3;

    NWindow *win = nwindowGetDefault();
    uint32_t w = 0, h = 0;
    if (R_FAILED(nwindowGetDimensions(win, &w, &h)) || !w || !h) {
        w = DEFAULT_W;
        h = DEFAULT_H;
        nwindowSetDimensions(win, w, h);
    }
    DkImageLayoutMaker layout_maker;
    DkImageLayout layout;
    dkImageLayoutMakerDefaults(&layout_maker, p->device);
    layout_maker.type = DkImageType_2D;
    layout_maker.flags = DkImageFlags_UsageRender | DkImageFlags_UsagePresent | DkImageFlags_HwCompression;
    layout_maker.format = DkImageFormat_RGBA8_Unorm;
    layout_maker.dimensions[0] = w;
    layout_maker.dimensions[1] = h;
    layout_maker.dimensions[2] = 1;
    layout_maker.mipLevels = 1;
    dkImageLayoutInitialize(&layout, &layout_maker);
    const uint64_t image_bytes = dkImageLayoutGetSize(&layout);
    for (uint32_t i = 0; i < NUM_IMAGES; ++i) {
        // Image memory needs DkMemBlockFlags_Image (nv-rs-directo, block 11).
        p->img_mem[i] = make_memory(p->device, image_bytes,
                                    DkMemBlockFlags_Image | DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached);
        if (!p->img_mem[i])
            goto fail;
        dkImageInitialize(&p->images[i], &layout, p->img_mem[i], 0);
        p->ptrs[i] = &p->images[i];
    }
    *step = 4;
    DkSwapchainMaker maker;
    dkSwapchainMakerDefaults(&maker, p->device, win, p->ptrs, NUM_IMAGES);
    p->swapchain = dkSwapchainCreate(&maker);
    if (!p->swapchain)
        goto fail;
    dkSwapchainSetSwapInterval(p->swapchain, 1);
    *step = 5;
    p->width = w;
    p->height = h;
    *width = w;
    *height = h;
    return p;
fail:
    nvs_close(p);
    return NULL;
}

// One frame: wait for the last one's commands, acquire, clear to (r, g, b), present.
// Returns the image slot, or -1.
int nvs_frame(void *ptr, float r, float g, float b) {
    Nvs *p = ptr;
    if (!p || !p->swapchain)
        return -1;
    if (p->pending) {
        dkQueueWaitIdle(p->queue);
        p->pending = false;
    }
    int slot = -1;
    DkFence fence;
    dkSwapchainAcquireImage(p->swapchain, &slot, &fence);
    if (slot < 0)
        return -1;
    dkQueueWaitFence(p->queue, &fence);
    dkCmdBufClear(p->cmd);
    DkImageView view;
    dkImageViewDefaults(&view, &p->images[slot]);
    dkCmdBufBindRenderTarget(p->cmd, &view, NULL);
    const DkViewport viewport = {0.0f, 0.0f, (float)p->width, (float)p->height, 0.0f, 1.0f};
    const DkScissor scissor = {0, 0, p->width, p->height};
    dkCmdBufSetViewports(p->cmd, 0, &viewport, 1);
    dkCmdBufSetScissors(p->cmd, 0, &scissor, 1);
    dkCmdBufClearColorFloat(p->cmd, 0, DkColorMask_RGBA, r, g, b, 1.0f);
    dkQueueSubmitCommands(p->queue, dkCmdBufFinishList(p->cmd));
    dkQueuePresentImage(p->queue, p->swapchain, slot);
    p->pending = true;
    return slot;
}
