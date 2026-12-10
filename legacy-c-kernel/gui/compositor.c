/*
 * OrbitOS Compositor Implementation
 * 60 FPS double-buffered rendering, dirty rect tracking, window composition
 */

#include "compositor.h"
#include "window.h"
#include "graphics.h"
#include "timer.h"
#include "serial.h"
#include "kernel.h"
#include "string.h"
#include "heap.h"

// ============================================================================
// Global State
// ============================================================================

struct compositor_state g_compositor = {0};

// ============================================================================
// Framebuffer Operations
// ============================================================================

// Create a framebuffer of specified size
static struct framebuffer* fb_create(u32 width, u32 height) {
    u64 fb_size = (u64)width * height * 4;
    struct framebuffer* fb = (struct framebuffer*)kmalloc(sizeof(struct framebuffer) + fb_size);
    if (!fb) return NULL;

    memset(fb, 0, sizeof(struct framebuffer));
    fb->width = width;
    fb->height = height;
    fb->backbuffer_pitch = width * 4;
    fb->bpp = 32;
    fb->backbuffer = (u8*)fb + sizeof(struct framebuffer);

    // Clear to black
    u32* pixels = (u32*)fb->backbuffer;
    for (u64 i = 0; i < (u64)width * height; i++) {
        pixels[i] = 0xFF000000;
    }

    return fb;
}

// Blit a source framebuffer onto destination at position
static void fb_blit(struct framebuffer* dst, struct framebuffer* src, i32 dst_x, i32 dst_y,
                    i32 src_x, i32 src_y, u32 w, u32 h) {
    if (!dst || !src) return;

    // Clip to destination bounds
    if (dst_x < 0) { src_x -= dst_x; w = (u32)((i32)w + dst_x); dst_x = 0; }
    if (dst_y < 0) { src_y -= dst_y; h = (u32)((i32)h + dst_y); dst_y = 0; }
    if (dst_x >= (i32)dst->width || dst_y >= (i32)dst->height) return;
    if ((u32)dst_x + w > dst->width) w = dst->width - (u32)dst_x;
    if ((u32)dst_y + h > dst->height) h = dst->height - (u32)dst_y;

    // Clip to source bounds
    if (src_x < 0) { dst_x -= src_x; w = (u32)((i32)w + src_x); src_x = 0; }
    if (src_y < 0) { dst_y -= src_y; h = (u32)((i32)h + src_y); src_y = 0; }
    if (src_x >= (i32)src->width || src_y >= (i32)src->height) return;
    if ((u32)src_x + w > src->width) w = src->width - (u32)src_x;
    if ((u32)src_y + h > src->height) h = src->height - (u32)src_y;

    if (w == 0 || h == 0) return;

    u8* dst_base = (u8*)(dst->vram_addr ? dst->vram_addr : dst->backbuffer);
    u32 dst_pitch = dst->vram_addr ? dst->vram_pitch : dst->backbuffer_pitch;
    u8* src_base = (u8*)src->backbuffer;
    u32 src_pitch = src->backbuffer_pitch;

    if (!dst_base || !src_base) return;

    for (u32 y = 0; y < h; y++) {
        u32* dst_row = (u32*)(dst_base + ((u32)dst_y + y) * dst_pitch) + dst_x;
        u32* src_row = (u32*)(src_base + ((u32)src_y + y) * src_pitch) + src_x;
        memcpy(dst_row, src_row, (size_t)w * 4);
    }
}

// Fill rectangle with color
static void fb_fill_rect(struct framebuffer* fb, i32 x, i32 y, u32 w, u32 h, u32 color) {
    if (!fb || !fb->backbuffer) return;

    if (x < 0) { w = (u32)((i32)w + x); x = 0; }
    if (y < 0) { h = (u32)((i32)h + y); y = 0; }
    if (x >= (i32)fb->width || y >= (i32)fb->height) return;
    if ((u32)x + w > fb->width) w = fb->width - (u32)x;
    if ((u32)y + h > fb->height) h = fb->height - (u32)y;
    if (w == 0 || h == 0) return;

    u32 stride = fb->backbuffer_pitch / 4;
    u32* pixels = (u32*)fb->backbuffer;
    for (u32 row = 0; row < h; row++) {
        u32 idx = ((u32)y + row) * stride + (u32)x;
        for (u32 col = 0; col < w; col++) {
            pixels[idx + col] = color;
        }
    }
}

