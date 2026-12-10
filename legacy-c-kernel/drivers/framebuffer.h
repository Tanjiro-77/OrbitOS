/*
 * OrbitOS Framebuffer Driver
 * Double-buffered 32-bit linear framebuffer with VRAM blitting
 */

#ifndef FRAMEBUFFER_H
#define FRAMEBUFFER_H

#include <stdint.h>
#include "kernel.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Framebuffer State
// ============================================================================

struct framebuffer {
    // Video memory (VRAM) - written by GPU
    void* vram_addr;
    u32 vram_pitch;

    // Backbuffer in RAM - all drawing happens here
    void* backbuffer;
    u32 backbuffer_pitch;

    // Dimensions
    u32 width;
    u32 height;
    u32 bpp;

    // Color format info
    u8 red_pos, red_size;
    u8 green_pos, green_size;
    u8 blue_pos, blue_size;
    u8 reserved_pos, reserved_size;

    // Dirty rect tracking for optimized blitting
    struct rect dirty_rect;
    int dirty;
};

// ============================================================================
// Functions
// ============================================================================

// Initialize framebuffer from multiboot info
// Returns 0 on success, -1 on failure
int framebuffer_init(struct framebuffer* fb, const struct framebuffer_info* info);

// Allocate backbuffer (must be called after framebuffer_init)
int framebuffer_alloc_backbuffer(struct framebuffer* fb);

// Free backbuffer
void framebuffer_free_backbuffer(struct framebuffer* fb);

// Get pointer to pixel in backbuffer
static inline color_t* framebuffer_pixel(struct framebuffer* fb, u32 x, u32 y) {
    return (color_t*)((u8*)fb->backbuffer + y * fb->backbuffer_pitch + x * 4);
}

// Get pointer to pixel in VRAM
static inline color_t* framebuffer_vram_pixel(struct framebuffer* fb, u32 x, u32 y) {
    return (color_t*)((u8*)fb->vram_addr + y * fb->vram_pitch + x * 4);
}

// Mark a rectangle as dirty (needs blitting)
void framebuffer_mark_dirty(struct framebuffer* fb, struct rect r);

// Blit dirty region from backbuffer to VRAM
void framebuffer_present(struct framebuffer* fb);

// Blit full backbuffer to VRAM
void framebuffer_present_full(struct framebuffer* fb);

// Clear backbuffer to color
void framebuffer_clear(struct framebuffer* fb, color_t color);

// Fill rectangle in backbuffer
void framebuffer_fill_rect(struct framebuffer* fb, struct rect r, color_t color);

// Get framebuffer dimensions
static inline u32 framebuffer_width(struct framebuffer* fb) { return fb->width; }
static inline u32 framebuffer_height(struct framebuffer* fb) { return fb->height; }

#ifdef __cplusplus
}
#endif

#endif // FRAMEBUFFER_H