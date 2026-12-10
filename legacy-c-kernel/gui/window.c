/*
 * OrbitOS Window Manager Implementation
 * Window creation, chrome drawing, z-order, focus management
 */

#include "window.h"
#include "graphics.h"
#include "serial.h"
#include "kernel.h"
#include "string.h"
#include "heap.h"
#include "mouse.h"

// ============================================================================
// Global State
// ============================================================================

struct window* g_window_list = NULL;
struct window* g_focused_window = NULL;
static u32 g_next_window_id = 1;

static struct framebuffer* window_alloc_fb(u32 width, u32 height) {
    u64 fb_size = (u64)width * height * 4;
    struct framebuffer* fb = (struct framebuffer*)kmalloc(sizeof(struct framebuffer) + fb_size);
    if (!fb) return NULL;

    memset(fb, 0, sizeof(struct framebuffer));
    fb->width = width;
    fb->height = height;
    fb->backbuffer_pitch = width * 4;
    fb->bpp = 32;
    fb->backbuffer = (u8*)fb + sizeof(struct framebuffer);
    return fb;
}

// ============================================================================
// Window Creation / Destruction
// ============================================================================

struct window* window_create(const char* title, i32 x, i32 y, u32 width, u32 height, u32 flags) {
    if (width < WINDOW_MIN_WIDTH) width = WINDOW_MIN_WIDTH;
    if (height < WINDOW_MIN_HEIGHT) height = WINDOW_MIN_HEIGHT;

    struct window* win = (struct window*)kmalloc(sizeof(struct window));
    if (!win) {
        serial_puts("WINDOW: Failed to allocate window struct\n");
        return NULL;
    }
    memset(win, 0, sizeof(struct window));

    win->id = g_next_window_id++;
    if (title) {
        strncpy(win->title, title, sizeof(win->title) - 1);
        win->title[sizeof(win->title) - 1] = '\0';
    } else {
        strcpy(win->title, "Window");
    }

    win->x = x;
    win->y = y;
    win->width = width;
    win->height = height;
    win->min_width = WINDOW_MIN_WIDTH;
    win->min_height = WINDOW_MIN_HEIGHT;
    win->max_width = 0;
    win->max_height = 0;
    win->flags = flags | WINDOW_FLAG_VISIBLE;

    // Create framebuffer (includes chrome if enabled)
    if (!(flags & WINDOW_FLAG_NO_CHROME)) {
        win->fb_width = width + 2 * WINDOW_BORDER_WIDTH;
        win->fb_height = height + WINDOW_TITLE_HEIGHT + WINDOW_BORDER_WIDTH;
    } else {
        win->fb_width = width;
        win->fb_height = height;
    }
    win->fb = window_alloc_fb(win->fb_width, win->fb_height);

    // Add to window list (at top of z-order)
    win->z_order = 0;
    win->prev = NULL;
    win->next = g_window_list;
    if (g_window_list) {
        g_window_list->prev = win;
    }
    g_window_list = win;

    // Update z-orders
    struct window* w = g_window_list;
    u8 z = 0;
    while (w) {
        w->z_order = z++;
        w = w->next;
    }

    // Focus this window
    window_focus(win);

    serial_printf("WINDOW: Created window %u '%s' at (%d,%d) %ux%u\n",
                  win->id, win->title, win->x, win->y, win->width, win->height);

    return win;
}

void window_destroy(struct window* win) {
    if (!win) return;

    // Remove from window list
    if (win->prev) {
        win->prev->next = win->next;
    } else {
        g_window_list = win->next;
    }
    if (win->next) {
        win->next->prev = win->prev;
    }

    // Update z-orders
    struct window* w = g_window_list;
    u8 z = 0;
    while (w) {
        w->z_order = z++;
        w = w->next;
    }

    // Unfocus if needed
    if (g_focused_window == win) {
        g_focused_window = g_window_list;  // Focus topmost remaining
        if (g_focused_window) {
            g_focused_window->flags |= WINDOW_FLAG_FOCUSED;
        }
    }

    // Free framebuffer
    if (win->fb) {
        kfree(win->fb);
    }

    // Call close callback
    if (win->on_close) {
        win->on_close(win);
    }

    kfree(win);
    serial_puts("WINDOW: Destroyed window\n");
}

// ============================================================================
// Show/Hide
// ============================================================================

