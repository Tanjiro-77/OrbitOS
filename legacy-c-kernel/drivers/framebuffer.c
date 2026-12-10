/*
 * OrbitOS Framebuffer Driver Implementation
 * Double-buffered with optimized VRAM blitting
 */

#include "framebuffer.h"
#include "serial.h"
#include "string.h"
#include "kernel.h"
#include "multiboot.h"

// ============================================================================
// Framebuffer Initialization
// ============================================================================

int framebuffer_init(struct framebuffer* fb, const struct framebuffer_info* info) {
    memset(fb, 0, sizeof(struct framebuffer));

    fb->vram_addr = info->address;
    fb->vram_pitch = info->pitch;
    fb->width = info->width;
    fb->height = info->height;
    fb->bpp = info->bpp;
    fb->red_pos = info->red_pos;
    fb->red_size = info->red_size;
    fb->green_pos = info->green_pos;
    fb->green_size = info->green_size;
    fb->blue_pos = info->blue_pos;
    fb->blue_size = info->blue_size;
    fb->reserved_pos = info->reserved_pos;
    fb->reserved_size = info->reserved_size;

    // Verify we have a 32-bit RGB framebuffer
    if (fb->bpp != 32 || info->type != MULTIBOOT_FRAMEBUFFER_TYPE_RGB) {
        serial_printf("FB: Unsupported format: bpp=%u, type=%u\n", fb->bpp, info->type);
        return -1;
    }

    serial_printf("FB: VRAM at 0x%p, %ux%u, pitch=%u\n",
                  fb->vram_addr, fb->width, fb->height, fb->vram_pitch);

    return 0;
}

// ============================================================================
// Backbuffer Allocation
// ============================================================================

int framebuffer_alloc_backbuffer(struct framebuffer* fb) {
    // Backbuffer pitch: width * 4 bytes (32-bit), aligned to 16 bytes for SIMD
    fb->backbuffer_pitch = (fb->width * 4 + 15) & ~15;

    // Temporary static allocation until dynamic heap-backed resize is wired up
    static u8 backbuffer_storage[1280 * 720 * 4 + 16] __attribute__((aligned(16)));
    fb->backbuffer = backbuffer_storage;
    fb->backbuffer_pitch = fb->width * 4;

    serial_printf("FB: Backbuffer at 0x%p, pitch=%u, size=%u KB\n",
                  fb->backbuffer, fb->backbuffer_pitch, (fb->backbuffer_pitch * fb->height) / 1024);

    return 0;
}

void framebuffer_free_backbuffer(struct framebuffer* fb) {
    fb->backbuffer = NULL;
    fb->backbuffer_pitch = 0;
}

// ============================================================================
// Dirty Region Tracking
// ============================================================================

void framebuffer_mark_dirty(struct framebuffer* fb, struct rect r) {
    // Clamp to framebuffer bounds
    if (r.x < 0) { r.w += r.x; r.x = 0; }
    if (r.y < 0) { r.h += r.y; r.y = 0; }
    if ((u32)r.x >= fb->width || (u32)r.y >= fb->height) return;
    if ((u32)r.x + r.w > fb->width) r.w = fb->width - r.x;
    if ((u32)r.y + r.h > fb->height) r.h = fb->height - r.y;
    if (r.w == 0 || r.h == 0) return;

    if (!fb->dirty) {
        fb->dirty_rect = r;
        fb->dirty = 1;
    } else {
        // Expand dirty rect to include new rect
        i32 x1 = fb->dirty_rect.x < r.x ? fb->dirty_rect.x : r.x;
        i32 y1 = fb->dirty_rect.y < r.y ? fb->dirty_rect.y : r.y;
        i32 x2 = (fb->dirty_rect.x + fb->dirty_rect.w) > (r.x + r.w) ?
                 (fb->dirty_rect.x + fb->dirty_rect.w) : (r.x + r.w);
        i32 y2 = (fb->dirty_rect.y + fb->dirty_rect.h) > (r.y + r.h) ?
                 (fb->dirty_rect.y + fb->dirty_rect.h) : (r.y + r.h);

        fb->dirty_rect.x = x1;
        fb->dirty_rect.y = y1;
        fb->dirty_rect.w = x2 - x1;
        fb->dirty_rect.h = y2 - y1;
    }
}

// ============================================================================
// Present (Blit to VRAM)
// ============================================================================

void framebuffer_present(struct framebuffer* fb) {
    if (!fb->dirty || !fb->backbuffer) return;

    struct rect r = fb->dirty_rect;
    u32 bytes_per_row = r.w * 4;

    u8* src = (u8*)fb->backbuffer + r.y * fb->backbuffer_pitch + r.x * 4;
    u8* dst = (u8*)fb->vram_addr + r.y * fb->vram_pitch + r.x * 4;

    for (u32 y = 0; y < r.h; y++) {
        memcpy(dst, src, bytes_per_row);
        src += fb->backbuffer_pitch;
        dst += fb->vram_pitch;
    }

    fb->dirty = 0;
}

void framebuffer_present_full(struct framebuffer* fb) {
    if (!fb->backbuffer) return;

    u32 bytes_per_row = fb->width * 4;

    u8* src = (u8*)fb->backbuffer;
    u8* dst = (u8*)fb->vram_addr;

    for (u32 y = 0; y < fb->height; y++) {
        memcpy(dst, src, bytes_per_row);
        src += fb->backbuffer_pitch;
        dst += fb->vram_pitch;
    }

    fb->dirty = 0;
}

// ============================================================================
// Drawing Operations
// ============================================================================

void framebuffer_clear(struct framebuffer* fb, color_t color) {
    if (!fb->backbuffer) return;

    u32* p = (u32*)fb->backbuffer;
    u32 count = fb->backbuffer_pitch / 4 * fb->height;

    for (u32 i = 0; i < count; i++) {
        p[i] = color;
    }

    // Mark full framebuffer as dirty
    fb->dirty_rect = (struct rect){0, 0, fb->width, fb->height};
    fb->dirty = 1;
}

void framebuffer_fill_rect(struct framebuffer* fb, struct rect r, color_t color) {
    if (!fb->backbuffer) return;

    // Clamp
    if (r.x < 0) { r.w += r.x; r.x = 0; }
    if (r.y < 0) { r.h += r.y; r.y = 0; }
    if ((u32)r.x >= fb->width || (u32)r.y >= fb->height) return;
    if ((u32)r.x + r.w > fb->width) r.w = fb->width - r.x;
    if ((u32)r.y + r.h > fb->height) r.h = fb->height - r.y;
    if (r.w == 0 || r.h == 0) return;

    u32* row = (u32*)((u8*)fb->backbuffer + r.y * fb->backbuffer_pitch + r.x * 4);

    for (u32 y = 0; y < r.h; y++) {
        for (u32 x = 0; x < r.w; x++) {
            row[x] = color;
        }
        row += fb->backbuffer_pitch / 4;
    }

    framebuffer_mark_dirty(fb, r);
}