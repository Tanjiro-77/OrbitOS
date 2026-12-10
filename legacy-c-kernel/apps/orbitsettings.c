/*
 * OrbitOS Settings Application (OrbitSettings) Implementation
 * System configuration UI with 4 pages: General, Display, Wallpaper, About
 */

#include "orbitsettings.h"
#include "serial.h"
#include "string.h"
#include "heap.h"
#include "timer.h"
#include "graphics.h"
#include "window.h"
#include "font.h"
#include "shell.h"
#include "vfs.h"
#include "wallpaper.h"
#include "kernel.h"
#include "keyboard.h"
#include "compositor.h"
#include "pmm.h"

// ============================================================================
// Color Tokens (from IDENTITY.md / TOKENS.md)
// ============================================================================

#define COL_OBSIDIAN_BG           0xFF070B0E
#define COL_DEEP_EMERALD_GLOW     0xFF0B1F1A
#define COL_GLASS_SURFACE         0xD60D141A  // 84% opacity
#define COL_WINDOW_SURFACE        0xE6101820  // 90% opacity
#define COL_ELEVATED_SURFACE      0xF016222C  // 94% opacity
#define COL_BORDER                0xFF233442
#define COL_ACCENT_EMERALD        0xFF10B981
#define COL_ACCENT_HOVER          0xFF34D399
#define COL_ACCENT_PRESSED        0xFF059669
#define COL_ACCENT_CYAN           0xFF06B6D4
#define COL_ACCENT_AMBER          0xFFF59E0B
#define COL_TEXT_PRIMARY          0xFFF4F7FB
#define COL_TEXT_SECONDARY        0xFF94A3B8
#define COL_TEXT_MUTED            0xFF6C7086
#define COL_DANGER                0xFFEF4444
#define COL_SUCCESS               0xFF10B981

// ============================================================================
// Global State
// ============================================================================

struct orbitsettings_state g_orbitsettings = {0};
static struct font* g_settings_font = NULL;

// Sidebar items
static const char* g_page_titles[ORBITSETTINGS_PAGES] = {
    "General",
    "Display",
    "Wallpaper",
    "About"
};

static const char* g_page_icons[ORBITSETTINGS_PAGES] = {
    "\xe2\x9a\x99",   // Gear
    "\xe2\x96\xa1",   // Monitor
    "\xe2\x9c\x8d",   // Image
    "\xe2\x84\xb9"    // Info
};

// Accent colors
static const color_t g_accent_colors[] = {
    COL_ACCENT_EMERALD,
    COL_ACCENT_CYAN,
    COL_ACCENT_AMBER
};

static const char* g_accent_names[] = {
    "Emerald",
    "Cyan",
    "Amber"
};

// Scale options
static const int g_scale_options[] = { 100, 125, 150, 175, 200 };
static const int g_scale_count = 5;

// Refresh rate options
static const int g_refresh_options[] = { 60, 75, 120, 144 };
static const int g_refresh_count = 4;

// Rotate interval options
static const int g_rotate_options[] = { 5, 15, 30, 60 };
static const int g_rotate_count = 4;

// ============================================================================
// Helper Functions
// ============================================================================

static void draw_sidebar_item(struct graphics_context* ctx, int index, int x, int y, int w, int active, int hover) {
    struct rect r = { x, y, (u32)w, (u32)ORBITSETTINGS_ITEM_HEIGHT };
    color_t bg = active ? COL_ACCENT_EMERALD : (hover ? COL_GLASS_SURFACE : 0);
    color_t fg = active ? COL_OBSIDIAN_BG : COL_TEXT_PRIMARY;

    if (bg) graphics_fill_rounded_rect(ctx, r, 10, bg);
    graphics_draw_text(ctx, g_settings_font, 14, x + 48, y + 12, g_page_titles[index], fg);
    graphics_draw_text(ctx, g_settings_font, 20, x + 14, y + 10, g_page_icons[index], fg);
}

static void draw_toggle(struct graphics_context* ctx, int x, int y, int w, int h_unused, int value, const char* label, const char* desc) {
    (void)h_unused;
    // Label
    graphics_draw_text(ctx, g_settings_font, 14, x, y, label, COL_TEXT_PRIMARY);
    if (desc) {
        graphics_draw_text(ctx, g_settings_font, 11, x, y + 20, desc, COL_TEXT_MUTED);
    }

    // Toggle track
    int track_w = 56;
    int track_h = 28;
    int track_x = x + w - track_w;
    int track_y = y + (ORBITSETTINGS_ITEM_HEIGHT - track_h) / 2;
    struct rect track = { track_x, track_y, (u32)track_w, (u32)track_h };
    color_t track_color = value ? COL_ACCENT_EMERALD : COL_BORDER;
    graphics_fill_rounded_rect(ctx, track, 14, track_color);

    // Toggle thumb
    int thumb = 22;
    int thumb_x = value ? track_x + track_w - thumb - 3 : track_x + 3;
    int thumb_y = track_y + 3;
    struct rect thumb_r = { thumb_x, thumb_y, (u32)thumb, (u32)thumb };
    graphics_fill_rounded_rect(ctx, thumb_r, 11, 0xFFFFFFFF);
}

static void draw_slider(struct graphics_context* ctx, int x, int y, int w, int* value_ptr, int min, int max, const char* label, const char* unit) {
    int value = *value_ptr;
    graphics_draw_text(ctx, g_settings_font, 14, x, y, label, COL_TEXT_PRIMARY);

    char val_str[32];
    snprintf(val_str, sizeof(val_str), "%d%s", value, unit);
    graphics_draw_text(ctx, g_settings_font, 14, x + w - 80, y, val_str, COL_TEXT_SECONDARY);

    int track_y = y + 24;
    int track_h = 6;
    int track_w = w - 40;
    int track_x = x;

    struct rect track = { track_x, track_y, (u32)track_w, (u32)track_h };
    graphics_fill_rounded_rect(ctx, track, 3, COL_BORDER);

    int fill_w = (int)((value - min) * track_w / (max - min));
    if (fill_w > 0) {
        struct rect fill = { track_x, track_y, (u32)fill_w, (u32)track_h };
        graphics_fill_rounded_rect(ctx, fill, 3, COL_ACCENT_EMERALD);
    }

    int handle_x = track_x + fill_w - 5;
    int handle_y = track_y - 2;
    struct rect handle = { handle_x, handle_y, 10, 14 };
    graphics_fill_rounded_rect(ctx, handle, 3, COL_ACCENT_EMERALD);
}