void window_show(struct window* win) {
    if (!win) return;
    win->flags |= WINDOW_FLAG_VISIBLE;
}

void window_hide(struct window* win) {
    if (!win) return;
    win->flags &= ~WINDOW_FLAG_VISIBLE;
    if (g_focused_window == win) {
        g_focused_window = NULL;
    }
}

// ============================================================================
// Focus Management
// ============================================================================

void window_focus(struct window* win) {
    if (!win) return;
    if (g_focused_window == win) return;

    if (g_focused_window) {
        g_focused_window->flags &= ~WINDOW_FLAG_FOCUSED;
        // Redraw old focused window chrome
        window_draw_chrome(g_focused_window);
    }

    g_focused_window = win;
    win->flags |= WINDOW_FLAG_FOCUSED;
    window_raise(win);  // Bring to front when focused
    window_draw_chrome(win);
}

void window_unfocus(struct window* win) {
    if (!win) return;
    win->flags &= ~WINDOW_FLAG_FOCUSED;
    if (g_focused_window == win) {
        g_focused_window = NULL;
    }
    window_draw_chrome(win);
}

struct window* window_get_focused(void) {
    return g_focused_window;
}

// ============================================================================
// Move/Resize
// ============================================================================

void window_move(struct window* win, i32 x, i32 y) {
    if (!win) return;
    win->x = x;
    win->y = y;
}

void window_resize(struct window* win, u32 width, u32 height) {
    if (!win) return;

    if (width < win->min_width) width = win->min_width;
    if (height < win->min_height) height = win->min_height;
    if (win->max_width && width > win->max_width) width = win->max_width;
    if (win->max_height && height > win->max_height) height = win->max_height;

    // Need to recreate framebuffer
    if (win->fb) {
        kfree(win->fb);
    }

    win->width = width;
    win->height = height;

    if (!(win->flags & WINDOW_FLAG_NO_CHROME)) {
        win->fb_width = width + 2 * WINDOW_BORDER_WIDTH;
        win->fb_height = height + WINDOW_TITLE_HEIGHT + WINDOW_BORDER_WIDTH;
    } else {
        win->fb_width = width;
        win->fb_height = height;
    }

    win->fb = window_alloc_fb(win->fb_width, win->fb_height);

    window_draw_chrome(win);
    if (win->on_draw) win->on_draw(win);
}

void window_move_resize(struct window* win, i32 x, i32 y, u32 width, u32 height) {
    if (!win) return;
    win->x = x;
    win->y = y;
    window_resize(win, width, height);
}

// ============================================================================
// Z-Order
// ============================================================================

void window_raise(struct window* win) {
    if (!win || !win->next) return;  // Already at top

    // Remove from current position
    if (win->prev) {
        win->prev->next = win->next;
    } else {
        g_window_list = win->next;
    }
    win->next->prev = win->prev;

    // Find current top
    struct window* top = g_window_list;
    while (top && top->next) top = top->next;

    // Insert at top
    win->prev = top;
    win->next = NULL;
    if (top) top->next = win;
    else g_window_list = win;

    // Update z-orders
    struct window* w = g_window_list;
    u8 z = 0;
    while (w) {
        w->z_order = z++;
        w = w->next;
    }
}

void window_lower(struct window* win) {
    if (!win || !win->prev) return;  // Already at bottom

    // Remove from current position
    if (win->next) {
        win->next->prev = win->prev;
    }
    win->prev->next = win->next;

    // Insert at bottom
    win->next = g_window_list;
    win->prev = NULL;
    g_window_list->prev = win;
    g_window_list = win;

    // Update z-orders
    struct window* w = g_window_list;
    u8 z = 0;
    while (w) {
        w->z_order = z++;
        w = w->next;
    }
}

void window_bring_to_front(struct window* win) {
    window_raise(win);
}

void window_send_to_back(struct window* win) {
    window_lower(win);
}

// ============================================================================
// Input Handling
// ============================================================================

int window_handle_key(struct window* win, struct key_event* ev) {
    if (!win || !ev) return 0;
    if (win->on_key) {
        win->on_key(win, ev);
        return 1;
    }
    return 0;
}

