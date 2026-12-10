/*
 * OrbitOS Spotlight Wallpaper Engine Implementation
 * Procedural full-screen wallpaper generation with cached buffers
 */

#include "wallpaper.h"
#include "serial.h"
#include "string.h"
#include "heap.h"
#include "graphics.h"
#include "vfs.h"

// ============================================================================
// Global State
// ============================================================================

struct wallpaper g_wallpapers[WALLPAPER_MAX_COUNT];
int g_wallpaper_count = 0;
int g_current_wallpaper_index = 0;
static int g_screen_width = 1280;
static int g_screen_height = 720;

// ============================================================================
// Helper Functions
// ============================================================================

static void wallpaper_alloc_buffer(struct wallpaper* wp) {
    if (wp->buffer) {
        kfree(wp->buffer);
    }
    size_t size = (size_t)wp->width * (size_t)wp->height * sizeof(uint32_t);
    wp->buffer = (uint32_t*)kmalloc(size);
    if (wp->buffer) {
        memset(wp->buffer, 0, size);
    }
    wp->dirty = 1;
    wp->generated = 0;
}

static u32 isqrt32(u32 x) {
    if (x == 0) return 0;
    u32 res = 0;
    u32 bit = 1U << 30;
    while (bit > x) bit >>= 2;
    while (bit != 0) {
        if (x >= res + bit) {
            x -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return res;
}

// Integer sine in Q12 fixed-point (-4096..4096), input in decidegrees (3600 = 360 deg)
static i32 sin_fp(i32 ddeg) {
    ddeg %= 3600;
    if (ddeg < 0) ddeg += 3600;

    int sign = 1;
    if (ddeg >= 1800) {
        ddeg -= 1800;
        sign = -1;
    }
    // Bhaskara I approximation on [0, 1800] decidegrees:
    // sin(x) ~= 4*x*(1800 - x) / (4050000 - x*(1800 - x))
    i64 prod = (i64)ddeg * (1800 - ddeg);
    i64 num = 4 * prod * WP_FP_ONE;
    i64 den = 4050000LL - prod;
    if (den <= 0) return 0;
    return sign * (i32)(num / den);
}

static inline void blend_additive_fp(uint32_t* ptr, color_t add_col, i32 r_scale_fp, i32 g_scale_fp, i32 b_scale_fp) {
    i32 r = (i32)((*ptr >> 16) & 0xFF) + (i32)(((i64)((add_col >> 16) & 0xFF) * r_scale_fp) >> WP_FP_SHIFT);
    i32 g = (i32)((*ptr >> 8) & 0xFF) + (i32)(((i64)((add_col >> 8) & 0xFF) * g_scale_fp) >> WP_FP_SHIFT);
    i32 b = (i32)(*ptr & 0xFF) + (i32)(((i64)(add_col & 0xFF) * b_scale_fp) >> WP_FP_SHIFT);
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    if (r < 0) r = 0;
    if (g < 0) g = 0;
    if (b < 0) b = 0;
    *ptr = 0xFF000000U | ((u32)r << 16) | ((u32)g << 8) | (u32)b;
}

// ============================================================================
// Procedural Generators
// ============================================================================

void wallpaper_gen_solid(struct wallpaper* wp, color_t color) {
    if (!wp || !wp->buffer) return;
    size_t total = (size_t)wp->width * (size_t)wp->height;
    for (size_t i = 0; i < total; i++) {
        wp->buffer[i] = color;
    }
    wp->dirty = 0;
    wp->generated = 1;
}

void wallpaper_gen_gradient(struct wallpaper* wp, color_t top, color_t bottom) {
    if (!wp || !wp->buffer || wp->height <= 1) return;

    for (int y = 0; y < wp->height; y++) {
        i32 t_fp = (y * WP_FP_ONE) / (wp->height - 1);
        color_t c = wallpaper_color_lerp(top, bottom, t_fp);
        for (int x = 0; x < wp->width; x++) {
            wp->buffer[y * wp->width + x] = c;
        }
    }
    wp->dirty = 0;
    wp->generated = 1;
}

void wallpaper_gen_noise(struct wallpaper* wp, color_t base, color_t accent, int seed) {
    if (!wp || !wp->buffer || wp->width <= 0 || wp->height <= 0) return;

    for (int y = 0; y < wp->height; y++) {
        i32 ny = (y * 8 * WP_FP_ONE) / wp->height;
        for (int x = 0; x < wp->width; x++) {
            i32 nx = (x * 8 * WP_FP_ONE) / wp->width;
            i32 n = fbm_fp(nx, ny, 4, WP_FP_ONE / 2, 2 * WP_FP_ONE, seed);
            i32 t_fp = ((n * 3) / 10) + (WP_FP_ONE / 10);
            color_t c = wallpaper_color_lerp(base, accent, t_fp);
            wp->buffer[y * wp->width + x] = c;
        }
    }
    wp->dirty = 0;
    wp->generated = 1;
}

// Emerald Aurora - deep emerald aurora over obsidian peaks
void wallpaper_gen_aurora(struct wallpaper* wp) {
    if (!wp || !wp->buffer || wp->width <= 0 || wp->height <= 0) return;

    color_t obsidian = 0xFF070B0E;
    color_t emerald_dark = 0xFF0A2A1A;
    color_t emerald_mid = 0xFF10B981;
    color_t emerald_light = 0xFF34D399;
    color_t teal_accent = 0xFF0D9488;

    // Base gradient: obsidian to deep emerald
    for (int y = 0; y < wp->height; y++) {
        i32 t = (y * WP_FP_ONE) / wp->height;
        i32 t2 = (i32)(((i64)t * t) >> WP_FP_SHIFT);
        color_t base = wallpaper_color_lerp(obsidian, emerald_dark, t2);
        for (int x = 0; x < wp->width; x++) {
            wp->buffer[y * wp->width + x] = base;
        }
    }

    // Aurora bands - horizontal flowing waves
    for (int band = 0; band < 5; band++) {
        int band_y = (wp->height * (15 + band * 18)) / 100;
        int band_height = (wp->height * 8) / 100;
        if (band_height < 1) band_height = 1;

        for (int y = 0; y < wp->height; y++) {
            int dy = y - band_y;
            if (dy < 0) dy = -dy;
            i32 dist = (dy * WP_FP_ONE) / band_height;
            if (dist > WP_FP_ONE) continue;

            i32 falloff = WP_FP_ONE - smoothstep_fp(dist);
            i32 wave = (sin_fp(y * 11 + band * 745) + WP_FP_ONE) >> 1;

            for (int x = 0; x < wp->width; x++) {
                i32 x_wave = (sin_fp((x * 6) / 1 + band * 401 + (y * 3)) + WP_FP_ONE) >> 1;
                i32 f1 = (WP_FP_ONE >> 1) + (x_wave >> 1);
                i32 f2 = (WP_FP_ONE >> 1) + (wave >> 1);
                i32 intensity = (i32)((((i64)falloff * f1) >> WP_FP_SHIFT) * f2 >> WP_FP_SHIFT);

                color_t aurora_color = wallpaper_color_lerp(emerald_mid, emerald_light, intensity);
                aurora_color = wallpaper_color_lerp(aurora_color, teal_accent, (intensity * 3) / 10);

                blend_additive_fp(&wp->buffer[y * wp->width + x], aurora_color,
                                  (intensity * 6) / 10, (intensity * 8) / 10, (intensity * 4) / 10);
            }
        }
    }

    // Stars - sparse bright points
    for (int i = 0; i < 150; i++) {
        int sx = (int)(hash32((u32)i * 73856093U) % (u32)wp->width);
        int sy = (int)(hash32((u32)i * 19349663U) % (u32)(wp->height / 2));
        if (sy < wp->height) {
            u32 hval = hash32((u32)i * 83492791U) & 0xFF;
            int v = 102 + (int)((hval * 153U) / 255U);
            wp->buffer[sy * wp->width + sx] = 0xFF000000U | ((u32)v << 16) | ((u32)v << 8) | (u32)v;
        }
    }

    wp->dirty = 0;
    wp->generated = 1;
}

// Obsidian Peaks - jagged mountains under starlight
void wallpaper_gen_mountains(struct wallpaper* wp) {
    if (!wp || !wp->buffer || wp->width <= 0 || wp->height <= 0) return;

    color_t sky = 0xFF0A1418;
    color_t mountain_dark = 0xFF050A0D;
    color_t mountain_mid = 0xFF0F1E24;
    color_t highlight = 0xFF1A2E36;

    // Sky gradient
    for (int y = 0; y < wp->height; y++) {
        i32 t = (y * WP_FP_ONE) / wp->height;
        color_t c = wallpaper_color_lerp(sky, 0xFF060D12, t / 2);
        for (int x = 0; x < wp->width; x++) {
            wp->buffer[y * wp->width + x] = c;
        }
    }

    // Mountain layers (back to front)
    struct { i32 height_permille; i32 freq_fp; color_t color; i32 alpha_fp; } layers[] = {
        { 700, 12, mountain_dark, (3 * WP_FP_ONE) / 10 },
        { 550, 20, mountain_mid,  (5 * WP_FP_ONE) / 10 },
        { 400, 33, highlight,     (7 * WP_FP_ONE) / 10 },
    };

    for (int li = 0; li < 3; li++) {
        for (int x = 0; x < wp->width; x++) {
            i32 nx = x * layers[li].freq_fp;
            i32 h = fbm_fp(nx, 0, 5, WP_FP_ONE / 2, 2 * WP_FP_ONE, li * 1000);
            int peak_y = wp->height - (int)(((i64)h * wp->height * layers[li].height_permille) / (1000LL * WP_FP_ONE));
            if (peak_y < 0) peak_y = 0;

            for (int y = peak_y; y < wp->height; y++) {
                i32 dy = ((y - peak_y) * WP_FP_ONE) / wp->height;
                i32 factor = WP_FP_ONE - 2 * dy;
                if (factor <= 0) continue;
                i32 alpha = (i32)(((i64)layers[li].alpha_fp * factor) >> WP_FP_SHIFT);
                blend_additive_fp(&wp->buffer[y * wp->width + x], layers[li].color, alpha, alpha, alpha);
            }
        }
    }

    // Stars
    for (int i = 0; i < 200; i++) {
        int sx = (int)(hash32((u32)i * 73856093U + 1U) % (u32)wp->width);
        int sy = (int)(hash32((u32)i * 19349663U + 1U) % (u32)(wp->height / 3));
        u32 hval = hash32((u32)i * 83492791U + 1U) & 0xFF;
        int v = 51 + (int)((hval * 204U) / 255U);
        wp->buffer[sy * wp->width + sx] = 0xFF000000U | ((u32)v << 16) | ((u32)v << 8) | (u32)v;
    }

    wp->dirty = 0;
    wp->generated = 1;
}

// Teal Horizon - calm waters meeting dark horizon
void wallpaper_gen_horizon(struct wallpaper* wp) {
    if (!wp || !wp->buffer || wp->width <= 0 || wp->height <= 0) return;

    color_t deep_teal = 0xFF081618;
    color_t teal_mid = 0xFF0F2A2A;
    color_t teal_light = 0xFF144D4D;
    color_t horizon_line = 0xFF0D9488;
    color_t sky_top = 0xFF061014;

    // Sky (top 40%)
    int horizon_y = (wp->height * 4) / 10;
    for (int y = 0; y < horizon_y; y++) {
        i32 t = (y * WP_FP_ONE) / horizon_y;
        color_t c = wallpaper_color_lerp(sky_top, 0xFF081216, t);
        for (int x = 0; x < wp->width; x++) {
            wp->buffer[y * wp->width + x] = c;
        }
    }

    // Horizon glow line
    for (int x = 0; x < wp->width; x++) {
        int wave = (sin_fp(x * 11) * 3) / WP_FP_ONE;
        int gy = horizon_y + wave;
        if (gy >= 0 && gy < wp->height) {
            wp->buffer[gy * wp->width + x] = horizon_line;
            if (gy > 0) wp->buffer[(gy - 1) * wp->width + x] = wallpaper_color_lerp(horizon_line, teal_light, WP_FP_ONE / 2);
            if (gy < wp->height - 1) wp->buffer[(gy + 1) * wp->width + x] = wallpaper_color_lerp(horizon_line, teal_mid, WP_FP_ONE / 2);
        }
    }

    // Water (bottom 60%) - reflective with subtle waves
    for (int y = horizon_y; y < wp->height; y++) {
        i32 t = ((y - horizon_y) * WP_FP_ONE) / (wp->height - horizon_y);
        color_t base = wallpaper_color_lerp(teal_mid, deep_teal, t);
        for (int x = 0; x < wp->width; x++) {
            i32 s = sin_fp(x * 46 + y * 17);
            color_t c = base;
            if (s > (WP_FP_ONE * 98) / 100) {
                c = wallpaper_color_lerp(c, teal_light, (3 * WP_FP_ONE) / 10);
            }
            wp->buffer[y * wp->width + x] = c;
        }
    }

    wp->dirty = 0;
    wp->generated = 1;
}

// Midnight Ridge - ridge silhouettes against deep sky
void wallpaper_gen_ridge(struct wallpaper* wp) {
    if (!wp || !wp->buffer || wp->width <= 0 || wp->height <= 0) return;

    color_t midnight = 0xFF061014;
    color_t ridge_1 = 0xFF0A181C;
    color_t ridge_2 = 0xFF0D2024;
    color_t ridge_3 = 0xFF10282C;
    color_t accent = 0xFF10B981;

    // Deep midnight sky with subtle gradient
    for (int y = 0; y < wp->height; y++) {
        i32 t = (y * WP_FP_ONE) / wp->height;
        color_t c = wallpaper_color_lerp(midnight, 0xFF04080A, (t * 3) / 10);
        for (int x = 0; x < wp->width; x++) {
            wp->buffer[y * wp->width + x] = c;
        }
    }

    // Multiple ridge layers
    for (int layer = 0; layer < 4; layer++) {
        int height_base_pct = 45 + layer * 10;
        i32 freq_fp = 8 + layer * 6;
        color_t ridge_color = (layer == 0) ? ridge_1 : (layer == 1 ? ridge_2 : ridge_3);
        int band_h = (wp->height * 15) / 100;
        if (band_h < 1) band_h = 1;

        for (int x = 0; x < wp->width; x++) {
            i32 nx = x * freq_fp;
            i32 h = fbm_fp(nx, layer * 100 * WP_FP_ONE, 4, (55 * WP_FP_ONE) / 100, (21 * WP_FP_ONE) / 10, layer * 2000);
            int ridge_y = wp->height - (int)(((i64)h * wp->height * 35) / (100LL * WP_FP_ONE)) - (wp->height * height_base_pct) / 100;
            if (ridge_y < 0) ridge_y = 0;

            for (int y = ridge_y; y < wp->height; y++) {
                i32 dy = ((y - ridge_y) * WP_FP_ONE) / band_h;
                if (dy > WP_FP_ONE) break;
                i32 alpha = (i32)(((i64)(WP_FP_ONE - smoothstep_fp(dy)) * (40 + layer * 15)) / 100);
                blend_additive_fp(&wp->buffer[y * wp->width + x], ridge_color, alpha, alpha, alpha);
            }
        }
    }

    // Emerald accent line on top ridge
    for (int x = 0; x < wp->width; x++) {
        i32 nx = x * 8;
        i32 h = fbm_fp(nx, 0, 4, (55 * WP_FP_ONE) / 100, (21 * WP_FP_ONE) / 10, 0);
        int ridge_y = wp->height - (int)(((i64)h * wp->height * 35) / (100LL * WP_FP_ONE)) - (wp->height * 45) / 100;
        if (ridge_y > 0 && ridge_y < wp->height) {
            wp->buffer[ridge_y * wp->width + x] = accent;
        }
    }

    // Sparse stars
    for (int i = 0; i < 100; i++) {
        int sx = (int)(hash32((u32)i * 73856093U + 2U) % (u32)wp->width);
        int sy = (int)(hash32((u32)i * 19349663U + 2U) % (u32)(wp->height / 2));
        u32 hval = hash32((u32)i * 83492791U + 2U) & 0xFF;
        int v = 60 + (int)((hval * 100U) / 255U);
        wp->buffer[sy * wp->width + sx] = 0xFF000000U | ((u32)v << 16) | ((u32)v << 8) | (u32)v;
    }

    wp->dirty = 0;
    wp->generated = 1;
}

// Nordic Mist - soft mist over fjords
void wallpaper_gen_mist(struct wallpaper* wp) {
    if (!wp || !wp->buffer || wp->width <= 0 || wp->height <= 0) return;

    color_t mist_bg = 0xFF0A1216;
    color_t mist_mid = 0xFF101A1E;
    color_t mist_light = 0xFF182428;
    color_t water = 0xFF081014;
    color_t highlight = 0xFF2A3A3E;

    // Misty atmosphere
    for (int y = 0; y < wp->height; y++) {
        i32 t = (y * WP_FP_ONE) / wp->height;
        color_t c = wallpaper_color_lerp(mist_bg, mist_mid, (t * 6) / 10);
        for (int x = 0; x < wp->width; x++) {
            wp->buffer[y * wp->width + x] = c;
        }
    }

    // Mist layers - soft horizontal bands
    for (int layer = 0; layer < 6; layer++) {
        int center_y = (wp->height * (20 + layer * 12)) / 100;
        int thickness = (wp->height * 8) / 100;
        if (thickness < 1) thickness = 1;

        for (int y = 0; y < wp->height; y++) {
            int ady = y - center_y;
            if (ady < 0) ady = -ady;
            i32 dy = (ady * WP_FP_ONE) / thickness;
            if (dy > (WP_FP_ONE * 3) / 2) continue;
            i32 alpha = ((WP_FP_ONE - smoothstep_fp((dy * 2) / 3)) * 15) / 100;

            color_t mist_color = (layer % 2 == 0) ? mist_light : highlight;
            for (int x = 0; x < wp->width; x++) {
                i32 wave = (sin_fp(x * 5 + layer * 860 + y * 1) + WP_FP_ONE) >> 1;
                i32 local_alpha = (i32)(((i64)alpha * ((WP_FP_ONE >> 1) + (wave >> 1))) >> WP_FP_SHIFT);
                blend_additive_fp(&wp->buffer[y * wp->width + x], mist_color, local_alpha, local_alpha, local_alpha);
            }
        }
    }

    // Fjord water reflections (bottom)
    int water_start = (wp->height * 7) / 10;
    for (int y = water_start; y < wp->height; y++) {
        i32 t = ((y - water_start) * WP_FP_ONE) / (wp->height - water_start);
        color_t base = wallpaper_color_lerp(water, 0xFF05080A, t);
        for (int x = 0; x < wp->width; x++) {
            i32 refl = (sin_fp(x * 11 + y * 6) * 2) / 100;
            uint32_t* ptr = &wp->buffer[y * wp->width + x];
            *ptr = base;
            if (refl > 0) {
                blend_additive_fp(ptr, highlight, refl, refl, refl);
            }
        }
    }

    wp->dirty = 0;
    wp->generated = 1;
}

// Solaris Dusk - golden dusk light on dark landscapes
void wallpaper_gen_solaris(struct wallpaper* wp) {
    if (!wp || !wp->buffer || wp->width <= 0 || wp->height <= 0) return;

    color_t dusk_dark = 0xFF10180C;
    color_t dusk_mid = 0xFF1A2010;
    color_t gold = 0xFFF59E0B;
    color_t gold_light = 0xFFFBBF24;
    color_t silhouette = 0xFF0A0D06;

    // Dusk sky gradient
    for (int y = 0; y < wp->height; y++) {
        i32 t = (y * WP_FP_ONE) / wp->height;
        color_t c = wallpaper_color_lerp(dusk_dark, dusk_mid, (t * 4) / 10);
        for (int x = 0; x < wp->width; x++) {
            wp->buffer[y * wp->width + x] = c;
        }
    }

    // Sun glow at horizon
    int sun_y = (wp->height * 3) / 4;
    int sun_x = wp->width / 2;
    int rx = (wp->width * 3) / 10;
    int ry = wp->height / 4;
    if (rx < 1) rx = 1;
    if (ry < 1) ry = 1;

    for (int y = 0; y < wp->height; y++) {
        i32 dy = ((y - sun_y) * 256) / ry;
        for (int x = 0; x < wp->width; x++) {
            i32 dx = ((x - sun_x) * 256) / rx;
            u32 dist_q8 = isqrt32((u32)(dx * dx + dy * dy));
            if (dist_q8 < 256) {
                i32 dist_fp = (i32)(dist_q8 << (WP_FP_SHIFT - 8));
                i32 intensity = ((WP_FP_ONE - smoothstep_fp(dist_fp)) * 6) / 10;
                color_t glow = wallpaper_color_lerp(gold, gold_light, intensity);
                blend_additive_fp(&wp->buffer[y * wp->width + x], glow,
                                  intensity, (intensity * 7) / 10, (intensity * 2) / 10);
            }
        }
    }

    // Silhouette landscape
    int blend_h = wp->height / 10;
    if (blend_h < 1) blend_h = 1;
    for (int x = 0; x < wp->width; x++) {
        i32 nx = x * 20;
        i32 h = fbm_fp(nx, 0, 4, WP_FP_ONE / 2, 2 * WP_FP_ONE, 999);
        int ground_y = wp->height - (int)(((i64)h * wp->height * 2) / (10LL * WP_FP_ONE)) - (wp->height * 15) / 100;
        if (ground_y < 0) ground_y = 0;

        for (int y = ground_y; y < wp->height; y++) {
            i32 dy = ((y - ground_y) * WP_FP_ONE) / blend_h;
            i32 alpha = (dy >= WP_FP_ONE) ? WP_FP_ONE : smoothstep_fp(dy);
            wp->buffer[y * wp->width + x] = wallpaper_color_lerp(wp->buffer[y * wp->width + x], silhouette, alpha);
        }
    }

    wp->dirty = 0;
    wp->generated = 1;
}

// ============================================================================
// Noise Functions (Q12 Fixed-Point)
// ============================================================================

i32 noise2d_fp(i32 x_fp, i32 y_fp, int seed) {
    i32 ix = x_fp >> WP_FP_SHIFT;
    i32 iy = y_fp >> WP_FP_SHIFT;
    i32 fx = x_fp & (WP_FP_ONE - 1);
    i32 fy = y_fp & (WP_FP_ONE - 1);

    uint32_t h00 = hash32((u32)(ix + iy * 57) ^ (u32)seed);
    uint32_t h10 = hash32((u32)(ix + 1 + iy * 57) ^ (u32)seed);
    uint32_t h01 = hash32((u32)(ix + (iy + 1) * 57) ^ (u32)seed);
    uint32_t h11 = hash32((u32)(ix + 1 + (iy + 1) * 57) ^ (u32)seed);

    i32 u = smoothstep_fp(fx);
    i32 v = smoothstep_fp(fy);

    i32 v0 = (i32)((h00 & 0xFFFFU) >> 4);
    i32 v1 = (i32)((h10 & 0xFFFFU) >> 4);
    i32 v2 = (i32)((h01 & 0xFFFFU) >> 4);
    i32 v3 = (i32)((h11 & 0xFFFFU) >> 4);

    i32 i0 = v0 + (((v1 - v0) * u) >> WP_FP_SHIFT);
    i32 i1 = v2 + (((v3 - v2) * u) >> WP_FP_SHIFT);

    return i0 + (((i1 - i0) * v) >> WP_FP_SHIFT);
}

i32 fbm_fp(i32 x_fp, i32 y_fp, int octaves, i32 persistence_fp, i32 lacunarity_fp, int seed) {
    i64 value = 0;
    i32 amplitude = WP_FP_ONE;
    i32 frequency = WP_FP_ONE;
    i64 max_value = 0;

    for (int i = 0; i < octaves; i++) {
        i32 sx = (i32)(((i64)x_fp * frequency) >> WP_FP_SHIFT);
        i32 sy = (i32)(((i64)y_fp * frequency) >> WP_FP_SHIFT);
        value += ((i64)noise2d_fp(sx, sy, seed + i) * amplitude) >> WP_FP_SHIFT;
        max_value += amplitude;
        amplitude = (i32)(((i64)amplitude * persistence_fp) >> WP_FP_SHIFT);
        frequency = (i32)(((i64)frequency * lacunarity_fp) >> WP_FP_SHIFT);
    }

    if (max_value == 0) return 0;
    return (i32)((value << WP_FP_SHIFT) / max_value);
}

// ============================================================================
// Core Wallpaper Engine
// ============================================================================

void wallpaper_init(int screen_width, int screen_height) {
    g_screen_width = screen_width;
    g_screen_height = screen_height;
    g_wallpaper_count = 0;
    g_current_wallpaper_index = 0;

    serial_puts("Initializing Spotlight Wallpaper Engine...\n");

    // Wallpaper 1: Emerald Aurora
    struct wallpaper* wp = &g_wallpapers[g_wallpaper_count++];
    wp->id = WALLPAPER_TYPE_AURORA;
    strncpy(wp->name, "Emerald Aurora", sizeof(wp->name) - 1);
    strncpy(wp->description, "Deep emerald aurora over obsidian peaks", sizeof(wp->description) - 1);
    wp->preview_color = 0xFF070B0E;
    wp->width = screen_width;
    wp->height = screen_height;
    wallpaper_alloc_buffer(wp);

    // Wallpaper 2: Obsidian Peaks
    wp = &g_wallpapers[g_wallpaper_count++];
    wp->id = WALLPAPER_TYPE_MOUNTAINS;
    strncpy(wp->name, "Obsidian Peaks", sizeof(wp->name) - 1);
    strncpy(wp->description, "Jagged obsidian mountains under starlight", sizeof(wp->description) - 1);
    wp->preview_color = 0xFF0A1418;
    wp->width = screen_width;
    wp->height = screen_height;
    wallpaper_alloc_buffer(wp);

    // Wallpaper 3: Teal Horizon
    wp = &g_wallpapers[g_wallpaper_count++];
    wp->id = WALLPAPER_TYPE_HORIZON;
    strncpy(wp->name, "Teal Horizon", sizeof(wp->name) - 1);
    strncpy(wp->description, "Calm teal waters meeting dark horizon", sizeof(wp->description) - 1);
    wp->preview_color = 0xFF081618;
    wp->width = screen_width;
    wp->height = screen_height;
    wallpaper_alloc_buffer(wp);

    // Wallpaper 4: Midnight Ridge
    wp = &g_wallpapers[g_wallpaper_count++];
    wp->id = WALLPAPER_TYPE_RIDGE;
    strncpy(wp->name, "Midnight Ridge", sizeof(wp->name) - 1);
    strncpy(wp->description, "Midnight ridge silhouettes against deep sky", sizeof(wp->description) - 1);
    wp->preview_color = 0xFF061014;
    wp->width = screen_width;
    wp->height = screen_height;
    wallpaper_alloc_buffer(wp);

    // Wallpaper 5: Nordic Mist
    wp = &g_wallpapers[g_wallpaper_count++];
    wp->id = WALLPAPER_TYPE_MIST;
    strncpy(wp->name, "Nordic Mist", sizeof(wp->name) - 1);
    strncpy(wp->description, "Soft nordic mist over fjords", sizeof(wp->description) - 1);
    wp->preview_color = 0xFF0A1216;
    wp->width = screen_width;
    wp->height = screen_height;
    wallpaper_alloc_buffer(wp);

    // Wallpaper 6: Solaris Dusk
    wp = &g_wallpapers[g_wallpaper_count++];
    wp->id = WALLPAPER_TYPE_SOLARIS;
    strncpy(wp->name, "Solaris Dusk", sizeof(wp->name) - 1);
    strncpy(wp->description, "Golden dusk light on dark landscapes", sizeof(wp->description) - 1);
    wp->preview_color = 0xFF10180C;
    wp->width = screen_width;
    wp->height = screen_height;
    wallpaper_alloc_buffer(wp);

    serial_printf("  Created %d wallpapers at %dx%d\n", g_wallpaper_count, screen_width, screen_height);

    // Generate first wallpaper immediately
    wallpaper_generate(0);
}

void wallpaper_generate(int index) {
    if (index < 0 || index >= g_wallpaper_count) return;

    struct wallpaper* wp = &g_wallpapers[index];
    if (!wp->buffer) {
        wallpaper_alloc_buffer(wp);
    }
    if (!wp->buffer) return;

    serial_printf("Generating wallpaper %d: %s...\n", index, wp->name);

    switch (wp->id) {
        case WALLPAPER_TYPE_AURORA:
            wallpaper_gen_aurora(wp);
            break;
        case WALLPAPER_TYPE_MOUNTAINS:
            wallpaper_gen_mountains(wp);
            break;
        case WALLPAPER_TYPE_HORIZON:
            wallpaper_gen_horizon(wp);
            break;
        case WALLPAPER_TYPE_RIDGE:
            wallpaper_gen_ridge(wp);
            break;
        case WALLPAPER_TYPE_MIST:
            wallpaper_gen_mist(wp);
            break;
        case WALLPAPER_TYPE_SOLARIS:
            wallpaper_gen_solaris(wp);
            break;
        default:
            wallpaper_gen_solid(wp, wp->preview_color);
            break;
    }

    serial_puts("  Done\n");
}

uint32_t* wallpaper_get_current_buffer(void) {
    struct wallpaper* wp = &g_wallpapers[g_current_wallpaper_index];
    if (wp->dirty || !wp->generated) {
        wallpaper_generate(g_current_wallpaper_index);
    }
    return wp->buffer;
}

struct wallpaper* wallpaper_get_current(void) {
    return &g_wallpapers[g_current_wallpaper_index];
}

void wallpaper_next(void) {
    g_current_wallpaper_index = (g_current_wallpaper_index + 1) % g_wallpaper_count;
    wallpaper_generate(g_current_wallpaper_index);
}

void wallpaper_prev(void) {
    g_current_wallpaper_index = (g_current_wallpaper_index - 1 + g_wallpaper_count) % g_wallpaper_count;
    wallpaper_generate(g_current_wallpaper_index);
}

void wallpaper_set(int index) {
    if (index >= 0 && index < g_wallpaper_count) {
        g_current_wallpaper_index = index;
        wallpaper_generate(g_current_wallpaper_index);
    }
}

int wallpaper_get_count(void) {
    return g_wallpaper_count;
}

struct wallpaper* wallpaper_get(int index) {
    if (index >= 0 && index < g_wallpaper_count) {
        return &g_wallpapers[index];
    }
    return NULL;
}

void wallpaper_regenerate_current(void) {
    struct wallpaper* wp = &g_wallpapers[g_current_wallpaper_index];
    wp->dirty = 1;
    wallpaper_generate(g_current_wallpaper_index);
}

void wallpaper_regenerate_all(int new_width, int new_height) {
    g_screen_width = new_width;
    g_screen_height = new_height;

    for (int i = 0; i < g_wallpaper_count; i++) {
        struct wallpaper* wp = &g_wallpapers[i];
        wp->width = new_width;
        wp->height = new_height;
        wallpaper_alloc_buffer(wp);
        wallpaper_generate(i);
    }
}

void wallpaper_draw(struct graphics_context* ctx) {
    uint32_t* buffer = wallpaper_get_current_buffer();
    if (!buffer) return;

    // Draw full-screen wallpaper
    for (int y = 0; y < g_screen_height; y++) {
        for (int x = 0; x < g_screen_width; x++) {
            uint32_t color = buffer[y * g_screen_width + x];
            graphics_put_pixel(ctx, x, y, color);
        }
    }
}

void wallpaper_shutdown(void) {
    for (int i = 0; i < g_wallpaper_count; i++) {
        if (g_wallpapers[i].buffer) {
            kfree(g_wallpapers[i].buffer);
            g_wallpapers[i].buffer = NULL;
        }
    }
    g_wallpaper_count = 0;
    serial_puts("Wallpaper engine shutdown\n");
}

// ============================================================================
// Shell Commands
// ============================================================================

void wallpaper_cmd_list(int argc, char* argv[]) {
    (void)argc; (void)argv;
    serial_puts("Available wallpapers:\n");
    for (int i = 0; i < g_wallpaper_count; i++) {
        char marker = (i == g_current_wallpaper_index) ? '*' : ' ';
        serial_printf(" %c [%d] %s - %s\n", marker, i, g_wallpapers[i].name, g_wallpapers[i].description);
    }
}

void wallpaper_cmd_set(int argc, char* argv[]) {
    if (argc < 2) {
        serial_puts("Usage: wallpaper set <index>\n");
        return;
    }
    int index = atoi(argv[1]);
    if (index >= 0 && index < g_wallpaper_count) {
        wallpaper_set(index);
        serial_printf("Wallpaper set to: %s\n", g_wallpapers[index].name);
    } else {
        serial_printf("Invalid index. Range: 0-%d\n", g_wallpaper_count - 1);
    }
}

void wallpaper_cmd_next(int argc, char* argv[]) {
    (void)argc; (void)argv;
    wallpaper_next();
    serial_printf("Next wallpaper: %s\n", g_wallpapers[g_current_wallpaper_index].name);
}

void wallpaper_cmd_prev(int argc, char* argv[]) {
    (void)argc; (void)argv;
    wallpaper_prev();
    serial_printf("Previous wallpaper: %s\n", g_wallpapers[g_current_wallpaper_index].name);
}

void wallpaper_cmd_current(int argc, char* argv[]) {
    (void)argc; (void)argv;
    struct wallpaper* wp = wallpaper_get_current();
    serial_printf("Current: [%d] %s - %s\n", g_current_wallpaper_index, wp->name, wp->description);
}