static void draw_dropdown(struct graphics_context* ctx, int x, int y, int w, const char* label, int current, const char** options, int count_unused) {
    (void)count_unused;
    graphics_draw_text(ctx, g_settings_font, 14, x, y, label, COL_TEXT_PRIMARY);

    int dropdown_w = 180;
    int dropdown_h = 36;
    int dropdown_x = x + w - dropdown_w;
    int dropdown_y = y;

    struct rect dropdown = { dropdown_x, dropdown_y, (u32)dropdown_w, (u32)dropdown_h };
    graphics_fill_rounded_rect(ctx, dropdown, 8, COL_GLASS_SURFACE);
    graphics_draw_rounded_rect(ctx, dropdown, 8, COL_BORDER);

    graphics_draw_text(ctx, g_settings_font, 13, dropdown_x + 12, dropdown_y + 8, options[current], COL_TEXT_PRIMARY);
    graphics_draw_text(ctx, g_settings_font, 14, dropdown_x + dropdown_w - 28, dropdown_y + 8, "\xe2\x96\xbc", COL_TEXT_MUTED); // Down arrow
}

static void draw_section_header(struct graphics_context* ctx, int x, int y, const char* title) {
    graphics_draw_text(ctx, g_settings_font, 18, x, y, title, COL_TEXT_PRIMARY);
    graphics_draw_rect(ctx, (struct rect){ x, y + 28, 60, 2 }, COL_ACCENT_EMERALD);
}

static int hit_test_toggle(int x, int y, int w, int mx, int my) {
    int track_w = 56;
    int track_h = 28;
    int track_x = x + w - track_w;
    int track_y = y + (ORBITSETTINGS_ITEM_HEIGHT - track_h) / 2;
    return mx >= track_x && mx < track_x + track_w && my >= track_y && my < track_y + track_h;
}

static int hit_test_slider(int x, int y, int w, int mx, int my) {
    int track_y = y + 24;
    int track_h = 14; // Including handle
    int track_w = w - 40;
    return mx >= x && mx < x + track_w && my >= track_y && my < track_y + track_h;
}

// ============================================================================
// Page Renderers
// ============================================================================

static void render_general(struct graphics_context* ctx, int x, int y, int w, int h_unused) {
    (void)h_unused;
    int cx = x + ORBITSETTINGS_CONTENT_PADDING;
    int cy = y + ORBITSETTINGS_CONTENT_PADDING;
    int cw = w - 2 * ORBITSETTINGS_CONTENT_PADDING;

    // Startup section
    draw_section_header(ctx, cx, cy, "Startup");
    cy += 40;

    draw_toggle(ctx, cx, cy, cw, ORBITSETTINGS_ITEM_HEIGHT,
                g_orbitsettings.general.auto_login, "Auto-login", "Skip installer and OOBE on boot");
    cy += ORBITSETTINGS_ITEM_HEIGHT + 8;

    draw_toggle(ctx, cx, cy, cw, ORBITSETTINGS_ITEM_HEIGHT,
                g_orbitsettings.general.show_hidden, "Show hidden files", "Display dotfiles in OrbitFiles");
    cy += ORBITSETTINGS_ITEM_HEIGHT + ORBITSETTINGS_SECTION_GAP;

    // Appearance section
    draw_section_header(ctx, cx, cy, "Appearance");
    cy += 40;

    draw_toggle(ctx, cx, cy, cw, ORBITSETTINGS_ITEM_HEIGHT,
                g_orbitsettings.general.animations_enabled, "Animations", "Enable UI transitions and effects");
    cy += ORBITSETTINGS_ITEM_HEIGHT + 8;

    // Accent dropdown
    graphics_draw_text(ctx, g_settings_font, 14, cx, cy, "Accent Color", COL_TEXT_PRIMARY);
    int dropdown_w = 180;
    int dropdown_x = cx + cw - dropdown_w;
    struct rect dropdown = { dropdown_x, cy, (u32)dropdown_w, 36 };
    graphics_fill_rounded_rect(ctx, dropdown, 8, COL_GLASS_SURFACE);
    graphics_draw_rounded_rect(ctx, dropdown, 8, COL_BORDER);
    graphics_draw_text(ctx, g_settings_font, 13, dropdown_x + 12, cy + 8, g_accent_names[g_orbitsettings.general.accent_index], COL_TEXT_PRIMARY);
    graphics_draw_text(ctx, g_settings_font, 14, dropdown_x + dropdown_w - 28, cy + 8, "\xe2\x96\xbc", COL_TEXT_MUTED);

    // Accent color swatches
    for (int i = 0; i < 3; i++) {
        int sx = cx + i * 44;
        int sy = cy + 44;
        struct rect swatch = { sx, sy, 36, 36 };
        graphics_fill_rounded_rect(ctx, swatch, 8, g_accent_colors[i]);
        if (i == g_orbitsettings.general.accent_index) {
            graphics_draw_rounded_rect(ctx, swatch, 8, COL_ACCENT_EMERALD);
            graphics_draw_text(ctx, g_settings_font, 16, sx + 8, sy + 6, "\xe2\x9c\x93", COL_OBSIDIAN_BG); // Checkmark
        }
    }
    cy += 100 + ORBITSETTINGS_SECTION_GAP;

    // Behavior section
    draw_section_header(ctx, cx, cy, "Behavior");
    cy += 40;

    draw_toggle(ctx, cx, cy, cw, ORBITSETTINGS_ITEM_HEIGHT,
                1, "Single-click to open", "Open items with one click (otherwise double-click)");
}

