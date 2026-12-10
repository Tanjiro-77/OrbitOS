/*
 * OrbitOS 2D Graphics Engine
 * Solid fills, radial gradients, alpha blending, rounded rects, circular arcs, typography
 */

#ifndef GRAPHICS_H
#define GRAPHICS_H

#include <stdint.h>
#include "kernel.h"
#include "framebuffer.h"
#include "font.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Graphics Context
// ============================================================================

struct graphics_context {
    struct framebuffer* fb;
    struct rect clip_rect;
    int clip_enabled;
};

// ============================================================================
// Color Operations (Premultiplied Alpha)
// ============================================================================

// Alpha blend: src over dst (both premultiplied)
static inline color_t alpha_blend(color_t src, color_t dst) {
    u8 sa = COLOR_A(src);
    if (sa == 255) return src;
    if (sa == 0) return dst;

    u8 da = COLOR_A(dst);
    u8 ia = 255 - sa;

    u8 a = sa + ((da * ia) >> 8);
    if (a == 0) return 0;

    u8 r = (COLOR_R(src) + ((COLOR_R(dst) * ia) >> 8));
    u8 g = (COLOR_G(src) + ((COLOR_G(dst) * ia) >> 8));
    u8 b = (COLOR_B(src) + ((COLOR_B(dst) * ia) >> 8));

    // Re-premultiply
    r = (r * a) >> 8;
    g = (g * a) >> 8;
    b = (b * a) >> 8;

    return COLOR_ARGB(a, r, g, b);
}

// Linear interpolation between two colors
static inline color_t color_lerp(color_t a, color_t b, u8 t) {
    u8 it = 255 - t;
    return COLOR_ARGB(
        (COLOR_A(a) * it + COLOR_A(b) * t) >> 8,
        (COLOR_R(a) * it + COLOR_R(b) * t) >> 8,
        (COLOR_G(a) * it + COLOR_G(b) * t) >> 8,
        (COLOR_B(a) * it + COLOR_B(b) * t) >> 8
    );
}

// ============================================================================
// Context Management
// ============================================================================

void graphics_init(struct graphics_context* ctx, struct framebuffer* fb);
void graphics_set_clip(struct graphics_context* ctx, struct rect r);
void graphics_clear_clip(struct graphics_context* ctx);

// ============================================================================
// Basic Drawing
// ============================================================================

// Clear entire backbuffer
void graphics_clear(struct graphics_context* ctx, color_t color);

// Draw single pixel (with clipping)
void graphics_put_pixel(struct graphics_context* ctx, i32 x, i32 y, color_t color);

// Fill rectangle
void graphics_fill_rect(struct graphics_context* ctx, struct rect r, color_t color);

// Draw rectangle outline (1px)
void graphics_draw_rect(struct graphics_context* ctx, struct rect r, color_t color);

// Fill rounded rectangle (anti-aliased)
void graphics_fill_rounded_rect(struct graphics_context* ctx, struct rect r, u32 radius, color_t color);

// Draw rounded rectangle outline (anti-aliased)
void graphics_draw_rounded_rect(struct graphics_context* ctx, struct rect r, u32 radius, color_t color);

// ============================================================================
// Gradients
// ============================================================================

// Radial gradient: center (cx, cy), radius, color stops at 0.0 and 1.0
void graphics_fill_radial_gradient(struct graphics_context* ctx,
                                    struct rect bounds,
                                    i32 cx, i32 cy, u32 radius,
                                    color_t center_color, color_t edge_color);

// ============================================================================
// Circular Arc (for loading ring)
// ============================================================================

// Draw circular arc (anti-aliased)
// center: (cx, cy), radius, thickness, start_angle, end_angle (degrees, 0 = right, clockwise)
// Angles in degrees: 0 = right, 90 = bottom, 180 = left, 270 = top
void graphics_draw_arc(struct graphics_context* ctx,
                       i32 cx, i32 cy, u32 radius, u32 thickness,
                       i32 start_deg, i32 end_deg,
                       color_t color);

// Draw smooth circular progress ring (progress_permille: 0 to 1000)
void graphics_draw_progress_ring(struct graphics_context* ctx,
                                 i32 cx, i32 cy, u32 radius, u32 thickness,
                                 u32 progress_permille,
                                 color_t color);

// Typography declarations are provided by font.h

#ifdef __cplusplus
}
#endif

#endif // GRAPHICS_H