int window_handle_mouse(struct window* win, i32 x, i32 y, u8 buttons, u8 pressed) {
    if (!win) return 0;

    // Convert screen coordinates to window-relative
    i32 wx = x - win->x;
    i32 wy = y - win->y;

    // Hit test
    int hit = window_hit_test(win, wx, wy);

    // Handle dragging/resizing
    if (pressed && (buttons & MOUSE_BTN_LEFT)) {
        if (hit == HT_TITLEBAR && !(win->flags & WINDOW_FLAG_NO_CHROME)) {
            win->flags |= WINDOW_FLAG_DRAGGING;
            win->drag_offset_x = wx;
            win->drag_offset_y = wy;
            return 1;
        } else if (hit >= HT_LEFT && hit <= HT_BOTTOMRIGHT) {
            win->flags |= WINDOW_FLAG_RESIZING;
            win->resize_edge = hit;
            return 1;
        } else if (hit == HT_CLOSE) {
            win->flags |= WINDOW_FLAG_CLOSED;
            if (win->on_close) {
                win->on_close(win);
            }
            return 1;
        }
    } else if (!pressed) {
        // Mouse released - stop dragging/resizing
        if (win->flags & WINDOW_FLAG_DRAGGING) {
            win->flags &= ~WINDOW_FLAG_DRAGGING;
            return 1;
        }
        if (win->flags & WINDOW_FLAG_RESIZING) {
            win->flags &= ~WINDOW_FLAG_RESIZING;
            win->resize_edge = HT_NONE;
            return 1;
        }
    }

    // Handle drag move
    if (win->flags & WINDOW_FLAG_DRAGGING) {
        window_move(win, x - win->drag_offset_x, y - win->drag_offset_y);
        return 1;
    }

    // Handle resize
    if (win->flags & WINDOW_FLAG_RESIZING) {
        u32 new_w = win->width;
        u32 new_h = win->height;
        i32 new_x = win->x;
        i32 new_y = win->y;

        switch (win->resize_edge) {
            case HT_LEFT:
                if ((i32)win->width + (win->x - x) > 0) {
                    new_w = (u32)((i32)win->width + (win->x - x));
                    new_x = x;
                }
                break;
            case HT_RIGHT:
                if (x > win->x) new_w = (u32)(x - win->x);
                break;
            case HT_TOP:
                if ((i32)win->height + (win->y - y) > 0) {
                    new_h = (u32)((i32)win->height + (win->y - y));
                    new_y = y;
                }
                break;
            case HT_BOTTOM:
                if (y > win->y) new_h = (u32)(y - win->y);
                break;
            case HT_TOPLEFT:
                if ((i32)win->width + (win->x - x) > 0) {
                    new_w = (u32)((i32)win->width + (win->x - x));
                    new_x = x;
                }
                if ((i32)win->height + (win->y - y) > 0) {
                    new_h = (u32)((i32)win->height + (win->y - y));
                    new_y = y;
                }
                break;
            case HT_TOPRIGHT:
                if (x > win->x) new_w = (u32)(x - win->x);
                if ((i32)win->height + (win->y - y) > 0) {
                    new_h = (u32)((i32)win->height + (win->y - y));
                    new_y = y;
                }
                break;
            case HT_BOTTOMLEFT:
                if ((i32)win->width + (win->x - x) > 0) {
                    new_w = (u32)((i32)win->width + (win->x - x));
                    new_x = x;
                }
                if (y > win->y) new_h = (u32)(y - win->y);
                break;
            case HT_BOTTOMRIGHT:
                if (x > win->x) new_w = (u32)(x - win->x);
                if (y > win->y) new_h = (u32)(y - win->y);
                break;
        }

        window_move_resize(win, new_x, new_y, new_w, new_h);
        return 1;
    }

    // Pass to client area handler
    if (hit == HT_CLIENT && win->on_mouse) {
        i32 cx, cy;
        u32 cw, ch;
        window_get_client_rect(win, &cx, &cy, &cw, &ch);
        win->on_mouse(win, wx - cx, wy - cy, buttons);
        return 1;
    }

    return 0;
}

// ============================================================================
// Drawing - Chrome
// ============================================================================

