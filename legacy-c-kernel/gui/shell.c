/*
 * OrbitOS Floating Desktop Shell Implementation
 * Main desktop environment with dock, window management, and UI
 */

#include "shell.h"
#include "serial.h"
#include "string.h"
#include "heap.h"
#include "timer.h"
#include "graphics.h"
#include "window.h"
#include "wallpaper.h"
#include "vfs.h"
#include "font.h"
#include "keyboard.h"
#include "orbitterm.h"
#include "orbitfiles.h"
#include "orbitsettings.h"

// I/O port access (duplicated from serial.c for shell use)
static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t val;
    __asm__ volatile ("inb %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

static inline void outw(uint16_t port, uint16_t val) {
    __asm__ volatile ("outw %0, %1" : : "a"(val), "Nd"(port));
}

// ============================================================================
// Global State
// ============================================================================

struct shell_state g_shell = {0};
static struct font* g_shell_font = NULL;

// Default dock apps
static const struct {
    const char* name;
    const char* exec_name;
    color_t accent;
    int pinned;
} g_default_dock_apps[] = {
    { "Terminal", "orbitterm", 0xFF10B981, 1 },
    { "Files", "orbitfiles", 0xFF3B82F6, 1 },
    { "Browser", "browser", 0xFF8B5CF6, 1 },
    { "Settings", "orbitsettings", 0xFF64748B, 1 },
    { "Editor", "editor", 0xFFF59E0B, 0 },
    { "Monitor", "monitor", 0xFFEF4444, 0 },
    { NULL, NULL, 0, 0 }
};

// ============================================================================
// Helper Functions
// ============================================================================

static void shell_update_time(void) {
    // Get time from timer (ticks since boot)
    u64 ticks = timer_get_ticks();
    u64 seconds = ticks / 1000;  // Assuming 1000 Hz timer
    u64 hours = (seconds / 3600) % 24;
    u64 minutes = (seconds / 60) % 60;
    snprintf(g_shell.clock_buffer, sizeof(g_shell.clock_buffer), "%02lu:%02lu", hours, minutes);
}

static struct rect shell_get_dock_bounds(void) {
    struct rect r;
    int dock_width = g_shell.dock_count * (SHELL_DOCK_ICON_SIZE + SHELL_DOCK_PADDING) + SHELL_DOCK_PADDING;
    r.x = (g_shell.screen_width - dock_width) / 2;
    r.y = g_shell.screen_height - SHELL_DOCK_SIZE - SHELL_DOCK_MARGIN_BOTTOM;
    r.w = (u32)dock_width;
    r.h = SHELL_DOCK_SIZE;
    return r;
}

static struct rect shell_get_dock_item_bounds(int index) {
    struct rect dock = shell_get_dock_bounds();
    struct rect r;
    r.x = dock.x + SHELL_DOCK_PADDING + index * (SHELL_DOCK_ICON_SIZE + SHELL_DOCK_PADDING);
    r.y = dock.y + (SHELL_DOCK_SIZE - SHELL_DOCK_ICON_SIZE) / 2;
    r.w = SHELL_DOCK_ICON_SIZE;
    r.h = SHELL_DOCK_ICON_SIZE;
    return r;
}

static int shell_dock_hit_test(int x, int y) {
    for (int i = 0; i < g_shell.dock_count; i++) {
        struct rect bounds = shell_get_dock_item_bounds(i);
        if (x >= bounds.x && x < bounds.x + (i32)bounds.w &&
            y >= bounds.y && y < bounds.y + (i32)bounds.h) {
            return i;
        }
    }
    return -1;
}

static void shell_draw_glass_panel_impl(struct graphics_context* ctx, struct rect bounds, int radius, color_t tint, int opacity) {
    // Draw rounded background with glass effect
    color_t glass_color = (tint & 0x00FFFFFFU) | ((u32)(opacity & 0xFF) << 24);
    graphics_fill_rounded_rect(ctx, bounds, (u32)radius, glass_color);

    // Subtle highlight on top edge
    struct rect highlight = bounds;
    highlight.h = 1;
    graphics_fill_rect(ctx, highlight, 0x20FFFFFF);

    // Subtle border
    graphics_draw_rounded_rect(ctx, bounds, (u32)radius, 0x30FFFFFF);
}

static void shell_draw_dock_background(struct graphics_context* ctx) {
    struct rect dock = shell_get_dock_bounds();
    struct rect bounds = dock;
    bounds.x -= 8;
    bounds.y -= 8;
    bounds.w += 16;
    bounds.h += 16;
    shell_draw_glass_panel_impl(ctx, bounds, SHELL_DOCK_RADIUS, 0xFF070B0E, 200);
}

static void shell_draw_dock_item_impl(struct graphics_context* ctx, struct dock_item* item, struct rect bounds, u32 hover_progress, int running) {
    // Background on hover
    if (hover_progress > 10) {
        struct rect bg = bounds;
        int pad = 4 + (int)((hover_progress * 4U) / 1000U);
        bg.x -= pad;
        bg.y -= pad;
        bg.w += (u32)(pad * 2);
        bg.h += (u32)(pad * 2);
        u32 alpha = (60U * hover_progress) / 1000U;
        color_t hover_color = (item->accent_color & 0x00FFFFFFU) | (alpha << 24);
        graphics_fill_rounded_rect(ctx, bg, SHELL_DOCK_RADIUS - 4, hover_color);
    }

    // App icon placeholder (rounded square with accent)
    struct rect icon_bounds = bounds;
    int icon_padding = 8;
    icon_bounds.x += icon_padding;
    icon_bounds.y += icon_padding;
    icon_bounds.w -= (u32)(icon_padding * 2);
    icon_bounds.h -= (u32)(icon_padding * 2);

    // Icon background
    color_t icon_bg = (item->accent_color & 0x00FFFFFFU) | 0x80000000U;
    graphics_fill_rounded_rect(ctx, icon_bounds, 8, icon_bg);

    // Icon symbol (first letter of name)
    char symbol[2] = { item->name[0], '\0' };
    u32 text_w = font_measure_text(g_shell_font, 20, symbol);
    u32 text_h = font_get_metrics(g_shell_font, 20).line_height;
    i32 tx = icon_bounds.x + ((i32)icon_bounds.w - (i32)text_w) / 2;
    i32 ty = icon_bounds.y + ((i32)icon_bounds.h - (i32)text_h) / 2;
    graphics_draw_text(ctx, g_shell_font, 20, tx, ty, symbol, 0xFFFFFFFF);

    // Running indicator
    if (running) {
        int dot_radius = 4;
        int dot_x = bounds.x + (i32)bounds.w / 2;
        int dot_y = bounds.y + (i32)bounds.h - 6;
        struct rect dot = { dot_x - dot_radius, dot_y - dot_radius, (u32)(dot_radius * 2), (u32)(dot_radius * 2) };
        graphics_fill_rounded_rect(ctx, dot, (u32)dot_radius, item->accent_color);
    }

    // Tooltip on hover
    if (hover_progress > 500) {
        u32 text_w2 = font_measure_text(g_shell_font, 12, item->name);
        u32 text_h2 = font_get_metrics(g_shell_font, 12).line_height;
        struct rect tooltip = {
            bounds.x + (i32)bounds.w / 2 - (i32)text_w2 / 2 - 8,
            bounds.y - (i32)text_h2 - 16,
            text_w2 + 16,
            text_h2 + 8
        };
        shell_draw_glass_panel_impl(ctx, tooltip, 6, 0xFF070B0E, 230);
        graphics_draw_text(ctx, g_shell_font, 12,
            tooltip.x + 8, tooltip.y + 4, item->name, 0xFFFFFFFF);
    }
}

// ============================================================================
// Core Functions
// ============================================================================

void shell_init(int screen_width, int screen_height) {
    memset(&g_shell, 0, sizeof(g_shell));
    g_shell_font = font_load_builtin();
    g_shell.screen_width = screen_width;
    g_shell.screen_height = screen_height;
    g_shell.state = SHELL_STATE_NORMAL;
    g_shell.dock_hovered = -1;
    g_shell.focused_window_id = -1;
    g_shell.grabbing_window = -1;
    g_shell.wallpaper_auto_rotate = 1;
    g_shell.wallpaper_rotate_timer = 300000;  // 5 minutes at 1000Hz
    g_shell.control_slider_drag = -1;
    g_shell.control_hover_item = -1;
    // Initialize control center defaults
    g_shell.control.volume = 75;
    g_shell.control.brightness = 80;
    g_shell.control.network_on = 1;
    g_shell.control.dnd_on = 0;
    g_shell.control.auto_rotate_on = 1;
    g_shell.control.glass_on = 1;

    // Initialize dock with default apps
    for (int i = 0; g_default_dock_apps[i].name; i++) {
        shell_dock_add(g_default_dock_apps[i].name,
                       g_default_dock_apps[i].exec_name,
                       g_default_dock_apps[i].pinned,
                       g_default_dock_apps[i].accent);
    }

    // Mark Terminal as running (will be started by kernel)
    shell_dock_set_running("orbitterm", 1, -1);

    shell_update_time();

    serial_puts("Floating Desktop Shell initialized\n");
    serial_printf("  Screen: %dx%d\n", screen_width, screen_height);
    serial_printf("  Dock items: %d\n", g_shell.dock_count);
}

void shell_update(u32 dt_ms) {
    shell_update_time();

    // Update animations (0..1000 permille)
    if (g_shell.dock_animating) {
        g_shell.dock_animation_progress += dt_ms * 8U;
        if (g_shell.dock_animation_progress >= 1000U) {
            g_shell.dock_animation_progress = 1000U;
            g_shell.dock_animating = 0;
        }
    }

    // Overview animation
    if (g_shell.state == SHELL_STATE_OVERVIEW) {
        g_shell.overview_animation += dt_ms * 10U;
        if (g_shell.overview_animation > 1000U) g_shell.overview_animation = 1000U;
    } else {
        u32 step = dt_ms * 10U;
        g_shell.overview_animation = (g_shell.overview_animation > step) ? (g_shell.overview_animation - step) : 0U;
    }

    // Control center animation
    if (g_shell.state == SHELL_STATE_CONTROL) {
        g_shell.control_animation += dt_ms * 12U;
        if (g_shell.control_animation > 1000U) g_shell.control_animation = 1000U;
    } else {
        u32 step = dt_ms * 12U;
        g_shell.control_animation = (g_shell.control_animation > step) ? (g_shell.control_animation - step) : 0U;
    }

    // Launcher animation
    if (g_shell.state == SHELL_STATE_LAUNCHER) {
        g_shell.launcher_animation += dt_ms * 12U;
        if (g_shell.launcher_animation > 1000U) g_shell.launcher_animation = 1000U;
    } else {
        u32 step = dt_ms * 12U;
        g_shell.launcher_animation = (g_shell.launcher_animation > step) ? (g_shell.launcher_animation - step) : 0U;
    }

    // Wallpaper auto-rotate
    if (g_shell.wallpaper_auto_rotate) {
        if (g_shell.wallpaper_rotate_timer <= dt_ms) {
            wallpaper_next();
            g_shell.wallpaper_rotate_timer = 300000;  // Reset to 5 minutes
        } else {
            g_shell.wallpaper_rotate_timer -= dt_ms;
        }
    }
}

void shell_render(struct graphics_context* ctx) {
    // Draw wallpaper first
    wallpaper_draw(ctx);

    // Draw window overview if active
    if (g_shell.overview_animation > 10U) {
        shell_render_overview(ctx);
    }

    // Draw dock
    if (g_shell.state != SHELL_STATE_OVERVIEW || g_shell.overview_animation < 500U) {
        shell_render_dock(ctx);
    }

    // Draw top-right status pill
    shell_render_top_bar(ctx);

    // Draw control center
    if (g_shell.control_animation > 10U) {
        shell_render_control_center(ctx);
    }

    // Draw launcher
    if (g_shell.launcher_animation > 10U) {
        shell_render_launcher(ctx);
    }

    // Draw spotlight
    if (g_shell.state == SHELL_STATE_SPOTLIGHT) {
        shell_render_spotlight(ctx);
    }
}

void shell_render_dock(struct graphics_context* ctx) {
    shell_draw_dock_background(ctx);

    for (int i = 0; i < g_shell.dock_count; i++) {
        struct dock_item* item = &g_shell.dock[i];
        struct rect bounds = shell_get_dock_item_bounds(i);

        u32 hover_progress = 0;
        if (g_shell.dock_hovered == i) {
            hover_progress = g_shell.dock_animation_progress;
        }

        shell_draw_dock_item_impl(ctx, item, bounds, hover_progress, item->running);
    }
}

struct rect shell_get_status_pill_bounds(void) {
    int pill_size = SHELL_STATUS_PILL_SIZE;
    int x = g_shell.screen_width - SHELL_STATUS_PILL_MARGIN_RIGHT - pill_size;
    int y = SHELL_STATUS_PILL_MARGIN_TOP;
    struct rect r = { x, y, (u32)pill_size, (u32)pill_size };
    return r;
}

void shell_render_top_bar(struct graphics_context* ctx) {
    // Top-right status pill only (no full-width bar)
    struct rect pill = shell_get_status_pill_bounds();

    // Glass background for pill
    color_t pill_bg = g_shell.status_pill_hovered ? 0xFF1E293B : 0xFF0D141A;
    shell_draw_glass_panel_impl(ctx, pill, SHELL_STATUS_PILL_SIZE / 2, pill_bg, 215);

    // Pill border
    graphics_draw_rounded_rect(ctx, pill, SHELL_STATUS_PILL_SIZE / 2, 0xFF1E293B);

    // Time in the pill (centered)
    u32 time_w = font_measure_text(g_shell_font, 12, g_shell.clock_buffer);
    u32 time_h = font_get_metrics(g_shell_font, 12).line_height;
    graphics_draw_text(ctx, g_shell_font, 12,
        pill.x + (pill.w - (i32)time_w) / 2,
        pill.y + (pill.h - (i32)time_h) / 2,
        g_shell.clock_buffer, 0xFFFFFFFF);
}

void shell_render_overview(struct graphics_context* ctx) {
    // Semi-transparent overlay
    struct rect overlay = { 0, 0, (u32)g_shell.screen_width, (u32)g_shell.screen_height };
    u32 alpha = (180U * g_shell.overview_animation) / 1000U;
    graphics_fill_rect(ctx, overlay, (alpha << 24) | 0x070B0E);

    // Get all windows
    struct window* windows[32];
    int count = window_get_all(windows, 32);

    if (count == 0) {
        // Empty state
        const char* msg = "No windows open";
        u32 tw = font_measure_text(g_shell_font, 24, msg);
        u32 th = font_get_metrics(g_shell_font, 24).line_height;
        graphics_draw_text(ctx, g_shell_font, 24,
            (g_shell.screen_width - (i32)tw) / 2, (g_shell.screen_height - (i32)th) / 2,
            msg, 0x80FFFFFF);
        return;
    }

    // Grid layout
    int cols = (count <= 4) ? count : 4;
    int rows = (count + cols - 1) / cols;
    int padding = 20;
    int avail_w = g_shell.screen_width - padding * (cols + 1);
    int avail_h = g_shell.screen_height - padding * (rows + 1) - 100;  // Space for dock
    int win_w = avail_w / cols;
    int win_h = avail_h / rows;

    for (int i = 0; i < count; i++) {
        struct window* win = windows[i];
        int col = i % cols;
        int row = i / cols;

        int x = padding + col * (win_w + padding);
        int y = padding + row * (win_h + padding) + 50;  // Offset for title

        // Window preview background
        struct rect preview = { x, y, (u32)win_w, (u32)win_h };
        color_t bg = ((int)win->id == g_shell.focused_window_id) ? 0xFF10B981 : 0xFF0A1418;
        graphics_fill_rounded_rect(ctx, preview, 8, bg | 0xE0000000U);

        // Window title
        u32 tw = font_measure_text(g_shell_font, 14, win->title);
        u32 th = font_get_metrics(g_shell_font, 14).line_height;
        graphics_draw_text(ctx, g_shell_font, 14,
            x + (win_w - (i32)tw) / 2, y - (i32)th - 8,
            win->title, 0xFFFFFFFF);

        // App icon indicator
        struct rect icon = { x + 10, y + 10, 32, 32 };
        graphics_fill_rounded_rect(ctx, icon, 6, win->accent_color | 0xFF000000U);
    }
}

void shell_render_control_center_popover(struct graphics_context* ctx) {
    // Get status pill bounds to anchor below it
    struct rect pill = shell_get_status_pill_bounds();

    int panel_width = SHELL_CONTROL_WIDTH;
    int panel_x = pill.x + pill.w - panel_width;  // Right-aligned with pill
    int panel_y = pill.y + pill.h + SHELL_CONTROL_MARGIN_BELOW_PILL;

    // Calculate height based on content
    int panel_height = 520;  // Approximate height for all content

    // Animation: slide down from pill (use Q12 fixed-point: 1000 = 1.0)
    u32 anim = g_shell.control_animation;  // 0-1000
    int current_y = panel_y - ((1000 - anim) * 20) / 1000;
    int current_alpha = (230 * anim) / 1000;

    if (current_alpha <= 0) return;

    struct rect panel = { panel_x, current_y, (u32)panel_width, (u32)panel_height };

    // Draw glass panel with rounded corners
    shell_draw_glass_panel_impl(ctx, panel, SHELL_CONTROL_RADIUS, 0xFF070B0E, current_alpha);

    // Border
    color_t border_color = 0xFF1E293B | ((u32)current_alpha << 24);
    graphics_draw_rounded_rect(ctx, panel, SHELL_CONTROL_RADIUS, border_color);

    int x = panel_x + 16;
    int y = current_y + 16;

    // ===== QUICK TOGGLES (2x2 grid) =====
    graphics_draw_text(ctx, g_shell_font, 12, x, y, "QUICK TOGGLES", 0xFF64748B);
    y += 24;

    struct {
        const char* label;
        int* value;
        color_t active_color;
    } toggles[4] = {
        { "Network", &g_shell.control.network_on, 0xFF10B981 },
        { "Do Not Disturb", &g_shell.control.dnd_on, 0xFF10B981 },
        { "Auto-Rotate", &g_shell.control.auto_rotate_on, 0xFF10B981 },
        { "Glass", &g_shell.control.glass_on, 0xFF10B981 },
    };

    int toggle_w = (panel_width - 48) / 2;  // 2 columns with padding
    int toggle_h = 44;

    for (int i = 0; i < 4; i++) {
        int col = i % 2;
        int row = i / 2;
        int tx = x + col * (toggle_w + 16);
        int ty = y + row * (toggle_h + 12);

        struct rect toggle_bg = { tx, ty, (u32)toggle_w, (u32)toggle_h };
        int is_hovered = (g_shell.control_hover_item == i);

        // Toggle background
        color_t bg_color = *toggles[i].value ? toggles[i].active_color : 0xFF1E293B;
        if (is_hovered) {
            bg_color = *toggles[i].value ?
                (color_t)((bg_color & 0x00FFFFFF) | 0xE0000000) :
                0xFF2A2A3E;
        }
        shell_draw_glass_panel_impl(ctx, toggle_bg, 10, bg_color, current_alpha);

        // Toggle label
        graphics_draw_text(ctx, g_shell_font, 12, tx + 12, ty + 4, toggles[i].label, 0xFFE2E8F0);

        // Toggle switch (right side)
        int switch_w = 40;
        int switch_h = 22;
        int switch_x = tx + toggle_w - switch_w - 10;
        int switch_y = ty + (toggle_h - switch_h) / 2;
        struct rect switch_bg = { switch_x, switch_y, switch_w, switch_h };
        color_t switch_color = *toggles[i].value ? toggles[i].active_color : 0xFF3A3A4E;
        graphics_fill_rounded_rect(ctx, switch_bg, switch_h / 2, switch_color | (current_alpha << 24));

        // Switch knob
        int knob_size = switch_h - 4;
        int knob_x = *toggles[i].value ? (switch_x + switch_w - knob_size - 2) : (switch_x + 2);
        struct rect knob = { knob_x, switch_y + 2, knob_size, knob_size };
        graphics_fill_rounded_rect(ctx, knob, knob_size / 2, 0xFFFFFFFF | (current_alpha << 24));
    }

    y += 2 * (toggle_h + 12) + 20;

    // ===== VOLUME SLIDER =====
    graphics_draw_text(ctx, g_shell_font, 12, x, y, "VOLUME", 0xFF64748B);
    y += 22;

    int slider_w = panel_width - 32;
    int slider_h = 6;
    int slider_x = x;
    int vol_slider_y = y + 8;
    struct rect slider_bg = { slider_x, vol_slider_y, (u32)slider_w, (u32)slider_h };

    // Track
    graphics_fill_rounded_rect(ctx, slider_bg, slider_h / 2, 0xFF1E293B | (current_alpha << 24));

    // Active fill
    int fill_w = (slider_w * g_shell.control.volume) / 100;
    if (fill_w > 0) {
        struct rect fill = { slider_x, vol_slider_y, (u32)fill_w, (u32)slider_h };
        graphics_fill_rounded_rect(ctx, fill, slider_h / 2, 0xFF10B981 | (current_alpha << 24));
    }

    // Handle
    int handle_x = slider_x + fill_w - 5;
    int handle_y = vol_slider_y - 4;
    struct rect handle = { handle_x, handle_y, 10, 14 };
    graphics_fill_rounded_rect(ctx, handle, 4, 0xFFFFFFFF | (current_alpha << 24));

    // Volume percentage
    char vol_str[8];
    snprintf(vol_str, sizeof(vol_str), "%d%%", g_shell.control.volume);
    u32 vol_w = font_measure_text(g_shell_font, 12, vol_str);
    graphics_draw_text(ctx, g_shell_font, 12, panel_x + panel_width - 16 - (i32)vol_w, y, vol_str, 0xFF94A3B8);

    y += 36;

    // ===== BRIGHTNESS SLIDER =====
    graphics_draw_text(ctx, g_shell_font, 12, x, y, "BRIGHTNESS", 0xFF64748B);
    y += 22;

    int bright_slider_y = y + 8;
    slider_bg = (struct rect){ slider_x, bright_slider_y, (u32)slider_w, (u32)slider_h };
    graphics_fill_rounded_rect(ctx, slider_bg, slider_h / 2, 0xFF1E293B | (current_alpha << 24));

    fill_w = (slider_w * g_shell.control.brightness) / 100;
    if (fill_w > 0) {
        struct rect fill = { slider_x, bright_slider_y, (u32)fill_w, (u32)slider_h };
        graphics_fill_rounded_rect(ctx, fill, slider_h / 2, 0xFF10B981 | (current_alpha << 24));
    }

    handle_x = slider_x + fill_w - 5;
    handle_y = bright_slider_y - 4;
    handle = (struct rect){ handle_x, handle_y, 10, 14 };
    graphics_fill_rounded_rect(ctx, handle, 4, 0xFFFFFFFF | (current_alpha << 24));

    char bright_str[8];
    snprintf(bright_str, sizeof(bright_str), "%d%%", g_shell.control.brightness);
    u32 bright_w = font_measure_text(g_shell_font, 12, bright_str);
    graphics_draw_text(ctx, g_shell_font, 12, panel_x + panel_width - 16 - (i32)bright_w, y, bright_str, 0xFF94A3B8);

    y += 40;

    // ===== WALLPAPER QUICK BAR =====
    graphics_draw_text(ctx, g_shell_font, 12, x, y, "WALLPAPER", 0xFF64748B);
    y += 22;

    int preview_size = 48;
    int preview_padding = 8;
    int wallpaper_count = wallpaper_get_count();

    for (int i = 0; i < wallpaper_count; i++) {
        struct wallpaper* wp = wallpaper_get(i);
        int px = x + i * (preview_size + preview_padding);
        int py = y;

        struct rect prev = { px, py, (u32)preview_size, (u32)preview_size };
        graphics_fill_rounded_rect(ctx, prev, 8, wp->preview_color | 0xFF000000U | (current_alpha << 24));

        // Highlight current
        if (i == g_current_wallpaper_index) {
            graphics_draw_rounded_rect(ctx, prev, 8, 0xFF10B981 | (current_alpha << 24));
        }

        // Checkmark for current
        if (i == g_current_wallpaper_index) {
            graphics_draw_text(ctx, g_shell_font, 16, px + 14, py + 12, "\xE2\x9C\x93", 0xFF10B981 | (current_alpha << 24));
        }
    }

    // Next button
    int next_btn_x = x + wallpaper_count * (preview_size + preview_padding) + 8;
    int next_btn_y = y;
    int next_btn_w = 64;
    int next_btn_h = preview_size;
    struct rect next_btn = { next_btn_x, next_btn_y, (u32)next_btn_w, (u32)next_btn_h };
    int next_hovered = (g_shell.control_hover_item == 100);  // Special index for next button
    color_t next_bg = next_hovered ? 0xFF10B981 : 0xFF1E293B;
    shell_draw_glass_panel_impl(ctx, next_btn, 8, next_bg, current_alpha);
    graphics_draw_text(ctx, g_shell_font, 12, next_btn_x + 8, next_btn_y + 16, "Next", 0xFFFFFFFF);

    y += preview_size + 24;

    // ===== POWER FOOTER =====
    // Separator line
    struct rect sep = { x, y, (u32)(panel_width - 32), 1 };
    graphics_fill_rect(ctx, sep, 0xFF1E293B | (current_alpha << 24));
    y += 16;

    // Settings icon (left)
    struct rect settings_btn = { x, y, 40, 40 };
    int settings_hovered = (g_shell.control_hover_item == 200);
    color_t settings_bg = settings_hovered ? 0xFF1E293B : 0xFF0D141A;
    shell_draw_glass_panel_impl(ctx, settings_btn, 10, settings_bg, current_alpha);
    graphics_draw_text(ctx, g_shell_font, 18, x + 10, y + 8, "\xE2\x9A\x99", 0xFFE2E8F0);  // Gear icon

    // Power buttons (right)
    struct {
        const char* label;
        int action;  // 0=lock, 1=restart, 2=shutdown
    } power_btns[3] = {
        { "Lock", 0 },
        { "Restart", 1 },
        { "Shutdown", 2 },
    };

    int btn_w = 72;
    int btn_h = 40;
    int btn_spacing = 8;
    int total_btn_w = 3 * btn_w + 2 * btn_spacing;
    int btn_start_x = panel_x + panel_width - 16 - total_btn_w;

    for (int i = 0; i < 3; i++) {
        int bx = btn_start_x + i * (btn_w + btn_spacing);
        struct rect pwr_btn = { bx, y, (u32)btn_w, (u32)btn_h };
        int pwr_hovered = (g_shell.control_hover_item == 300 + i);
        color_t pwr_bg = pwr_hovered ? 0xFF1E293B : 0xFF0D141A;
        color_t pwr_text = (i == 2) ? 0xFFEF4444 : 0xFFE2E8F0;  // Shutdown in red

        shell_draw_glass_panel_impl(ctx, pwr_btn, 10, pwr_bg, current_alpha);
        u32 tw = font_measure_text(g_shell_font, 12, power_btns[i].label);
        graphics_draw_text(ctx, g_shell_font, 12,
            bx + (btn_w - (i32)tw) / 2, y + 12,
            power_btns[i].label, pwr_text);
    }
}

// Legacy function for compatibility
void shell_render_control_center(struct graphics_context* ctx) {
    shell_render_control_center_popover(ctx);
}

void shell_render_launcher(struct graphics_context* ctx) {
    // Full-screen overlay with app grid
    u32 alpha = (200U * g_shell.launcher_animation) / 1000U;
    struct rect overlay = { 0, 0, (u32)g_shell.screen_width, (u32)g_shell.screen_height };
    graphics_fill_rect(ctx, overlay, (alpha << 24) | 0x070B0E);

    // Search bar at top
    int search_y = 80;
    struct rect search = { 100, search_y, (u32)(g_shell.screen_width - 200), 48 };
    shell_draw_glass_panel_impl(ctx, search, 24, 0xFF0A1418, 220);
    graphics_draw_text(ctx, g_shell_font, 16, search.x + 16, search.y + 14, "Search apps...", 0xFF64748B);

    // App grid
    int grid_y = search_y + 80;
    int icon_size = 96;
    int icon_padding = 24;
    int cols = (g_shell.screen_width - icon_padding) / (icon_size + icon_padding);

    const char* apps[][3] = {
        { "Terminal", "orbitterm", ">" },
        { "Files", "files", "F" },
        { "Browser", "browser", "B" },
        { "Settings", "control", "S" },
        { "Editor", "editor", "E" },
        { "Monitor", "monitor", "M" },
        { "Calculator", "calc", "C" },
        { "Notes", "notes", "N" },
    };
    int app_count = 8;

    for (int i = 0; i < app_count; i++) {
        int col = i % cols;
        int row = i / cols;
        int x = icon_padding + col * (icon_size + icon_padding);
        int y = grid_y + row * (icon_size + icon_padding + 40);

        // App tile
        struct rect tile = { x, y, (u32)icon_size, (u32)icon_size };
        shell_draw_glass_panel_impl(ctx, tile, 16, 0xFF0A1418, 200);

        // Icon
        graphics_draw_text(ctx, g_shell_font, 36, x + (icon_size - 18) / 2, y + 26, apps[i][2], 0xFFFFFFFF);

        // Name
        u32 tw = font_measure_text(g_shell_font, 14, apps[i][0]);
        graphics_draw_text(ctx, g_shell_font, 14, x + (icon_size - (i32)tw) / 2, y + icon_size + 8, apps[i][0], 0xFFFFFFFF);
    }

    // Hint
    graphics_draw_text(ctx, g_shell_font, 12,
        (g_shell.screen_width - 300) / 2, g_shell.screen_height - 40,
        "Press Super to close - Click or press Enter to launch", 0xFF64748B);
}

void shell_render_spotlight(struct graphics_context* ctx) {
    // Centered search box
    int box_width = 640;
    int box_height = 80;
    int box_x = (g_shell.screen_width - box_width) / 2;
    int box_y = (g_shell.screen_height - box_height) / 2 - 100;

    struct rect box = { box_x, box_y, (u32)box_width, (u32)box_height };
    shell_draw_glass_panel_impl(ctx, box, 20, 0xFF070B0E, 240);

    // Search icon + text
    graphics_draw_text(ctx, g_shell_font, 24, box_x + 24, box_y + 20, "Search...", 0xFF64748B);

    // Results would go here
    int hint_y = box_y + box_height + 24;
    graphics_draw_text(ctx, g_shell_font, 13,
        (g_shell.screen_width - 280) / 2, hint_y,
        "Type to search apps, files, settings - Esc to close", 0xFF64748B);
}

void shell_handle_mouse_move(int x, int y) {
    g_shell.mouse_x = x;
    g_shell.mouse_y = y;

    // Update dock hover
    int old_hovered = g_shell.dock_hovered;
    g_shell.dock_hovered = shell_dock_hit_test(x, y);
    if (g_shell.dock_hovered != old_hovered) {
        g_shell.dock_animating = 1;
        g_shell.dock_animation_progress = 0;
    }

    // Update status pill hover
    struct rect pill = shell_get_status_pill_bounds();
    int pill_hovered = (x >= pill.x && x < pill.x + (int)pill.w &&
                       y >= pill.y && y < pill.y + (int)pill.h);
    g_shell.status_pill_hovered = pill_hovered;

    // Update control center hover if open
    if (g_shell.state == SHELL_STATE_CONTROL) {
        shell_control_center_hit_test(x, y);
    }

    // Handle window dragging
    if (g_shell.grabbing_window >= 0) {
        struct window* win = window_find(g_shell.grabbing_window);
        if (win) {
            window_move(win, x - g_shell.grab_offset_x, y - g_shell.grab_offset_y);
        }
    }

    // Handle slider dragging
    if (g_shell.control_slider_drag >= 0) {
        struct rect pill = shell_get_status_pill_bounds();
        int panel_width = SHELL_CONTROL_WIDTH;
        int panel_x = pill.x + pill.w - panel_width;

        int slider_x = panel_x + 16;
        int slider_w = panel_width - 32;

        if (g_shell.control_slider_drag == 0) {  // Volume
            int rel_x = x - slider_x;
            if (rel_x < 0) rel_x = 0;
            if (rel_x > slider_w) rel_x = slider_w;
            g_shell.control.volume = (rel_x * 100) / slider_w;
        } else if (g_shell.control_slider_drag == 1) {  // Brightness
            int rel_x = x - slider_x;
            if (rel_x < 0) rel_x = 0;
            if (rel_x > slider_w) rel_x = slider_w;
            g_shell.control.brightness = (rel_x * 100) / slider_w;
        }
    }
}

void shell_handle_mouse_down(int x, int y, int button) {
    g_shell.mouse_buttons |= (1 << button);

    // Check status pill click (opens control center)
    struct rect pill = shell_get_status_pill_bounds();
    if (x >= pill.x && x < pill.x + (int)pill.w &&
        y >= pill.y && y < pill.y + (int)pill.h && button == 0) {
        shell_toggle_control_center();
        return;
    }

    // Check dock click
    int dock_idx = shell_dock_hit_test(x, y);
    if (dock_idx >= 0) {
        struct dock_item* item = &g_shell.dock[dock_idx];
        if (item->running && item->window_id >= 0) {
            // Focus existing window
            window_focus_id(item->window_id);
        } else {
            // Launch app
            shell_launch_app(item->exec_name);
        }
        return;
    }

    // Handle control center input if open
    if (g_shell.state == SHELL_STATE_CONTROL) {
        shell_handle_control_center_input(x, y, button, 1);
        // If click was inside control center, don't process further
        int hit = shell_control_center_hit_test(x, y);
        if (hit >= 0) return;
    }

    // Check window click (for focus/drag)
    struct window* win = window_find_at(x, y);
    if (win) {
        if (button == 0) {  // Left click
            window_focus(win);
            // Check if clicking title bar for drag
            if (y < win->y + 32) {
                g_shell.grabbing_window = (int)win->id;
                g_shell.grab_offset_x = x - win->x;
                g_shell.grab_offset_y = y - win->y;
            }
            // Check close button
            if (x >= win->x + (i32)win->fb_width - 36 &&
                x < win->x + (i32)win->fb_width - 4 &&
                y >= win->y + 4 && y < win->y + 36) {
                shell_request_close((int)win->id);
            }
            // Check maximize button
            if (x >= win->x + (i32)win->fb_width - 72 &&
                x < win->x + (i32)win->fb_width - 40 &&
                y >= win->y + 4 && y < win->y + 36) {
                shell_toggle_maximize((int)win->id);
            }
            // Check minimize button
            if (x >= win->x + (i32)win->fb_width - 108 &&
                x < win->x + (i32)win->fb_width - 76 &&
                y >= win->y + 4 && y < win->y + 36) {
                shell_minimize_window((int)win->id);
            }
        }
    } else {
        // Click on desktop - unfocus
        window_focus_id(-1);
    }
}

void shell_handle_mouse_up(int x, int y, int button) {
    // Handle control center input release if open
    if (g_shell.state == SHELL_STATE_CONTROL) {
        shell_handle_control_center_input(x, y, button, 0);
    }

    g_shell.mouse_buttons &= ~(1 << button);

    if (button == 0) {  // Left click release
        g_shell.grabbing_window = -1;
        g_shell.control_slider_drag = -1;
    }
}

int shell_control_center_hit_test(int x, int y) {
    struct rect pill = shell_get_status_pill_bounds();
    int panel_width = SHELL_CONTROL_WIDTH;
    int panel_x = pill.x + pill.w - panel_width;
    int panel_y = pill.y + pill.h + SHELL_CONTROL_MARGIN_BELOW_PILL;
    int panel_height = 520;

    struct rect panel = { panel_x, panel_y, (u32)panel_width, (u32)panel_height };

    if (x < panel.x || x >= panel.x + (int)panel.w ||
        y < panel.y || y >= panel.y + (int)panel.h) {
        g_shell.control_hover_item = -1;
        return -1;
    }

    int rel_x = x - panel_x;
    int rel_y = y - panel_y;

    int content_x = 16;
    int content_y = 16;

    // Quick toggles area (4 toggles, 2x2)
    // Each toggle: toggle_w x toggle_h, 2 columns
    int toggle_w = (panel_width - 48) / 2;
    int toggle_h = 44;
    int toggles_y = content_y + 24;  // After "QUICK TOGGLES" label

    if (rel_y >= toggles_y && rel_y < toggles_y + 2 * (toggle_h + 12)) {
        int col = (rel_x - content_x) / (toggle_w + 16);
        int row = (rel_y - toggles_y) / (toggle_h + 12);
        if (col >= 0 && col < 2 && row >= 0 && row < 2) {
            int idx = row * 2 + col;
            g_shell.control_hover_item = idx;
            return idx;
        }
    }

    // Volume slider
    int vol_slider_y = toggles_y + 2 * (toggle_h + 12) + 20 + 22;
    if (rel_y >= vol_slider_y && rel_y < vol_slider_y + 30) {
        g_shell.control_hover_item = -1;
        return 0;  // In volume slider area
    }

    // Brightness slider
    int bright_slider_y = vol_slider_y + 36 + 22;
    if (rel_y >= bright_slider_y && rel_y < bright_slider_y + 30) {
        g_shell.control_hover_item = -1;
        return 0;  // In brightness slider area
    }

    // Wallpaper quick bar
    int wp_y = bright_slider_y + 30 + 10;
    int preview_size = 48;
    int preview_padding = 8;
    int wallpaper_count = wallpaper_get_count();

    if (rel_y >= wp_y && rel_y < wp_y + preview_size) {
        // Check wallpaper previews
        for (int i = 0; i < wallpaper_count; i++) {
            int px = content_x + i * (preview_size + preview_padding);
            if (rel_x >= px && rel_x < px + preview_size) {
                g_shell.control_hover_item = -1;
                return 0;
            }
        }
        // Next button
        int next_btn_x = content_x + wallpaper_count * (preview_size + preview_padding) + 8;
        int next_btn_w = 64;
        if (rel_x >= next_btn_x && rel_x < next_btn_x + next_btn_w) {
            g_shell.control_hover_item = 100;
            return 100;
        }
    }

    // Power footer
    int power_y = wp_y + preview_size + 24 + 16;  // + separator
    int btn_w = 72;
    int btn_h = 40;
    int btn_spacing = 8;
    int total_btn_w = 3 * btn_w + 2 * btn_spacing;
    int btn_start_x = panel_width - 16 - total_btn_w;

    if (rel_y >= power_y && rel_y < power_y + btn_h) {
        // Settings button (left)
        if (rel_x >= content_x && rel_x < content_x + 40) {
            g_shell.control_hover_item = 200;
            return 200;
        }
        // Power buttons (right)
        for (int i = 0; i < 3; i++) {
            int bx = btn_start_x + i * (btn_w + btn_spacing);
            if (rel_x >= bx && rel_x < bx + btn_w) {
                g_shell.control_hover_item = 300 + i;
                return 300 + i;
            }
        }
    }

    g_shell.control_hover_item = -1;
    return -1;
}

void shell_handle_control_center_input(int x, int y, int button, int pressed) {
    if (g_shell.state != SHELL_STATE_CONTROL) return;

    int hit = shell_control_center_hit_test(x, y);

    if (button == 0) {  // Left click
        if (pressed) {
            // Quick toggles (0-3)
            if (hit >= 0 && hit <= 3) {
                int* toggle_vals[4] = {
                    &g_shell.control.network_on,
                    &g_shell.control.dnd_on,
                    &g_shell.control.auto_rotate_on,
                    &g_shell.control.glass_on
                };
                *toggle_vals[hit] = !*toggle_vals[hit];
                return;
            }

            // Next wallpaper button
            if (hit == 100) {
                wallpaper_next();
                return;
            }

            // Wallpaper previews (click to select)
            struct rect pill = shell_get_status_pill_bounds();
            int panel_width = SHELL_CONTROL_WIDTH;
            int panel_x = pill.x + pill.w - panel_width;
            int panel_y = pill.y + pill.h + SHELL_CONTROL_MARGIN_BELOW_PILL;

            int content_x = 16;
            int wp_y = 16 + 24 + 2 * (44 + 12) + 20 + 22 + 8 + 36 + 22 + 8 + 30 + 10;
            int preview_size = 48;
            int preview_padding = 8;
            int wallpaper_count = wallpaper_get_count();

            int rel_x = x - panel_x;
            int rel_y = y - panel_y;

            if (rel_y >= wp_y && rel_y < wp_y + preview_size) {
                for (int i = 0; i < wallpaper_count; i++) {
                    int px = content_x + i * (preview_size + preview_padding);
                    if (rel_x >= px && rel_x < px + preview_size) {
                        wallpaper_set(i);
                        return;
                    }
                }
            }

            // Settings button
            if (hit == 200) {
                shell_launch_app("control");
                return;
            }

            // Power buttons
            if (hit >= 300 && hit <= 302) {
                switch (hit - 300) {
                    case 0:  // Lock
                        // For now, just close control center
                        shell_toggle_control_center();
                        break;
                    case 1:  // Restart
                        system_reboot();
                        break;
                    case 2:  // Shutdown
                        system_shutdown();
                        break;
                }
                return;
            }

            // Slider drag start
            int vol_slider_y = 16 + 24 + 2 * (44 + 12) + 20 + 22;
            int bright_slider_y = vol_slider_y + 36 + 22;
            int slider_w = panel_width - 32;

            if (rel_y >= vol_slider_y && rel_y < vol_slider_y + 30 &&
                rel_x >= content_x && rel_x < content_x + slider_w) {
                g_shell.control_slider_drag = 0;  // Volume
                // Start dragging
                return;
            }

            if (rel_y >= bright_slider_y && rel_y < bright_slider_y + 30 &&
                rel_x >= content_x && rel_x < content_x + slider_w) {
                g_shell.control_slider_drag = 1;  // Brightness
                return;
            }
        } else {
            // Mouse up - end slider drag
            g_shell.control_slider_drag = -1;
        }
    }
}

// Set global accent color (applies to new windows and shell elements)
void shell_set_accent(color_t accent) {
    // Update existing dock items that should follow system accent
    for (int i = 0; i < g_shell.dock_count; i++) {
        // Terminal and Settings use system accent
        if (strcmp(g_shell.dock[i].exec_name, "orbitterm") == 0 ||
            strcmp(g_shell.dock[i].exec_name, "control") == 0) {
            g_shell.dock[i].accent_color = accent;
        }
    }
}

// Reboot via ACPI/8042
void system_reboot(void) {
    serial_puts("System reboot requested...\n");

    // Try ACPI reboot first (reset register)
    // Write to I/O port 0xCF9 (reset register)
    outb(0xCF9, 0x06);  // Full reset

    // Fallback: keyboard controller (8042) reboot
    // Wait for input buffer empty
    while (inb(0x64) & 0x02) {}
    outb(0x64, 0xFE);  // Pulse reset

    // If we get here, halt
    while (1) {
        asm volatile("hlt");
    }
}

// Shutdown via ACPI
void system_shutdown(void) {
    serial_puts("System shutdown requested...\n");

    // Try ACPI shutdown via PM1a_CNT_BLK (SMI_CMD)
    // This is a simplified version - real implementation would parse FADT

    // Try QEMU/VM shutdown via port 0x604 (QEMU) or 0xB004 (Bochs)
    outw(0x604, 0x2000);  // QEMU
    outw(0xB004, 0x2000); // Bochs

    // Try ACPI S5 state (if we had FADT)
    // For now, just halt
    while (1) {
        asm volatile("hlt");
    }
}

void shell_handle_key_down(int keycode) {
    if (keycode >= 0 && keycode < 256) {
        g_shell.keys_pressed[keycode] = 1;
    }
    if (keycode == KEY_LMETA || keycode == KEY_RMETA) {
        g_shell.super_pressed = 1;
    }

    // Super key combinations
    if (g_shell.super_pressed) {
        switch (keycode) {
            case KEY_SPACE:
                shell_toggle_spotlight();
                break;
            case KEY_C:
                shell_toggle_control_center();
                break;
            case KEY_TAB:
                shell_enter_overview();
                break;
            case KEY_ENTER:
                shell_toggle_launcher();
                break;
            case KEY_W:
                if (g_shell.focused_window_id >= 0) {
                    shell_request_close(g_shell.focused_window_id);
                }
                break;
            case KEY_M:
                if (g_shell.focused_window_id >= 0) {
                    shell_toggle_maximize(g_shell.focused_window_id);
                }
                break;
            case KEY_N:
                if (g_shell.focused_window_id >= 0) {
                    shell_minimize_window(g_shell.focused_window_id);
                }
                break;
            case KEY_LEFT:
                wallpaper_prev();
                break;
            case KEY_RIGHT:
                wallpaper_next();
                break;
        }
    }

    // Escape key closes overlays
    if (keycode == KEY_ESC) {
        if (g_shell.state == SHELL_STATE_OVERVIEW) {
            shell_exit_overview();
        } else if (g_shell.state == SHELL_STATE_CONTROL) {
            shell_toggle_control_center();
        } else if (g_shell.state == SHELL_STATE_LAUNCHER) {
            shell_toggle_launcher();
        } else if (g_shell.state == SHELL_STATE_SPOTLIGHT) {
            g_shell.state = SHELL_STATE_NORMAL;
        }
    }

    // F2 hotkey for testing - opens terminal
    if (keycode == KEY_F2) {
        shell_launch_app("orbitterm");
    }
}

void shell_handle_key_up(int keycode) {
    if (keycode >= 0 && keycode < 256) {
        g_shell.keys_pressed[keycode] = 0;
    }
    if (keycode == KEY_LMETA || keycode == KEY_RMETA) {
        g_shell.super_pressed = 0;
    }
}

// ============================================================================
// Dock Management
// ============================================================================

int shell_dock_add(const char* name, const char* exec_name, int pinned, color_t accent) {
    if (g_shell.dock_count >= SHELL_DOCK_MAX_APPS) return -1;

    struct dock_item* item = &g_shell.dock[g_shell.dock_count++];
    strncpy(item->name, name, sizeof(item->name) - 1);
    strncpy(item->exec_name, exec_name, sizeof(item->exec_name) - 1);
    item->window_id = -1;
    item->running = 0;
    item->pinned = pinned;
    item->accent_color = accent;

    return g_shell.dock_count - 1;
}

void shell_dock_remove(const char* exec_name) {
    for (int i = 0; i < g_shell.dock_count; i++) {
        if (strcmp(g_shell.dock[i].exec_name, exec_name) == 0) {
            // Shift remaining items
            for (int j = i; j < g_shell.dock_count - 1; j++) {
                g_shell.dock[j] = g_shell.dock[j + 1];
            }
            g_shell.dock_count--;
            return;
        }
    }
}

void shell_dock_set_running(const char* exec_name, int running, int window_id) {
    for (int i = 0; i < g_shell.dock_count; i++) {
        if (strcmp(g_shell.dock[i].exec_name, exec_name) == 0) {
            g_shell.dock[i].running = running;
            g_shell.dock[i].window_id = window_id;
            return;
        }
    }
}

struct dock_item* shell_dock_find(const char* exec_name) {
    for (int i = 0; i < g_shell.dock_count; i++) {
        if (strcmp(g_shell.dock[i].exec_name, exec_name) == 0) {
            return &g_shell.dock[i];
        }
    }
    return NULL;
}

// ============================================================================
// Window Management Integration
// ============================================================================

void shell_on_window_created(struct window* win) {
    // Find matching dock item
    struct dock_item* item = shell_dock_find(win->exec_name);
    if (item) {
        item->running = 1;
        item->window_id = win->id;
    }
}

void shell_on_window_destroyed(struct window* win) {
    struct dock_item* item = shell_dock_find(win->exec_name);
    if (item) {
        item->running = 0;
        item->window_id = -1;
    }

    if (g_shell.grabbing_window == (int)win->id) {
        g_shell.grabbing_window = -1;
    }
    if (g_shell.focused_window_id == (int)win->id) {
        g_shell.focused_window_id = -1;
    }
}

void shell_on_window_focus(int window_id) {
    g_shell.focused_window_id = window_id;
}

void shell_request_close(int window_id) {
    struct window* win = window_find(window_id);
    if (win) {
        window_close(win);
    }
}

void shell_toggle_maximize(int window_id) {
    struct window* win = window_find(window_id);
    if (win) {
        window_toggle_maximize(win);
    }
}

void shell_minimize_window(int window_id) {
    struct window* win = window_find(window_id);
    if (win) {
        window_minimize(win);
    }
}

// ============================================================================
// Shell States
// ============================================================================

void shell_enter_overview(void) {
    if (g_shell.state != SHELL_STATE_OVERVIEW) {
        g_shell.prev_state = g_shell.state;
        g_shell.state = SHELL_STATE_OVERVIEW;
        g_shell.overview_animation = 0;
    }
}

void shell_exit_overview(void) {
    if (g_shell.state == SHELL_STATE_OVERVIEW) {
        g_shell.state = g_shell.prev_state;
    }
}

void shell_toggle_control_center(void) {
    if (g_shell.state == SHELL_STATE_CONTROL) {
        g_shell.state = SHELL_STATE_NORMAL;
    } else {
        g_shell.prev_state = g_shell.state;
        g_shell.state = SHELL_STATE_CONTROL;
        g_shell.control_animation = 0;
    }
}

void shell_toggle_launcher(void) {
    if (g_shell.state == SHELL_STATE_LAUNCHER) {
        g_shell.state = SHELL_STATE_NORMAL;
    } else {
        g_shell.prev_state = g_shell.state;
        g_shell.state = SHELL_STATE_LAUNCHER;
        g_shell.launcher_animation = 0;
    }
}

void shell_toggle_spotlight(void) {
    if (g_shell.state == SHELL_STATE_SPOTLIGHT) {
        g_shell.state = SHELL_STATE_NORMAL;
    } else {
        g_shell.prev_state = g_shell.state;
        g_shell.state = SHELL_STATE_SPOTLIGHT;
    }
}

// ============================================================================
// Utility
// ============================================================================

const char* shell_get_time_string(void) {
    return g_shell.clock_buffer;
}

void shell_draw_glass_panel(struct graphics_context* ctx, struct rect bounds, int radius, color_t tint, int opacity) {
    shell_draw_glass_panel_impl(ctx, bounds, radius, tint, opacity);
}

void shell_draw_dock_item(struct graphics_context* ctx, struct dock_item* item, struct rect bounds, u32 hover_progress, int running) {
    shell_draw_dock_item_impl(ctx, item, bounds, hover_progress, running);
}

int shell_launch_app(const char* exec_name) {
    // Launch the actual application
    serial_printf("Launching app: %s\n", exec_name);

    if (strcmp(exec_name, "orbitterm") == 0) {
        // Launch OrbitTerm
        if (terminal_init() == 0) {
            shell_dock_set_running(exec_name, 1, g_terminal.window ? (int)g_terminal.window->id : -1);
            return g_terminal.window ? (int)g_terminal.window->id : 0;
        }
        return -1;
    } else if (strcmp(exec_name, "control") == 0) {
        // Toggle control center
        shell_toggle_control_center();
        return 0;
    } else if (strcmp(exec_name, "orbitfiles") == 0) {
        // Launch OrbitFiles
        if (orbitfiles_init() == 0) {
            shell_dock_set_running(exec_name, 1, g_orbitfiles.window ? (int)g_orbitfiles.window->id : -1);
            return g_orbitfiles.window ? (int)g_orbitfiles.window->id : 0;
        }
        return -1;
    } else if (strcmp(exec_name, "orbitsettings") == 0) {
        // Launch OrbitSettings
        if (orbitsettings_init() == 0) {
            shell_dock_set_running(exec_name, 1, g_orbitsettings.window ? (int)g_orbitsettings.window->id : -1);
            return g_orbitsettings.window ? (int)g_orbitsettings.window->id : 0;
        }
        return -1;
    } else {
        // For other apps, create a placeholder window
        struct window* win = window_create(exec_name, 100, 100, 800, 500, 0);
        if (win) {
            strncpy(win->exec_name, exec_name, sizeof(win->exec_name) - 1);
            // Set window properties based on app
            if (strcmp(exec_name, "files") == 0) {
                win->accent_color = 0xFF3B82F6;
            } else if (strcmp(exec_name, "browser") == 0) {
                win->accent_color = 0xFF8B5CF6;
            } else if (strcmp(exec_name, "editor") == 0) {
                win->accent_color = 0xFFF59E0B;
            } else if (strcmp(exec_name, "monitor") == 0) {
                win->accent_color = 0xFFEF4444;
            } else {
                win->accent_color = 0xFF64748B;
            }

            window_center(win);
            window_show(win);
            shell_dock_set_running(exec_name, 1, (int)win->id);
            shell_on_window_created(win);
            return (int)win->id;
        }
        return -1;
    }
}

// ============================================================================
// Shell Commands (for OrbitTerm)
// ============================================================================

void shell_cmd_dock(int argc, char* argv[]) {
    if (argc < 2) {
        serial_puts("Dock items:\n");
        for (int i = 0; i < g_shell.dock_count; i++) {
            struct dock_item* item = &g_shell.dock[i];
            serial_printf("  [%d] %s (%s) - %s\n", i, item->name, item->exec_name,
                item->running ? "RUNNING" : (item->pinned ? "PINNED" : "AVAILABLE"));
        }
        return;
    }

    if (strcmp(argv[1], "add") == 0 && argc >= 4) {
        color_t accent = 0xFF64748B;
        if (argc >= 5) accent = (color_t)strtoul(argv[4], NULL, 16);
        shell_dock_add(argv[2], argv[3], 1, accent);
        serial_printf("Added to dock: %s\n", argv[2]);
    } else if (strcmp(argv[1], "remove") == 0 && argc >= 3) {
        shell_dock_remove(argv[2]);
        serial_printf("Removed from dock: %s\n", argv[2]);
    } else {
        serial_puts("Usage: dock [add <name> <exec> [accent]] | [remove <exec>]\n");
    }
}

void shell_cmd_windows(int argc, char* argv[]) {
    (void)argc; (void)argv;
    struct window* windows[32];
    int count = window_get_all(windows, 32);
    serial_printf("Open windows (%d):\n", count);
    for (int i = 0; i < count; i++) {
        struct window* w = windows[i];
        serial_printf("  [%d] %s (ID: %d) %s %s\n", i, w->title, w->id,
            w->maximized ? "[MAX]" : "", w->minimized ? "[MIN]" : "");
    }
}

void shell_cmd_focus(int argc, char* argv[]) {
    if (argc < 2) {
        serial_puts("Usage: focus <window_id>\n");
        return;
    }
    int id = atoi(argv[1]);
    window_focus_id(id);
}

void shell_cmd_overview(int argc, char* argv[]) {
    (void)argc; (void)argv;
    shell_enter_overview();
    serial_puts("Entered window overview\n");
}