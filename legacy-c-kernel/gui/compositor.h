/*
 * OrbitOS Compositor
 * 60 FPS double-buffered rendering, dirty rect tracking, window composition
 */

#ifndef COMPOSITOR_H
#define COMPOSITOR_H

#include <stdint.h>
#include "kernel.h"
#include "graphics.h"
#include "window.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Constants
// ============================================================================

#define COMPOSITOR_TARGET_FPS     60
#define COMPOSITOR_FRAME_MS       (1000 / COMPOSITOR_TARGET_FPS)
#define MAX_DIRTY_RECTS           64

// ============================================================================
// Dirty Rectangle
// ============================================================================

struct dirty_rect {
    i32 x, y;
    u32 w, h;
    u8 valid;
};

// ============================================================================
// Compositor State
// ============================================================================

struct compositor_state {
    // Screen framebuffer (front buffer)
    struct framebuffer* screen_fb;

    // Back buffer for double buffering
    struct framebuffer* back_fb;

    // Dirty rectangle tracking
    struct dirty_rect dirty_rects[MAX_DIRTY_RECTS];
    u32 dirty_count;

    // Frame timing
    u64 last_frame_time;
    u64 frame_count;
    u32 fps;
    u64 last_fps_update;

    // Background
    u32 bg_color;

    // State
    int initialized;
    int running;
};

extern struct compositor_state g_compositor;

// ============================================================================
// Functions
// ============================================================================

// Initialize compositor with screen framebuffer
void compositor_init(struct framebuffer* screen_fb);

// Main render loop - call once per frame
void compositor_render(void);

// Mark a region as dirty (needs redraw)
void compositor_mark_dirty(i32 x, i32 y, u32 w, u32 h);

// Mark entire screen dirty
void compositor_mark_all_dirty(void);

// Add a window to be composed
void compositor_add_window(struct window* win);

// Remove a window
void compositor_remove_window(struct window* win);

// Set background color
void compositor_set_bg_color(u32 color);

// Get current FPS
u32 compositor_get_fps(void);

// Get frame time in ms
u32 compositor_get_frame_time(void);

// Wait for next frame (vsync-like)
void compositor_wait_frame(void);

// Debug: print stats
void compositor_print_stats(void);

#ifdef __cplusplus
}
#endif

#endif // COMPOSITOR_H