static void render_display(struct graphics_context* ctx, int x, int y, int w, int h_unused) {
    (void)h_unused;
    int cx = x + ORBITSETTINGS_CONTENT_PADDING;
    int cy = y + ORBITSETTINGS_CONTENT_PADDING;
    int cw = w - 2 * ORBITSETTINGS_CONTENT_PADDING;

    // Brightness section
    draw_section_header(ctx, cx, cy, "Brightness & Color");
    cy += 40;

    draw_slider(ctx, cx, cy, cw, &g_orbitsettings.display.brightness, 0, 100, "Brightness", "%");
    cy += 60;

    draw_toggle(ctx, cx, cy, cw, ORBITSETTINGS_ITEM_HEIGHT,
                g_orbitsettings.display.night_light, "Night Light", "Reduce blue light in the evening");
    cy += ORBITSETTINGS_ITEM_HEIGHT + 8;

    if (g_orbitsettings.display.night_light) {
        draw_slider(ctx, cx, cy, cw, &g_orbitsettings.display.night_light_strength, 0, 100, "Strength", "%");
        cy += 60;
    }
    cy += ORBITSETTINGS_SECTION_GAP;

    // Scale section
    draw_section_header(ctx, cx, cy, "Scale & Layout");
    cy += 40;

    // Scale dropdown
    char scale_options[5][8];
    for (int i = 0; i < g_scale_count; i++) {
        snprintf(scale_options[i], sizeof(scale_options[i]), "%d%%", g_scale_options[i]);
    }
    const char* scale_opts[5];
    for (int i = 0; i < 5; i++) scale_opts[i] = scale_options[i];

    draw_dropdown(ctx, cx, cy, cw, "UI Scale", g_orbitsettings.display.scale, scale_opts, g_scale_count);
    cy += 56 + ORBITSETTINGS_SECTION_GAP;

    // Refresh rate
    draw_section_header(ctx, cx, cy, "Refresh Rate");
    cy += 40;

    char refresh_opts[4][8];
    for (int i = 0; i < g_refresh_count; i++) {
        snprintf(refresh_opts[i], sizeof(refresh_opts[i]), "%d Hz", g_refresh_options[i]);
    }
    const char* refresh_opts_ptr[4];
    for (int i = 0; i < 4; i++) refresh_opts_ptr[i] = refresh_opts[i];

    draw_dropdown(ctx, cx, cy, cw, "Refresh Rate", g_orbitsettings.display.refresh_rate, refresh_opts_ptr, g_refresh_count);
}

static void render_wallpaper(struct graphics_context* ctx, int x, int y, int w, int h_unused) {
    (void)h_unused;
    int cx = x + ORBITSETTINGS_CONTENT_PADDING;
    int cy = y + ORBITSETTINGS_CONTENT_PADDING;
    int cw = w - 2 * ORBITSETTINGS_CONTENT_PADDING;

    // Current wallpaper
    draw_section_header(ctx, cx, cy, "Current Wallpaper");
    cy += 40;

    int wp_count = wallpaper_get_count();
    int current = g_orbitsettings.wallpaper.selected_wallpaper;
    if (current < 0 || current >= wp_count) current = 0;

    // Large preview
    struct wallpaper* wp = wallpaper_get(current);
    if (wp) {
        // Simple: draw a color swatch instead of actual scaling
        struct rect swatch = { cx + 10, cy + 10, (u32)(cw - 20), 180 };
        graphics_fill_rounded_rect(ctx, swatch, 12, wp->preview_color);
        graphics_draw_rounded_rect(ctx, swatch, 12, COL_BORDER);

        graphics_draw_text(ctx, g_settings_font, 16, cx + 10, cy + 200, wp->name, COL_TEXT_PRIMARY);
    }
    cy += 230 + ORBITSETTINGS_SECTION_GAP;

    // Wallpaper selection
    draw_section_header(ctx, cx, cy, "Choose Wallpaper");
    cy += 40;

    // Grid of wallpaper thumbnails
    int thumb_w = 120;
    int thumb_h = 80;
    int thumb_gap = 16;
    int cols = 4;

    for (int i = 0; i < wp_count && i < 6; i++) {
        int col = i % cols;
        int row = i / cols;
        int tx = cx + col * (thumb_w + thumb_gap);
        int ty = cy + row * (thumb_h + thumb_gap);

        struct wallpaper* wpi = wallpaper_get(i);
        if (wpi) {
            struct rect thumb = { tx, ty, (u32)thumb_w, (u32)thumb_h };
            graphics_fill_rounded_rect(ctx, thumb, 10, wpi->preview_color);
            graphics_draw_rounded_rect(ctx, thumb, 10, i == current ? COL_ACCENT_EMERALD : COL_BORDER);

            if (i == current) {
                graphics_draw_text(ctx, g_settings_font, 20, tx + thumb_w / 2 - 8, ty + thumb_h / 2 - 10, "\xe2\x9c\x93", COL_OBSIDIAN_BG);
            }

            graphics_draw_text(ctx, g_settings_font, 11, tx + 8, ty + thumb_h - 20, wpi->name, COL_TEXT_PRIMARY);
        }
    }
    cy += 2 * (thumb_h + thumb_gap) + ORBITSETTINGS_SECTION_GAP;

    // Auto-rotate section
    draw_section_header(ctx, cx, cy, "Auto-Rotate");
    cy += 40;

    draw_toggle(ctx, cx, cy, cw, ORBITSETTINGS_ITEM_HEIGHT,
                g_orbitsettings.wallpaper.auto_rotate, "Auto-rotate wallpapers", "Cycle through wallpapers automatically");
    cy += ORBITSETTINGS_ITEM_HEIGHT + 8;

    if (g_orbitsettings.wallpaper.auto_rotate) {
        draw_toggle(ctx, cx, cy, cw, ORBITSETTINGS_ITEM_HEIGHT,
                    g_orbitsettings.wallpaper.cross_fade, "Cross-fade transition", "Smooth fade between wallpapers");
        cy += ORBITSETTINGS_ITEM_HEIGHT + 8;

        // Interval dropdown
        char interval_opts[4][16];
        for (int i = 0; i < g_rotate_count; i++) {
            snprintf(interval_opts[i], sizeof(interval_opts[i]), "%d minutes", g_rotate_options[i]);
        }
        const char* interval_opts_ptr[4];
        for (int i = 0; i < 4; i++) interval_opts_ptr[i] = interval_opts[i];

        draw_dropdown(ctx, cx, cy, cw, "Rotate Interval", g_orbitsettings.wallpaper.rotate_interval, interval_opts_ptr, g_rotate_count);
    }
}

