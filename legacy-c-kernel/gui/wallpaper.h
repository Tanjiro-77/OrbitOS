/*
 * OrbitOS Spotlight Wallpaper Engine
 * Procedural full-screen wallpaper generation with cached buffers
 */

#ifndef WALLPAPER_H
#define WALLPAPER_H

#include <stdint.h>
#include "kernel.h"
#include "graphics.h"
#include "vfs.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Wallpaper Configuration
// ============================================================================

#define WALLPAPER_MAX_WIDTH     1920
#define WALLPAPER_MAX_HEIGHT    1080
#define WALLPAPER_MAX_COUNT     6

// Wallpaper types
#define WALLPAPER_TYPE_SOLID           0
#define WALLPAPER_TYPE_GRADIENT        1
#define WALLPAPER_TYPE_NOISE           2
#define WALLPAPER_TYPE_AURORA          3  // Emerald Aurora
#define WALLPAPER_TYPE_MOUNTAINS       4  // Obsidian Peaks
#define WALLPAPER_TYPE_HORIZON         5  // Teal Horizon
#define WALLPAPER_TYPE_RIDGE           6  // Midnight Ridge
#define WALLPAPER_TYPE_MIST            7  // Nordic Mist
#define WALLPAPER_TYPE_SOLARIS         8  // Solaris Dusk

// ============================================================================
// Wallpaper Entry (cached buffer + metadata)
// ============================================================================

struct wallpaper {
    int id;                      // Wallpaper type ID
    char name[64];               // Display name
    char description[128];       // Description
    color_t preview_color;       // Preview swatch color
    int width, height;           // Cached buffer dimensions
    uint32_t* buffer;            // RGBA pixel buffer (width * height * 4 bytes)
    int dirty;                   // 1 if buffer needs regeneration
    int generated;               // 1 if buffer has been generated
};

// ============================================================================
// Global State
// ============================================================================

extern struct wallpaper g_wallpapers[WALLPAPER_MAX_COUNT];
extern int g_wallpaper_count;
extern int g_current_wallpaper_index;

// ============================================================================
// Core Functions
// ============================================================================

// Initialize wallpaper engine - creates all procedural wallpapers
void wallpaper_init(int screen_width, int screen_height);

// Generate a specific wallpaper into its buffer
void wallpaper_generate(int index);

// Get current wallpaper buffer (generates if needed)
uint32_t* wallpaper_get_current_buffer(void);

// Get current wallpaper metadata
struct wallpaper* wallpaper_get_current(void);

// Cycle to next wallpaper
void wallpaper_next(void);

// Cycle to previous wallpaper
void wallpaper_prev(void);

// Set wallpaper by index
void wallpaper_set(int index);

// Get wallpaper count
int wallpaper_get_count(void);

// Get wallpaper by index
struct wallpaper* wallpaper_get(int index);

// Force regenerate current wallpaper (e.g., on resolution change)
void wallpaper_regenerate_current(void);

// Regenerate all wallpapers at new resolution
void wallpaper_regenerate_all(int new_width, int new_height);

// Draw current wallpaper to graphics context
void wallpaper_draw(struct graphics_context* ctx);

// Cleanup
void wallpaper_shutdown(void);

// ============================================================================
// Procedural Generators
// ============================================================================

// Generate solid color
void wallpaper_gen_solid(struct wallpaper* wp, color_t color);

// Generate vertical gradient
void wallpaper_gen_gradient(struct wallpaper* wp, color_t top, color_t bottom);

// Generate noise texture
void wallpaper_gen_noise(struct wallpaper* wp, color_t base, color_t accent, int seed);

// Generate Emerald Aurora (Spotlight #1)
void wallpaper_gen_aurora(struct wallpaper* wp);

// Generate Obsidian Peaks (Spotlight #2)
void wallpaper_gen_mountains(struct wallpaper* wp);

// Generate Teal Horizon (Spotlight #3)
void wallpaper_gen_horizon(struct wallpaper* wp);

// Generate Midnight Ridge (Spotlight #4)
void wallpaper_gen_ridge(struct wallpaper* wp);

// Generate Nordic Mist (Spotlight #5)
void wallpaper_gen_mist(struct wallpaper* wp);

// Generate Solaris Dusk (Spotlight #6)
void wallpaper_gen_solaris(struct wallpaper* wp);

// ============================================================================
// Fixed-Point Math & Noise Utilities (Q12: 4096 = 1.0, no FPU/SSE)
// ============================================================================

#define WP_FP_SHIFT     12
#define WP_FP_ONE       (1 << WP_FP_SHIFT)

// Interpolate between two colors (t_fp in 0..WP_FP_ONE)
static inline color_t wallpaper_color_lerp(color_t a, color_t b, i32 t_fp) {
    if (t_fp < 0) t_fp = 0;
    if (t_fp > WP_FP_ONE) t_fp = WP_FP_ONE;
    i32 ar = (i32)((a >> 16) & 0xFF);
    i32 ag = (i32)((a >> 8) & 0xFF);
    i32 ab = (i32)(a & 0xFF);
    i32 br = (i32)((b >> 16) & 0xFF);
    i32 bg = (i32)((b >> 8) & 0xFF);
    i32 bb = (i32)(b & 0xFF);

    i32 r = ar + (((br - ar) * t_fp) >> WP_FP_SHIFT);
    i32 g = ag + (((bg - ag) * t_fp) >> WP_FP_SHIFT);
    i32 bl = ab + (((bb - ab) * t_fp) >> WP_FP_SHIFT);
    return 0xFF000000U | ((u32)(r & 0xFF) << 16) | ((u32)(g & 0xFF) << 8) | (u32)(bl & 0xFF);
}

// Hash function for procedural noise
static inline uint32_t hash32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

// 2D noise (Q12 fixed-point inputs and output)
i32 noise2d_fp(i32 x_fp, i32 y_fp, int seed);

// Fractal Brownian Motion (Q12 fixed-point)
i32 fbm_fp(i32 x_fp, i32 y_fp, int octaves, i32 persistence_fp, i32 lacunarity_fp, int seed);

// Smoothstep (Q12 fixed-point)
static inline i32 smoothstep_fp(i32 t_fp) {
    if (t_fp <= 0) return 0;
    if (t_fp >= WP_FP_ONE) return WP_FP_ONE;
    i64 t2 = ((i64)t_fp * t_fp) >> WP_FP_SHIFT;
    i64 term = 3 * WP_FP_ONE - 2 * t_fp;
    return (i32)((t2 * term) >> WP_FP_SHIFT);
}

// ============================================================================
// Shell Integration
// ============================================================================

// Wallpaper commands for OrbitTerm
void wallpaper_cmd_list(int argc, char* argv[]);
void wallpaper_cmd_set(int argc, char* argv[]);
void wallpaper_cmd_next(int argc, char* argv[]);
void wallpaper_cmd_prev(int argc, char* argv[]);
void wallpaper_cmd_current(int argc, char* argv[]);

#ifdef __cplusplus
}
#endif

#endif // WALLPAPER_H