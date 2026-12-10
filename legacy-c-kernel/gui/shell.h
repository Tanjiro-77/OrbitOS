/*
 * OrbitOS Floating Desktop Shell
 * Main desktop environment with dock, window management, and UI
 */

#ifndef SHELL_H
#define SHELL_H

#include <stdint.h>
#include "kernel.h"
#include "graphics.h"
#include "window.h"
#include "wallpaper.h"
#include "vfs.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Shell Configuration (from IDENTITY.md / TOKENS.md)
// ============================================================================

#define SHELL_DOCK_SIZE         56
#define SHELL_DOCK_MARGIN_BOTTOM 14
#define SHELL_DOCK_PADDING      8
#define SHELL_DOCK_ICON_SIZE    40
#define SHELL_DOCK_MAX_APPS     8
#define SHELL_DOCK_RADIUS       18

#define SHELL_STATUS_PILL_SIZE  36
#define SHELL_STATUS_PILL_MARGIN_TOP   12
#define SHELL_STATUS_PILL_MARGIN_RIGHT 14

#define SHELL_WINDOW_TITLEBAR   38
#define SHELL_WINDOW_RADIUS     14
#define SHELL_WIZARD_RADIUS     16
#define SHELL_CONTROL_WIDTH       320
#define SHELL_CONTROL_RADIUS      16
#define SHELL_CONTROL_MARGIN_BELOW_PILL 10

// Shell states
#define SHELL_STATE_NORMAL      0
#define SHELL_STATE_OVERVIEW    1  // Window overview (Super key)
#define SHELL_STATE_LAUNCHER    2  // App launcher
#define SHELL_STATE_CONTROL     3  // Control center (Super+C)
#define SHELL_STATE_SPOTLIGHT   4  // Spotlight search (Super+Space)

// ============================================================================
// Dock Item
// ============================================================================

struct dock_item {
    char name[32];
    char exec_name[32];      // Executable name (e.g., "orbitterm", "control")
    int window_id;           // Associated window ID (-1 if not running)
    int running;             // 1 if app is running
    int pinned;              // 1 if pinned to dock
    color_t accent_color;    // Accent color for indicator
};

// ============================================================================
// Shell State
// ============================================================================

// Control Center state
typedef struct {
    int volume;          // 0-100
    int brightness;      // 0-100
    int network_on;      // 2x2 toggles: Network
    int dnd_on;          // Do Not Disturb
    int auto_rotate_on;  // Auto-rotate
    int glass_on;        // Glass effect
} control_center_state_t;

struct shell_state {
    int screen_width;
    int screen_height;
    int state;                       // Current shell state
    int prev_state;                  // Previous state for transitions

    // Dock
    struct dock_item dock[SHELL_DOCK_MAX_APPS];
    int dock_count;
    int dock_hovered;                // Index of hovered dock item (-1 = none)
    int dock_animating;              // Animation in progress
    u32 dock_animation_progress;     // 0 to 1000

    // Top-right status pill
    int status_pill_hovered;         // Hover state for status pill

    // Animations (0 to 1000)
    u32 overview_animation;          // 0 = normal, 1000 = full overview
    u32 control_animation;           // 0 = closed, 1000 = open
    u32 launcher_animation;          // 0 = closed, 1000 = open

    // Input
    int mouse_x, mouse_y;
    int mouse_buttons;
    int keys_pressed[256];
    int super_pressed;

    // Focus
    int focused_window_id;           // Currently focused window
    int grabbing_window;             // Window being dragged
    int grab_offset_x, grab_offset_y;

    // Wallpaper
    int wallpaper_auto_rotate;
    u64 wallpaper_rotate_timer;      // Ticks until next rotation

    // Control Center
    control_center_state_t control;
    int control_hover_item;          // Hovered item in control center (-1 = none)
    int control_slider_drag;         // Which slider being dragged (-1 = none, 0 = volume, 1 = brightness)

    // Clock buffer for time display
    char clock_buffer[16];
};

// ============================================================================
// Global State
// ============================================================================

extern struct shell_state g_shell;

// ============================================================================
// Core Functions
// ============================================================================

// Initialize shell
void shell_init(int screen_width, int screen_height);

// Main shell update (called each frame)
void shell_update(u32 dt_ms);

// Render shell UI (dock, top bar, etc.)
void shell_render(struct graphics_context* ctx);
void shell_render_dock(struct graphics_context* ctx);
void shell_render_top_bar(struct graphics_context* ctx);
void shell_render_overview(struct graphics_context* ctx);
void shell_render_control_center(struct graphics_context* ctx);
void shell_render_launcher(struct graphics_context* ctx);
void shell_render_spotlight(struct graphics_context* ctx);

// Handle input events
void shell_handle_mouse_move(int x, int y);
void shell_handle_mouse_down(int x, int y, int button);
void shell_handle_mouse_up(int x, int y, int button);
void shell_handle_key_down(int keycode);
void shell_handle_key_up(int keycode);

// ============================================================================
// Dock Management
// ============================================================================

// Add app to dock
int shell_dock_add(const char* name, const char* exec_name, int pinned, color_t accent);

// Remove app from dock
void shell_dock_remove(const char* exec_name);

// Mark app as running/not running
void shell_dock_set_running(const char* exec_name, int running, int window_id);

// Get dock item by exec name
struct dock_item* shell_dock_find(const char* exec_name);

// ============================================================================
// Window Management Integration
// ============================================================================

// Called when a window is created
void shell_on_window_created(struct window* win);

// Called when a window is destroyed
void shell_on_window_destroyed(struct window* win);

// Called when window focus changes
void shell_on_window_focus(int window_id);

// Request window close
void shell_request_close(int window_id);

// Toggle window maximize
void shell_toggle_maximize(int window_id);

// Minimize window
void shell_minimize_window(int window_id);

// ============================================================================
// Shell States
// ============================================================================

// Enter window overview mode
void shell_enter_overview(void);

// Exit overview mode
void shell_exit_overview(void);

// Toggle control center
void shell_toggle_control_center(void);

// Toggle app launcher
void shell_toggle_launcher(void);

// Toggle spotlight search
void shell_toggle_spotlight(void);

// ============================================================================
// Utility
// ============================================================================

// Get current time string
const char* shell_get_time_string(void);

// Draw rounded rect with glass effect
void shell_draw_glass_panel(struct graphics_context* ctx, struct rect bounds, int radius, color_t tint, int opacity);

// Draw dock item
void shell_draw_dock_item(struct graphics_context* ctx, struct dock_item* item, struct rect bounds, u32 hover_progress, int running);

// Launch application by name
int shell_launch_app(const char* exec_name);

// Control Center specific
void shell_render_control_center_popover(struct graphics_context* ctx);
int shell_control_center_hit_test(int x, int y);
void shell_handle_control_center_input(int x, int y, int button, int pressed);

// Get status pill bounds
struct rect shell_get_status_pill_bounds(void);

// Reboot/Shutdown via ACPI/8042
void system_reboot(void);
void system_shutdown(void);

// Set global accent color
void shell_set_accent(color_t accent);

// ============================================================================
// Shell Commands (for OrbitTerm)
// ============================================================================

void shell_cmd_dock(int argc, char* argv[]);
void shell_cmd_windows(int argc, char* argv[]);
void shell_cmd_focus(int argc, char* argv[]);
void shell_cmd_overview(int argc, char* argv[]);

#ifdef __cplusplus
}
#endif

#endif // SHELL_H