static void render_about(struct graphics_context* ctx, int x, int y, int w, int h_unused) {
    (void)h_unused;
    int cx = x + ORBITSETTINGS_CONTENT_PADDING;
    int cy = y + ORBITSETTINGS_CONTENT_PADDING;
    int cw = w - 2 * ORBITSETTINGS_CONTENT_PADDING;

    // Logo/Title
    graphics_draw_text(ctx, g_settings_font, 32, cx, cy, "OrbitOS", COL_ACCENT_EMERALD);
    cy += 44;

    graphics_draw_text(ctx, g_settings_font, 14, cx, cy, "A modern operating system built from scratch", COL_TEXT_SECONDARY);
    cy += 40;

    // Version info
    struct rect card = { cx, cy, (u32)cw, 140 };
    graphics_fill_rounded_rect(ctx, card, 12, COL_GLASS_SURFACE);
    graphics_draw_rounded_rect(ctx, card, 12, COL_BORDER);

    int tx = cx + 24;
    int ty = cy + 20;

    graphics_draw_text(ctx, g_settings_font, 13, tx, ty, "Version:", COL_TEXT_MUTED);
    graphics_draw_text(ctx, g_settings_font, 13, tx + 120, ty, g_orbitsettings.about.version, COL_TEXT_PRIMARY);
    ty += 24;

    graphics_draw_text(ctx, g_settings_font, 13, tx, ty, "Build Date:", COL_TEXT_MUTED);
    graphics_draw_text(ctx, g_settings_font, 13, tx + 120, ty, g_orbitsettings.about.build_date, COL_TEXT_PRIMARY);
    ty += 24;

    graphics_draw_text(ctx, g_settings_font, 13, tx, ty, "Kernel:", COL_TEXT_MUTED);
    graphics_draw_text(ctx, g_settings_font, 13, tx + 120, ty, g_orbitsettings.about.kernel_version, COL_TEXT_PRIMARY);
    ty += 24;

    char uptime[64];
    u64 uptime_sec = g_orbitsettings.about.uptime_ms / 1000;
    u64 days = uptime_sec / 86400;
    u64 hours = (uptime_sec % 86400) / 3600;
    u64 mins = (uptime_sec % 3600) / 60;
    snprintf(uptime, sizeof(uptime), "%llud %lluh %llum", days, hours, mins);
    graphics_draw_text(ctx, g_settings_font, 13, tx, ty, "Uptime:", COL_TEXT_MUTED);
    graphics_draw_text(ctx, g_settings_font, 13, tx + 120, ty, uptime, COL_TEXT_PRIMARY);
    ty += 24;

    char mem[64];
    snprintf(mem, sizeof(mem), "%u MB / %u MB", g_orbitsettings.about.free_memory / 1024, g_orbitsettings.about.total_memory / 1024);
    graphics_draw_text(ctx, g_settings_font, 13, tx, ty, "Memory:", COL_TEXT_MUTED);
    graphics_draw_text(ctx, g_settings_font, 13, tx + 120, ty, mem, COL_TEXT_PRIMARY);

    cy += 160 + ORBITSETTINGS_SECTION_GAP;

    // Actions
    draw_section_header(ctx, cx, cy, "Actions");
    cy += 40;

    // Reset button
    struct rect reset_btn = { cx, cy, 180, 40 };
    graphics_fill_rounded_rect(ctx, reset_btn, 8, COL_DANGER);
    graphics_draw_text(ctx, g_settings_font, 14, cx + 24, cy + 10, "Reset to Defaults", 0xFFFFFFFF);

    cy += 60;

    // License
    graphics_draw_text(ctx, g_settings_font, 12, cx, cy, "OrbitOS is open source software.", COL_TEXT_MUTED);
    cy += 20;
    graphics_draw_text(ctx, g_settings_font, 12, cx, cy, "Licensed under MIT License.", COL_TEXT_MUTED);
}

// ============================================================================
// Page Input Handlers
// ============================================================================

static void handle_general_key(int keycode, int pressed) {
    (void)keycode; (void)pressed;
}