// ============================================================================
// Compositor Initialization
// ============================================================================

void compositor_init(struct framebuffer* screen_fb) {
    memset(&g_compositor, 0, sizeof(g_compositor));

    g_compositor.screen_fb = screen_fb;
    g_compositor.bg_color = 0xFF1A1A2E;  // Dark blue background

    // Create back buffer (same size as screen)
    g_compositor.back_fb = fb_create(screen_fb->width, screen_fb->height);
    if (!g_compositor.back_fb) {
        serial_puts("COMPOSITOR: Failed to create back buffer!\n");
        return;
    }

    g_compositor.last_frame_time = timer_get_ticks();
    g_compositor.initialized = 1;
    g_compositor.running = 1;

    serial_printf("COMPOSITOR: Initialized %ux%u @ %u FPS\n",
                  screen_fb->width, screen_fb->height, COMPOSITOR_TARGET_FPS);
}

// ============================================================================
// Dirty Rect Tracking
// ============================================================================

void compositor_mark_dirty(i32 x, i32 y, u32 w, u32 h) {
    if (!g_compositor.initialized) return;

    // Merge with existing dirty rects if overlapping
    for (u32 i = 0; i < g_compositor.dirty_count; i++) {
        struct dirty_rect* dr = &g_compositor.dirty_rects[i];
        if (!dr->valid) continue;

        // Check overlap
        if (x < (i32)(dr->x + dr->w) && (i32)(x + w) > dr->x &&
            y < (i32)(dr->y + dr->h) && (i32)(y + h) > dr->y) {
            // Merge
            i32 new_x = x < dr->x ? x : dr->x;
            i32 new_y = y < dr->y ? y : dr->y;
            i32 new_x2 = (x + w) > (dr->x + dr->w) ? (x + w) : (dr->x + dr->w);
            i32 new_y2 = (y + h) > (dr->y + dr->h) ? (y + h) : (dr->y + dr->h);

            dr->x = new_x;
            dr->y = new_y;
            dr->w = new_x2 - new_x;
            dr->h = new_y2 - new_y;
            return;
        }
    }

    // Add new dirty rect
    if (g_compositor.dirty_count < MAX_DIRTY_RECTS) {
        struct dirty_rect* dr = &g_compositor.dirty_rects[g_compositor.dirty_count++];
        dr->x = x;
        dr->y = y;
        dr->w = w;
        dr->h = h;
        dr->valid = 1;
    }
}

void compositor_mark_all_dirty(void) {
    if (!g_compositor.initialized) return;
    g_compositor.dirty_count = 1;
    g_compositor.dirty_rects[0].x = 0;
    g_compositor.dirty_rects[0].y = 0;
    g_compositor.dirty_rects[0].w = g_compositor.screen_fb->width;
    g_compositor.dirty_rects[0].h = g_compositor.screen_fb->height;
    g_compositor.dirty_rects[0].valid = 1;
}

// ============================================================================
// Window Management
// ============================================================================

void compositor_add_window(struct window* win) {
    // Windows are managed by window.c, just mark dirty
    if (win && win->fb) {
        compositor_mark_dirty(win->x, win->y, win->fb_width, win->fb_height);
    }
}

void compositor_remove_window(struct window* win) {
    if (win) {
        compositor_mark_dirty(win->x, win->y, win->fb_width, win->fb_height);
    }
}

// ============================================================================
// Rendering
// ============================================================================