void window_draw_chrome(struct window* win) {
    if (!win || !win->fb || (win->flags & WINDOW_FLAG_NO_CHROME)) return;

    u32 fb_w = win->fb->width;
    u32 fb_h = win->fb->height;
    u32* pixels = (u32*)win->fb->backbuffer;
    u32 focused = (win->flags & WINDOW_FLAG_FOCUSED);

    // Clear with chrome background
    u32 bg_color = focused ? COLOR_CHROME_BG_FOCUSED : COLOR_CHROME_BG;
    for (u32 i = 0; i < fb_w * fb_h; i++) {
        pixels[i] = bg_color;
    }

    // Draw title bar
    u32 title_h = WINDOW_TITLE_HEIGHT;
    u32 border_w = WINDOW_BORDER_WIDTH;

    // Title bar background
    for (u32 y = 0; y < title_h; y++) {
        for (u32 x = 0; x < fb_w; x++) {
            pixels[y * fb_w + x] = bg_color;
        }
    }

    // Bottom border of title bar
    for (u32 x = 0; x < fb_w; x++) {
        pixels[title_h * fb_w + x] = focused ? COLOR_CHROME_BORDER_FOCUSED : COLOR_CHROME_BORDER;
    }

    // Window title text (simple, no font rendering yet)
    // Draw a simple indicator
    u32 text_color = focused ? COLOR_CHROME_TEXT : COLOR_CHROME_TEXT_DIM;
    for (u32 y = 6; y < title_h - 6; y++) {
        for (u32 x = 12; x < 12 + 8 * 10 && x < fb_w - 60; x++) {
            // Simple block for title placeholder
            if ((y == 6 || y == title_h - 7) || (x == 12 || x == 12 + 8 * 10 - 1)) {
                pixels[y * fb_w + x] = text_color;
            }
        }
    }

    // Close button (top-right)
    u32 btn_size = 16;
    u32 btn_y = (title_h - btn_size) / 2;
    u32 btn_x = fb_w - border_w - btn_size - 8;

    u32 close_color = COLOR_CLOSE_BG;
    for (u32 y = 0; y < btn_size; y++) {
        for (u32 x = 0; x < btn_size; x++) {
            u32 px = btn_x + x;
            u32 py = btn_y + y;
            if (px < fb_w && py < fb_h) {
                // Draw X
                if (x == y || x + y == btn_size - 1) {
                    pixels[py * fb_w + px] = 0xFFFFFFFF;
                } else {
                    pixels[py * fb_w + px] = close_color;
                }
            }
        }
    }

    // Side and bottom borders
    u32 border_color = focused ? COLOR_CHROME_BORDER_FOCUSED : COLOR_CHROME_BORDER;

    // Left border
    for (u32 y = 0; y < fb_h; y++) {
        for (u32 x = 0; x < border_w; x++) {
            pixels[y * fb_w + x] = border_color;
        }
    }

    // Right border
    for (u32 y = 0; y < fb_h; y++) {
        for (u32 x = fb_w - border_w; x < fb_w; x++) {
            pixels[y * fb_w + x] = border_color;
        }
    }

    // Bottom border
    for (u32 y = fb_h - border_w; y < fb_h; y++) {
        for (u32 x = 0; x < fb_w; x++) {
            pixels[y * fb_w + x] = border_color;
        }
    }
}

void window_draw_client(struct window* win) {
    if (!win || !win->fb) return;
    if (win->on_draw) {
        win->on_draw(win);
    }
}

// ============================================================================
// Client Rect
// ============================================================================

void window_get_client_rect(struct window* win, i32* x, i32* y, u32* w, u32* h) {
    if (!win) return;

    if (win->flags & WINDOW_FLAG_NO_CHROME) {
        if (x) *x = 0;
        if (y) *y = 0;
        if (w) *w = win->width;
        if (h) *h = win->height;
    } else {
        if (x) *x = WINDOW_BORDER_WIDTH;
        if (y) *y = WINDOW_TITLE_HEIGHT;
        if (w) *w = win->width;
        if (h) *h = win->height;
    }
}

// ============================================================================
// Hit Testing
// ============================================================================

