/*
 * OrbitOS Font System
 * Scalable bitmap font with supersampling
 */

#ifndef FONT_H
#define FONT_H

#include <stdint.h>
#include "kernel.h"

// Forward declaration
struct graphics_context;

#ifdef __cplusplus
extern "C" {
#endif

// Font metrics
struct font_metrics {
    u32 ascent;
    u32 descent;
    u32 line_height;
    u32 max_advance;
};

// Font handle (opaque)
struct font;

// Load built-in font
struct font* font_load_builtin(void);
void font_free(struct font* font);

// Get font metrics at given size (in pixels)
struct font_metrics font_get_metrics(struct font* font, u32 size_px);

// Measure text width at given size
u32 font_measure_text(struct font* font, u32 size_px, const char* text);

// Render text to graphics context
u32 graphics_draw_text(struct graphics_context* ctx,
                       struct font* font,
                       u32 size_px,
                       i32 x, i32 y,
                       const char* text,
                       color_t color);

// Render text centered horizontally at given y
u32 graphics_draw_text_centered(struct graphics_context* ctx,
                                struct font* font,
                                u32 size_px,
                                i32 center_x, i32 y,
                                const char* text,
                                color_t color);

#ifdef __cplusplus
}
#endif

#endif // FONT_H