static void handle_general_mouse(i32 x, i32 y, u8 buttons_unused, u8 pressed) {
    (void)buttons_unused;
    if (!pressed) return;

    int cx = ORBITSETTINGS_SIDEBAR_WIDTH + ORBITSETTINGS_CONTENT_PADDING;
    int cy = ORBITSETTINGS_CONTENT_PADDING;
    int cw = 800 - ORBITSETTINGS_SIDEBAR_WIDTH - 2 * ORBITSETTINGS_CONTENT_PADDING; // approximate

    // Check toggles and dropdowns
    cy += 40; // Startup header

    // Auto-login toggle
    if (hit_test_toggle(cx, cy, cw, x, y)) {
        g_orbitsettings.general.auto_login ^= 1;
    }
    cy += ORBITSETTINGS_ITEM_HEIGHT + 8;

    // Show hidden toggle
    if (hit_test_toggle(cx, cy, cw, x, y)) {
        g_orbitsettings.general.show_hidden ^= 1;
    }
    cy += ORBITSETTINGS_ITEM_HEIGHT + ORBITSETTINGS_SECTION_GAP + 40; // Appearance header

    // Animations toggle
    if (hit_test_toggle(cx, cy, cw, x, y)) {
        g_orbitsettings.general.animations_enabled ^= 1;
    }
    cy += ORBITSETTINGS_ITEM_HEIGHT + 8;

    // Accent dropdown (simplified - cycle on click)
    int dropdown_w = 180;
    int dropdown_x = cx + cw - dropdown_w;
    if (x >= dropdown_x && x < dropdown_x + dropdown_w && y >= cy && y < cy + 36) {
        g_orbitsettings.general.accent_index = (g_orbitsettings.general.accent_index + 1) % 3;
        shell_set_accent(g_accent_colors[g_orbitsettings.general.accent_index]);
    }
    cy += 100 + ORBITSETTINGS_SECTION_GAP + 40; // Behavior header

    // Single-click toggle
    if (hit_test_toggle(cx, cy, cw, x, y)) {
        // Already 1, just for UI
    }
}

static void handle_display_key(int keycode, int pressed) {
    (void)keycode; (void)pressed;
}

static void handle_display_mouse(i32 x, i32 y, u8 buttons_unused, u8 pressed) {
    (void)buttons_unused;
    if (!pressed) return;

    int cx = ORBITSETTINGS_SIDEBAR_WIDTH + ORBITSETTINGS_CONTENT_PADDING;
    int cy = ORBITSETTINGS_CONTENT_PADDING;
    int cw = 800 - ORBITSETTINGS_SIDEBAR_WIDTH - 2 * ORBITSETTINGS_CONTENT_PADDING;

    cy += 40; // Brightness header

    // Brightness slider
    if (hit_test_slider(cx, cy, cw, x, y)) {
        int track_w = cw - 40;
        int val = 100 * (x - cx) / track_w;
        if (val < 0) val = 0;
        if (val > 100) val = 100;
        g_orbitsettings.display.brightness = val;
    }
    cy += 60;

    // Night light toggle
    if (hit_test_toggle(cx, cy, cw, x, y)) {
        g_orbitsettings.display.night_light ^= 1;
    }
    cy += ORBITSETTINGS_ITEM_HEIGHT + 8;

    if (g_orbitsettings.display.night_light) {
        if (hit_test_slider(cx, cy, cw, x, y)) {
            int track_w = cw - 40;
            int val = 100 * (x - cx) / track_w;
            if (val < 0) val = 0;
            if (val > 100) val = 100;
            g_orbitsettings.display.night_light_strength = val;
        }
        cy += 60;
    }
    cy += ORBITSETTINGS_SECTION_GAP + 40; // Scale header

    // Scale dropdown
    int dropdown_w = 180;
    int dropdown_x = cx + cw - dropdown_w;
    if (x >= dropdown_x && x < dropdown_x + dropdown_w && y >= cy && y < cy + 36) {
        g_orbitsettings.display.scale = (g_orbitsettings.display.scale + 1) % g_scale_count;
    }
    cy += 56 + ORBITSETTINGS_SECTION_GAP + 40; // Refresh header

    // Refresh dropdown
    if (x >= dropdown_x && x < dropdown_x + dropdown_w && y >= cy && y < cy + 36) {
        g_orbitsettings.display.refresh_rate = (g_orbitsettings.display.refresh_rate + 1) % g_refresh_count;
    }
}

static void handle_wallpaper_key(int keycode, int pressed) {
    (void)keycode; (void)pressed;
}

static void handle_wallpaper_mouse(i32 x, i32 y, u8 buttons_unused, u8 pressed) {
    (void)buttons_unused;
    if (!pressed) return;

    int cx = ORBITSETTINGS_SIDEBAR_WIDTH + ORBITSETTINGS_CONTENT_PADDING;
    int cy = ORBITSETTINGS_CONTENT_PADDING;
    int cw = 800 - ORBITSETTINGS_SIDEBAR_WIDTH - 2 * ORBITSETTINGS_CONTENT_PADDING;

    cy += 230 + ORBITSETTINGS_SECTION_GAP + 40; // Skip to selection grid

    // Thumbnail grid
    int thumb_w = 120;
    int thumb_h = 80;
    int thumb_gap = 16;
    int cols = 4;

    for (int i = 0; i < 6; i++) {
        int col = i % cols;
        int row = i / cols;
        int tx = cx + col * (thumb_w + thumb_gap);
        int ty = cy + row * (thumb_h + thumb_gap);

        if (x >= tx && x < tx + thumb_w && y >= ty && y < ty + thumb_h) {
            g_orbitsettings.wallpaper.selected_wallpaper = i;
            wallpaper_set(i);
            break;
        }
    }
    cy += 2 * (thumb_h + thumb_gap) + ORBITSETTINGS_SECTION_GAP + 40; // Auto-rotate header

    // Auto-rotate toggle
    if (hit_test_toggle(cx, cy, cw, x, y)) {
        g_orbitsettings.wallpaper.auto_rotate ^= 1;
    }
    cy += ORBITSETTINGS_ITEM_HEIGHT + 8;

    if (g_orbitsettings.wallpaper.auto_rotate) {
        if (hit_test_toggle(cx, cy, cw, x, y)) {
            g_orbitsettings.wallpaper.cross_fade ^= 1;
        }
        cy += ORBITSETTINGS_ITEM_HEIGHT + 8;

        // Interval dropdown
        int dropdown_w = 180;
        int dropdown_x = cx + cw - dropdown_w;
        if (x >= dropdown_x && x < dropdown_x + dropdown_w && y >= cy && y < cy + 36) {
            int current = -1;
            for (int i = 0; i < g_rotate_count; i++) {
                if (g_rotate_options[i] == g_orbitsettings.wallpaper.rotate_interval) {
                    current = i;
                    break;
                }
            }
            if (current >= 0) {
                g_orbitsettings.wallpaper.rotate_interval = g_rotate_options[(current + 1) % g_rotate_count];
            }
        }
    }
}