int window_hit_test(struct window* win, i32 x, i32 y) {
    if (!win) return HT_NONE;

    if (!(win->flags & WINDOW_FLAG_VISIBLE)) return HT_NONE;

    u32 fb_w = win->fb_width;
    u32 fb_h = win->fb_height;
    u32 border_w = WINDOW_BORDER_WIDTH;
    u32 title_h = WINDOW_TITLE_HEIGHT;

    // Outside window
    if (x < 0 || x >= (i32)fb_w || y < 0 || y >= (i32)fb_h) {
        return HT_NONE;
    }

    // Close button
    u32 btn_size = 16;
    u32 btn_y = (title_h - btn_size) / 2;
    u32 btn_x = fb_w - border_w - btn_size - 8;
    if (x >= (i32)btn_x && x < (i32)(btn_x + btn_size) &&
        y >= (i32)btn_y && y < (i32)(btn_y + btn_size)) {
        return HT_CLOSE;
    }

    // Title bar (draggable area)
    if (y < (i32)title_h && !(win->flags & WINDOW_FLAG_NO_CHROME)) {
        return HT_TITLEBAR;
    }

    // Resize handles
    u32 handle = WINDOW_RESIZE_HANDLE;

    // Corners
    if (x < (i32)handle && y < (i32)handle) return HT_TOPLEFT;
    if (x >= (i32)(fb_w - handle) && y < (i32)handle) return HT_TOPRIGHT;
    if (x < (i32)handle && y >= (i32)(fb_h - handle)) return HT_BOTTOMLEFT;
    if (x >= (i32)(fb_w - handle) && y >= (i32)(fb_h - handle)) return HT_BOTTOMRIGHT;

    // Edges
    if (x < (i32)handle) return HT_LEFT;
    if (x >= (i32)(fb_w - handle)) return HT_RIGHT;
    if (y < (i32)handle) return HT_TOP;
    if (y >= (i32)(fb_h - handle)) return HT_BOTTOM;

    // Client area
    i32 cx, cy;
    u32 cw, ch;
    window_get_client_rect(win, &cx, &cy, &cw, &ch);
    if (x >= cx && x < (i32)(cx + cw) && y >= cy && y < (i32)(cy + ch)) {
        return HT_CLIENT;
    }

    return HT_NONE;
}

// ============================================================================
// Window List Iteration
// ============================================================================

struct window* window_get_next(struct window* win) {
    return win ? win->next : NULL;
}

struct window* window_get_prev(struct window* win) {
    return win ? win->prev : NULL;
}

int window_count(void) {
    int count = 0;
    struct window* win = g_window_list;
    while (win) {
        count++;
        win = win->next;
    }
    return count;
}

struct window* window_find_by_id(u32 id) {
    struct window* win = g_window_list;
    while (win) {
        if (win->id == id) return win;
        win = win->next;
    }
    return NULL;
}

struct window* window_find(int id) {
    if (id < 0) return NULL;
    return window_find_by_id((u32)id);
}

int window_get_all(struct window** out, int max_count) {
    if (!out || max_count <= 0) return 0;
    int count = 0;
    struct window* win = g_window_list;
    while (win && count < max_count) {
        out[count++] = win;
        win = win->next;
    }
    return count;
}

struct window* window_find_at(i32 x, i32 y) {
    // Walk to topmost window
    struct window* win = g_window_list;
    while (win && win->next) {
        win = win->next;
    }
    while (win) {
        if ((win->flags & WINDOW_FLAG_VISIBLE) && !win->minimized) {
            if (x >= win->x && x < win->x + (i32)win->fb_width &&
                y >= win->y && y < win->y + (i32)win->fb_height) {
                return win;
            }
        }
        win = win->prev;
    }
    return NULL;
}

void window_focus_id(int id) {
    if (id < 0) {
        if (g_focused_window) {
            window_unfocus(g_focused_window);
        }
        return;
    }
    struct window* win = window_find_by_id((u32)id);
    if (win) {
        window_focus(win);
    }
}

void window_close(struct window* win) {
    if (!win) return;
    win->flags |= WINDOW_FLAG_CLOSED;
    window_destroy(win);
}

void window_center(struct window* win) {
    if (!win) return;
    win->x = (1280 - (i32)win->fb_width) / 2;
    win->y = (720 - (i32)win->fb_height) / 2;
    if (win->x < 0) win->x = 0;
    if (win->y < 0) win->y = 0;
}

void window_toggle_maximize(struct window* win) {
    if (!win) return;
    if (!win->maximized) {
        win->saved_x = win->x;
        win->saved_y = win->y;
        win->saved_w = win->width;
        win->saved_h = win->height;
        win->maximized = 1;
        window_move_resize(win, 0, 32, 1280, 720 - 32 - 64);
    } else {
        win->maximized = 0;
        window_move_resize(win, win->saved_x, win->saved_y, win->saved_w, win->saved_h);
    }
}

void window_minimize(struct window* win) {
    if (!win) return;
    win->minimized = 1;
    window_hide(win);
}