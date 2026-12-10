/*
 * OrbitOS Window Manager
 * Window structure, chrome, z-order, focus management
 */

#ifndef WINDOW_H
#define WINDOW_H

#include <stdint.h>
#include "kernel.h"
#include "graphics.h"
#include "keyboard.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Constants
// ============================================================================

#define WINDOW_TITLE_HEIGHT     28
#define WINDOW_BORDER_WIDTH     2
#define WINDOW_RESIZE_HANDLE    16
#define WINDOW_MIN_WIDTH        120
#define WINDOW_MIN_HEIGHT       80
#define WINDOW_MAX_COUNT        32

// Window flags
#define WINDOW_FLAG_VISIBLE     (1 << 0)
#define WINDOW_FLAG_FOCUSED     (1 << 1)
#define WINDOW_FLAG_DRAGGING    (1 << 2)
#define WINDOW_FLAG_RESIZING    (1 << 3)
#define WINDOW_FLAG_CLOSED      (1 << 4)
#define WINDOW_FLAG_NO_CHROME   (1 << 5)  // No title bar/borders
#define WINDOW_FLAG_FULLSCREEN  (1 << 6)

// Window chrome colors (OrbitOS theme)
#define COLOR_CHROME_BG         0xFF1E1E2E
#define COLOR_CHROME_BG_FOCUSED 0xFF2A2A3E
#define COLOR_CHROME_BORDER     0xFF3A3A4E
#define COLOR_CHROME_BORDER_FOCUSED 0xFF5A8AFF
#define COLOR_CHROME_TEXT       0xFFCDD6F4
#define COLOR_CHROME_TEXT_DIM   0xFF6C7086
#define COLOR_CLOSE_BG          0xFFE06C75
#define COLOR_CLOSE_HOVER       0xFFFF6B6B
#define COLOR_MIN_BG            0xFFE5C07B
#define COLOR_MAX_BG            0xFF98C379

// ============================================================================
// Window Structure
// ============================================================================

struct window {
    // Identification
    u32 id;                     // Unique window ID
    char title[64];             // Window title
    char exec_name[32];         // Associated executable name
    color_t accent_color;       // Accent color for shell/dock

    // Geometry
    i32 x, y;                   // Position (top-left)
    u32 width, height;          // Client area size (excludes chrome)
    u32 min_width, min_height;  // Minimum size
    u32 max_width, max_height;  // Maximum size (0 = unlimited)
    i32 saved_x, saved_y;       // Saved geometry before maximize
    u32 saved_w, saved_h;

    // Framebuffer
    struct framebuffer* fb;     // Window's own framebuffer
    u32 fb_width, fb_height;    // Framebuffer dimensions (includes chrome)

    // State
    u32 flags;                  // Window flags
    u8 z_order;                 // Z-order (0 = bottom)
    int maximized;
    int minimized;

    // Input handling
    i32 drag_offset_x, drag_offset_y;  // For dragging
    u8 resize_edge;             // Which edge/corner is being resized

    // Callbacks
    void (*on_draw)(struct window* win);      // Draw client area
    void (*on_key)(struct window* win, struct key_event* ev);
    void (*on_mouse)(struct window* win, i32 x, i32 y, u8 buttons);
    void (*on_close)(struct window* win);     // Return 0 to prevent close

    // Linked list for z-order
    struct window* prev;
    struct window* next;
};

extern struct window* g_window_list;  // Head of window list (bottom to top)
extern struct window* g_focused_window;

// ============================================================================
// Window Functions
// ============================================================================

// Create a new window
struct window* window_create(const char* title, i32 x, i32 y, u32 width, u32 height, u32 flags);

// Destroy a window
void window_destroy(struct window* win);

// Show/hide window
void window_show(struct window* win);
void window_hide(struct window* win);

// Focus management
void window_focus(struct window* win);
void window_unfocus(struct window* win);
struct window* window_get_focused(void);

// Move/resize
void window_move(struct window* win, i32 x, i32 y);
void window_resize(struct window* win, u32 width, u32 height);
void window_move_resize(struct window* win, i32 x, i32 y, u32 width, u32 height);

// Z-order
void window_raise(struct window* win);
void window_lower(struct window* win);
void window_bring_to_front(struct window* win);
void window_send_to_back(struct window* win);

// Input handling
int window_handle_key(struct window* win, struct key_event* ev);
int window_handle_mouse(struct window* win, i32 x, i32 y, u8 buttons, u8 pressed);

// Drawing - window chrome (title bar, borders)
void window_draw_chrome(struct window* win);
void window_draw_client(struct window* win);

// Get client area rectangle (excludes chrome)
void window_get_client_rect(struct window* win, i32* x, i32* y, u32* w, u32* h);

// Hit testing for chrome
enum {
    HT_NONE = 0,
    HT_CLIENT,
    HT_TITLEBAR,
    HT_CLOSE,
    HT_MINIMIZE,
    HT_MAXIMIZE,
    HT_LEFT,
    HT_RIGHT,
    HT_TOP,
    HT_BOTTOM,
    HT_TOPLEFT,
    HT_TOPRIGHT,
    HT_BOTTOMLEFT,
    HT_BOTTOMRIGHT
};

int window_hit_test(struct window* win, i32 x, i32 y);

// Window list iteration
struct window* window_get_next(struct window* win);
struct window* window_get_prev(struct window* win);
int window_count(void);

// Find window by ID
struct window* window_find_by_id(u32 id);
struct window* window_find(int id);
int window_get_all(struct window** out, int max_count);
struct window* window_find_at(i32 x, i32 y);
void window_focus_id(int id);
void window_close(struct window* win);
void window_center(struct window* win);
void window_toggle_maximize(struct window* win);
void window_minimize(struct window* win);

#ifdef __cplusplus
}
#endif

#endif // WINDOW_H