static void handle_about_key(int keycode, int pressed) {
    (void)keycode; (void)pressed;
}

static void handle_about_mouse(i32 x, i32 y, u8 buttons_unused, u8 pressed) {
    (void)buttons_unused;
    if (!pressed) return;

    int cx = ORBITSETTINGS_SIDEBAR_WIDTH + ORBITSETTINGS_CONTENT_PADDING;
    int cy = ORBITSETTINGS_CONTENT_PADDING + 160 + ORBITSETTINGS_SECTION_GAP + 40; // Actions header
    cy += 40;

    // Reset button
    struct rect reset_btn = { cx, cy, 180, 40 };
    if ((i32)x >= reset_btn.x && x < (i32)(reset_btn.x + reset_btn.w) && (i32)y >= reset_btn.y && y < (i32)(reset_btn.y + reset_btn.h)) {
        orbitsettings_reset_defaults();
    }
}

// ============================================================================
// Page Array
// ============================================================================

static struct orbitsettings_page g_pages[ORBITSETTINGS_PAGES] = {
    { "General", "\xe2\x9a\x99", render_general, handle_general_key, handle_general_mouse },
    { "Display", "\xe2\x96\xa1", render_display, handle_display_key, handle_display_mouse },
    { "Wallpaper", "\xe2\x9c\x8d", render_wallpaper, handle_wallpaper_key, handle_wallpaper_mouse },
    { "About", "\xe2\x84\xb9", render_about, handle_about_key, handle_about_mouse }
};

// ============================================================================
// Core Functions
// ============================================================================

int orbitsettings_init(void) {
    memset(&g_orbitsettings, 0, sizeof(g_orbitsettings));

    g_settings_font = font_load_builtin();
    if (!g_settings_font) {
        serial_puts("orbitsettings: Font load failed\n");
        return -1;
    }

    // Load config from VFS
    orbitsettings_load_config();

    // Initialize defaults if not loaded
    g_orbitsettings.general.auto_login = 0;
    g_orbitsettings.general.show_hidden = 0;
    g_orbitsettings.general.animations_enabled = 1;
    g_orbitsettings.general.accent_index = 0; // Emerald

    g_orbitsettings.display.brightness = 80;
    g_orbitsettings.display.scale = 0; // 100%
    g_orbitsettings.display.refresh_rate = 0; // 60 Hz
    g_orbitsettings.display.night_light = 0;
    g_orbitsettings.display.night_light_strength = 50;

    g_orbitsettings.wallpaper.selected_wallpaper = 0;
    g_orbitsettings.wallpaper.auto_rotate = 1;
    g_orbitsettings.wallpaper.rotate_interval = 5;
    g_orbitsettings.wallpaper.cross_fade = 1;

    g_orbitsettings.about.version = "1.0.0";
    g_orbitsettings.about.build_date = "2026-12-08";
    g_orbitsettings.about.kernel_version = "OrbitOS 1.0";
    g_orbitsettings.about.uptime_ms = timer_get_ticks() * 1000 / 1000; // Approximate

    // Get memory info
        g_orbitsettings.about.total_memory = pmm_get_total_memory() / 1024; // Convert bytes to KB
    g_orbitsettings.about.free_memory = pmm_get_free_memory() / 1024;   // Convert bytes to KB

    // Create window
    g_orbitsettings.window = window_create("Settings", 320, 180, 800, 550, 0);
    if (!g_orbitsettings.window) {
        serial_puts("orbitsettings: Window creation failed\n");
        return -1;
    }

    strncpy(g_orbitsettings.window->exec_name, "orbitsettings", sizeof(g_orbitsettings.window->exec_name) - 1);
    g_orbitsettings.window->accent_color = COL_ACCENT_EMERALD;
    g_orbitsettings.window->min_width = 600;
    g_orbitsettings.window->min_height = 400;

    window_center(g_orbitsettings.window);
    window_show(g_orbitsettings.window);

    shell_dock_set_running("orbitsettings", 1, (int)g_orbitsettings.window->id);

    // Apply settings
    orbitsettings_apply();

    serial_puts("OrbitSettings initialized\n");
    return 0;
}

void orbitsettings_update(u32 dt_ms) {
    (void)dt_ms;
    if (!g_orbitsettings.window) return;

    // Page transition animation
    if (g_orbitsettings.anim_progress < 1000) {
        g_orbitsettings.anim_progress += 20;
        if (g_orbitsettings.anim_progress > 1000) g_orbitsettings.anim_progress = 1000;
    }

    // Update uptime
    g_orbitsettings.about.uptime_ms = timer_get_ticks() * 1000 / 1000;
}