void compositor_render(void) {
    if (!g_compositor.initialized || !g_compositor.running) return;

    struct framebuffer* back = g_compositor.back_fb;
    struct framebuffer* screen = g_compositor.screen_fb;

    if (!back || !screen) return;

    // If no dirty rects, mark all dirty
    if (g_compositor.dirty_count == 0) {
        compositor_mark_all_dirty();
    }

    // Clear back buffer with background color (only dirty regions)
    for (u32 i = 0; i < g_compositor.dirty_count; i++) {
        struct dirty_rect* dr = &g_compositor.dirty_rects[i];
        if (!dr->valid) continue;
        fb_fill_rect(back, dr->x, dr->y, dr->w, dr->h, g_compositor.bg_color);
    }

    // Draw windows from bottom to top (back to front)
    struct window* win = g_window_list;
    while (win) {
        if ((win->flags & WINDOW_FLAG_VISIBLE) && win->fb) {
            // Check if window intersects any dirty rect
            int intersects = 0;
            for (u32 i = 0; i < g_compositor.dirty_count; i++) {
                struct dirty_rect* dr = &g_compositor.dirty_rects[i];
                if (!dr->valid) continue;
                if (win->x + (i32)win->fb_width > dr->x &&
                    win->x < (i32)(dr->x + dr->w) &&
                    win->y + (i32)win->fb_height > dr->y &&
                    win->y < (i32)(dr->y + dr->h)) {
                    intersects = 1;
                    break;
                }
            }

            if (intersects) {
                // Draw window chrome first
                window_draw_chrome(win);

                // Draw client area
                window_draw_client(win);

                // Blit window to back buffer
                fb_blit(back, win->fb, win->x, win->y, 0, 0, win->fb_width, win->fb_height);
            }
        }
        win = win->next;
    }

    // Copy dirty regions from back buffer to screen
    for (u32 i = 0; i < g_compositor.dirty_count; i++) {
        struct dirty_rect* dr = &g_compositor.dirty_rects[i];
        if (!dr->valid) continue;

        // Clip to screen bounds
        i32 x = dr->x;
        i32 y = dr->y;
        u32 w = dr->w;
        u32 h = dr->h;

        if (x < 0) { w = (u32)((i32)w + x); x = 0; }
        if (y < 0) { h = (u32)((i32)h + y); y = 0; }
        if (x < (i32)screen->width && y < (i32)screen->height) {
            if ((u32)x + w > screen->width) w = screen->width - (u32)x;
            if ((u32)y + h > screen->height) h = screen->height - (u32)y;

            if (w > 0 && h > 0) {
                fb_blit(screen, back, x, y, x, y, w, h);
            }
        }
    }

    // Clear dirty rects
    g_compositor.dirty_count = 0;

    // Update frame timing
    u64 now = timer_get_ticks();
    g_compositor.frame_count++;

    if (now - g_compositor.last_fps_update >= 1000) {
        g_compositor.fps = (u32)g_compositor.frame_count;
        g_compositor.frame_count = 0;
        g_compositor.last_fps_update = now;
    }

    g_compositor.last_frame_time = now;
}

// ============================================================================
// Frame Timing
// ============================================================================

void compositor_wait_frame(void) {
    if (!g_compositor.initialized) return;

    u64 target = g_compositor.last_frame_time + COMPOSITOR_FRAME_MS;
    u64 now = timer_get_ticks();

    if (now < target) {
        sleep_ms((u32)(target - now));
    }
}

u32 compositor_get_fps(void) {
    return g_compositor.fps;
}

u32 compositor_get_frame_time(void) {
    return COMPOSITOR_FRAME_MS;
}

// ============================================================================
// Background Color
// ============================================================================

void compositor_set_bg_color(u32 color) {
    g_compositor.bg_color = color;
    compositor_mark_all_dirty();
}

// ============================================================================
// Debug
// ============================================================================

void compositor_print_stats(void) {
    if (!g_compositor.initialized) {
        serial_puts("COMPOSITOR: Not initialized\n");
        return;
    }

    serial_printf("COMPOSITOR Stats:\n");
    serial_printf("  FPS: %u\n", g_compositor.fps);
    serial_printf("  Frame Time: %u ms\n", COMPOSITOR_FRAME_MS);
    serial_printf("  Dirty Rects: %u\n", g_compositor.dirty_count);
    serial_printf("  Windows: %u\n", window_count());
    serial_printf("  Screen: %ux%u\n",
                  g_compositor.screen_fb->width, g_compositor.screen_fb->height);
}