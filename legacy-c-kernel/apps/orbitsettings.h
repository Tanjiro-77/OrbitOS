/*
 * OrbitOS Settings Application (OrbitSettings)
 * System configuration UI with 4 pages: General, Display, Wallpaper, About
 */

#ifndef ORBITSETTINGS_H
#define ORBITSETTINGS_H

#include <stdint.h>
#include "kernel.h"
#include "graphics.h"
#include "window.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Configuration
// ============================================================================

#define ORBITSETTINGS_PAGES             4
#define ORBITSETTINGS_SIDEBAR_WIDTH     200
#define ORBITSETTINGS_CONTENT_PADDING   32
#define ORBITSETTINGS_ITEM_HEIGHT       48
#define ORBITSETTINGS_SECTION_GAP       24

// Page indices
#define ORBITSETTINGS_PAGE_GENERAL      0
#define ORBITSETTINGS_PAGE_DISPLAY      1
#define ORBITSETTINGS_PAGE_WALLPAPER    2
#define ORBITSETTINGS_PAGE_ABOUT        3

// ============================================================================
// Data Structures
// ============================================================================

struct orbitsettings_page {
    const char* title;
    const char* icon;           // Unicode icon
    void (*render)(struct graphics_context* ctx, int x, int y, int w, int h);
    void (*handle_key)(int keycode, int pressed);
    void (*handle_mouse)(i32 x, i32 y, u8 buttons, u8 pressed);
};

struct orbitsettings_state {
    struct window* window;
    struct font* font;

    int active_page;
    int sidebar_hover;          // Hovered sidebar item
    int anim_progress;          // 0-1000 for page transitions

    // General page state
    struct {
        int auto_login;         // 0/1
        int show_hidden;        // 0/1
        int animations_enabled; // 0/1
        int accent_index;       // 0=emerald, 1=cyan, 2=amber
    } general;

    // Display page state
    struct {
        int brightness;         // 0-100
        int scale;              // 100, 125, 150, 175, 200 (%)
        int refresh_rate;       // 60, 75, 120, 144
        int night_light;        // 0/1
        int night_light_strength; // 0-100
    } display;

    // Wallpaper page state
    struct {
        int selected_wallpaper; // Index in wallpaper engine
        int auto_rotate;        // 0/1
        int rotate_interval;    // Minutes (5, 15, 30, 60)
        int cross_fade;         // 0/1
    } wallpaper;

    // About page state (read-only)
    struct {
        const char* version;
        const char* build_date;
        const char* kernel_version;
        u64 uptime_ms;
        u32 total_memory;
        u32 free_memory;
    } about;
};

// Global state
extern struct orbitsettings_state g_orbitsettings;

// ============================================================================
// Core Functions
// ============================================================================

// Initialize OrbitSettings application
int orbitsettings_init(void);

// Main update loop
void orbitsettings_update(u32 dt_ms);

// Render to window framebuffer
void orbitsettings_render(struct graphics_context* ctx);

// Handle keyboard input
void orbitsettings_handle_key(int keycode, int pressed, int shift, int ctrl, int alt, int super);

// Handle text input
void orbitsettings_handle_text(const char* text);

// Handle mouse input
void orbitsettings_handle_mouse(i32 x, i32 y, u8 buttons, u8 pressed);

// Shutdown
void orbitsettings_shutdown(void);

// ============================================================================
// Page Management
// ============================================================================

// Switch to page
void orbitsettings_set_page(int page);

// Get current page
int orbitsettings_get_page(void);

// ============================================================================
// Settings Persistence
// ============================================================================

// Load settings from VFS config
void orbitsettings_load_config(void);

// Save settings to VFS config
void orbitsettings_save_config(void);

// Apply settings to system (accent, brightness, etc.)
void orbitsettings_apply(void);

// Reset to defaults
void orbitsettings_reset_defaults(void);

#ifdef __cplusplus
}
#endif

#endif // ORBITSETTINGS_H