void orbitsettings_render(struct graphics_context* ctx) {
    if (!g_orbitsettings.window || !g_orbitsettings.window->fb) return;

    graphics_init(ctx, g_orbitsettings.window->fb);

    int w = (int)g_orbitsettings.window->width;
    int h = (int)g_orbitsettings.window->height;

    // Window background
    struct rect win_bounds = { 0, 0, (u32)w, (u32)h };
    shell_draw_glass_panel(ctx, win_bounds, SHELL_WINDOW_RADIUS, COL_WINDOW_SURFACE, 230);
    graphics_draw_rounded_rect(ctx, win_bounds, SHELL_WINDOW_RADIUS, COL_BORDER);

    // Titlebar (handled by window manager, but we draw content below it)
    int titlebar_h = WINDOW_TITLE_HEIGHT;

    // Sidebar
    struct rect sidebar = { 0, titlebar_h, (u32)ORBITSETTINGS_SIDEBAR_WIDTH, (u32)(h - titlebar_h) };
    shell_draw_glass_panel(ctx, sidebar, 0, COL_ELEVATED_SURFACE, 240);
    graphics_draw_rect(ctx, (struct rect){ ORBITSETTINGS_SIDEBAR_WIDTH, titlebar_h, 1, (u32)(h - titlebar_h) }, COL_BORDER);

    // Sidebar items
    int item_y = titlebar_h + 32;
    for (int i = 0; i < ORBITSETTINGS_PAGES; i++) {
        draw_sidebar_item(ctx, i, 12, item_y, ORBITSETTINGS_SIDEBAR_WIDTH - 24,
                         i == g_orbitsettings.active_page, i == g_orbitsettings.sidebar_hover);
        item_y += ORBITSETTINGS_ITEM_HEIGHT + 8;
    }

    // Content area
    int content_x = ORBITSETTINGS_SIDEBAR_WIDTH;
    int content_y = titlebar_h;
    int content_w = w - ORBITSETTINGS_SIDEBAR_WIDTH;
    int content_h = h - titlebar_h;

    struct rect content = { content_x, content_y, (u32)content_w, (u32)content_h };
    graphics_set_clip(ctx, content);

    // Render active page
    if (g_orbitsettings.active_page >= 0 && g_orbitsettings.active_page < ORBITSETTINGS_PAGES) {
        struct orbitsettings_page* page = &g_pages[g_orbitsettings.active_page];
        if (page->render) {
            page->render(ctx, content_x, content_y, content_w, content_h);
        }
    }

    graphics_clear_clip(ctx);
}

void orbitsettings_handle_key(int keycode, int pressed, int shift, int ctrl, int alt, int super) {
    (void)shift; (void)ctrl; (void)alt; (void)super;
    if (!pressed) return;
    if (!g_orbitsettings.window) return;

    switch (keycode) {
        case KEY_ESC:
            // Close window
            orbitsettings_shutdown();
            break;

        case KEY_UP:
        case KEY_LEFT:
            if (g_orbitsettings.active_page > 0) {
                orbitsettings_set_page(g_orbitsettings.active_page - 1);
            }
            break;

        case KEY_DOWN:
        case KEY_RIGHT:
            if (g_orbitsettings.active_page < ORBITSETTINGS_PAGES - 1) {
                orbitsettings_set_page(g_orbitsettings.active_page + 1);
            }
            break;

        case KEY_1: case KEY_2: case KEY_3: case KEY_4:
            orbitsettings_set_page(keycode - KEY_1);
            break;
    }

    // Pass to page handler
    if (g_orbitsettings.active_page >= 0 && g_orbitsettings.active_page < ORBITSETTINGS_PAGES) {
        struct orbitsettings_page* page = &g_pages[g_orbitsettings.active_page];
        if (page->handle_key) {
            page->handle_key(keycode, pressed);
        }
    }
}

void orbitsettings_handle_text(const char* text) {
    (void)text;
}

void orbitsettings_handle_mouse(i32 x, i32 y, u8 buttons, u8 pressed) {
    if (!g_orbitsettings.window) return;

    int w = (int)g_orbitsettings.window->width;
    int h = (int)g_orbitsettings.window->height;
    int titlebar_h = WINDOW_TITLE_HEIGHT;

    // Sidebar hover/click
    if (x < ORBITSETTINGS_SIDEBAR_WIDTH && y >= titlebar_h) {
        int item_y = titlebar_h + 32;
        for (int i = 0; i < ORBITSETTINGS_PAGES; i++) {
            if (y >= item_y && y < item_y + ORBITSETTINGS_ITEM_HEIGHT) {
                g_orbitsettings.sidebar_hover = i;
                if (pressed && (buttons & 1)) {
                    orbitsettings_set_page(i);
                }
                break;
            }
            item_y += ORBITSETTINGS_ITEM_HEIGHT + 8;
        }
    } else {
        g_orbitsettings.sidebar_hover = -1;
    }

    // Content area
    int content_x = ORBITSETTINGS_SIDEBAR_WIDTH;
    int content_y = titlebar_h;
    int content_w = w - ORBITSETTINGS_SIDEBAR_WIDTH;
    int content_h = h - titlebar_h;

    if (x >= content_x && x < content_x + content_w && y >= content_y && y < content_y + content_h) {
        if (g_orbitsettings.active_page >= 0 && g_orbitsettings.active_page < ORBITSETTINGS_PAGES) {
            struct orbitsettings_page* page = &g_pages[g_orbitsettings.active_page];
            if (page->handle_mouse) {
                page->handle_mouse(x - content_x, y - content_y, buttons, pressed);
            }
        }
    }
}

void orbitsettings_shutdown(void) {
    if (g_orbitsettings.window) {
        window_close(g_orbitsettings.window);
        g_orbitsettings.window = NULL;
    }
    shell_dock_set_running("orbitsettings", 0, -1);

    // Save config on close
    orbitsettings_save_config();

    serial_puts("OrbitSettings shutdown\n");
}

// ============================================================================
// Page Management
// ============================================================================

void orbitsettings_set_page(int page) {
    if (page < 0 || page >= ORBITSETTINGS_PAGES) return;

    g_orbitsettings.active_page = page;
    g_orbitsettings.anim_progress = 0;
}

int orbitsettings_get_page(void) {
    return g_orbitsettings.active_page;
}

// ============================================================================
// Settings Persistence
// ============================================================================

void orbitsettings_load_config(void) {
    // Read from /system/orbitos.conf
    char buffer[4096];
    int bytes = vfs_read("/system/orbitos.conf", buffer, sizeof(buffer) - 1);
    if (bytes <= 0) return;

    buffer[bytes] = '\0';

    // Simple line-by-line parsing (key=value format)
    int buf_pos = 0;
    while (buf_pos < bytes) {
        // Skip leading whitespace/newlines
        while (buf_pos < bytes && (buffer[buf_pos] == '\n' || buffer[buf_pos] == '\r' || buffer[buf_pos] == ' ')) {
            buf_pos++;
        }
        if (buf_pos >= bytes) break;

        // Find end of line
        int line_start = buf_pos;
        while (buf_pos < bytes && buffer[buf_pos] != '\n' && buffer[buf_pos] != '\r') {
            buf_pos++;
        }
        int line_end = buf_pos;

        // Null-terminate the line
        char saved = buffer[line_end];
        buffer[line_end] = '\0';

        // Parse key=value
        char* eq = strchr(buffer + line_start, '=');
        if (eq) {
            *eq = '\0';
            char* key = buffer + line_start;
            char* val = eq + 1;

            if (strcmp(key, "accent") == 0) {
                if (strcmp(val, "cyan") == 0) g_orbitsettings.general.accent_index = 1;
                else if (strcmp(val, "amber") == 0) g_orbitsettings.general.accent_index = 2;
            } else if (strcmp(key, "auto_login") == 0) {
                g_orbitsettings.general.auto_login = atoi(val);
            } else if (strcmp(key, "show_hidden") == 0) {
                g_orbitsettings.general.show_hidden = atoi(val);
            } else if (strcmp(key, "animations") == 0) {
                g_orbitsettings.general.animations_enabled = atoi(val);
            } else if (strcmp(key, "brightness") == 0) {
                g_orbitsettings.display.brightness = atoi(val);
            } else if (strcmp(key, "scale") == 0) {
                g_orbitsettings.display.scale = atoi(val);
            } else if (strcmp(key, "refresh") == 0) {
                g_orbitsettings.display.refresh_rate = atoi(val);
            } else if (strcmp(key, "night_light") == 0) {
                g_orbitsettings.display.night_light = atoi(val);
            } else if (strcmp(key, "night_light_strength") == 0) {
                g_orbitsettings.display.night_light_strength = atoi(val);
            } else if (strcmp(key, "wallpaper") == 0) {
                g_orbitsettings.wallpaper.selected_wallpaper = atoi(val);
            } else if (strcmp(key, "auto_rotate") == 0) {
                g_orbitsettings.wallpaper.auto_rotate = atoi(val);
            } else if (strcmp(key, "rotate_interval") == 0) {
                g_orbitsettings.wallpaper.rotate_interval = atoi(val);
            } else if (strcmp(key, "cross_fade") == 0) {
                g_orbitsettings.wallpaper.cross_fade = atoi(val);
            }
        }

        // Restore the character after newline
        buffer[line_end] = saved;

        // Skip the newline character we just processed
        if (buf_pos < bytes && (buffer[buf_pos] == '\n' || buffer[buf_pos] == '\r')) {
            buf_pos++;
        }
    }
}

void orbitsettings_save_config(void) {
    char buffer[2048];
    int pos = 0;

    pos += snprintf(buffer + pos, sizeof(buffer) - pos, "accent=%s\n", g_accent_names[g_orbitsettings.general.accent_index]);
    pos += snprintf(buffer + pos, sizeof(buffer) - pos, "auto_login=%d\n", g_orbitsettings.general.auto_login);
    pos += snprintf(buffer + pos, sizeof(buffer) - pos, "show_hidden=%d\n", g_orbitsettings.general.show_hidden);
    pos += snprintf(buffer + pos, sizeof(buffer) - pos, "animations=%d\n", g_orbitsettings.general.animations_enabled);
    pos += snprintf(buffer + pos, sizeof(buffer) - pos, "brightness=%d\n", g_orbitsettings.display.brightness);
    pos += snprintf(buffer + pos, sizeof(buffer) - pos, "scale=%d\n", g_orbitsettings.display.scale);
    pos += snprintf(buffer + pos, sizeof(buffer) - pos, "refresh=%d\n", g_orbitsettings.display.refresh_rate);
    pos += snprintf(buffer + pos, sizeof(buffer) - pos, "night_light=%d\n", g_orbitsettings.display.night_light);
    pos += snprintf(buffer + pos, sizeof(buffer) - pos, "night_light_strength=%d\n", g_orbitsettings.display.night_light_strength);
    pos += snprintf(buffer + pos, sizeof(buffer) - pos, "wallpaper=%d\n", g_orbitsettings.wallpaper.selected_wallpaper);
    pos += snprintf(buffer + pos, sizeof(buffer) - pos, "auto_rotate=%d\n", g_orbitsettings.wallpaper.auto_rotate);
    pos += snprintf(buffer + pos, sizeof(buffer) - pos, "rotate_interval=%d\n", g_orbitsettings.wallpaper.rotate_interval);
    pos += snprintf(buffer + pos, sizeof(buffer) - pos, "cross_fade=%d\n", g_orbitsettings.wallpaper.cross_fade);

    vfs_write("/system/orbitos.conf", buffer, pos);
}

void orbitsettings_apply(void) {
    // Apply accent
    shell_set_accent(g_accent_colors[g_orbitsettings.general.accent_index]);

    // Apply wallpaper
    wallpaper_set(g_orbitsettings.wallpaper.selected_wallpaper);

    // Apply brightness (stub - no hardware backend yet)
    // compositor_set_brightness(g_orbitsettings.display.brightness);

    // Apply scale (stub)
    // shell_set_scale(g_scale_options[g_orbitsettings.display.scale]);

    serial_puts("Settings applied\n");
}

void orbitsettings_reset_defaults(void) {
    g_orbitsettings.general.auto_login = 0;
    g_orbitsettings.general.show_hidden = 0;
    g_orbitsettings.general.animations_enabled = 1;
    g_orbitsettings.general.accent_index = 0;

    g_orbitsettings.display.brightness = 80;
    g_orbitsettings.display.scale = 0;
    g_orbitsettings.display.refresh_rate = 0;
    g_orbitsettings.display.night_light = 0;
    g_orbitsettings.display.night_light_strength = 50;

    g_orbitsettings.wallpaper.selected_wallpaper = 0;
    g_orbitsettings.wallpaper.auto_rotate = 1;
    g_orbitsettings.wallpaper.rotate_interval = 5;
    g_orbitsettings.wallpaper.cross_fade = 1;

    orbitsettings_apply();
    orbitsettings_save_config();
}