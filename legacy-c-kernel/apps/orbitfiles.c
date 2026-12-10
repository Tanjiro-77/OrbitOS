/*
 * OrbitOS File Explorer (OrbitFiles) Implementation
 * Browser-style multi-tab file manager with sidebar, grid/list view, preview pane
 */

#include "orbitfiles.h"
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
#include "mouse.h"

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
#define COL_TEXT_PRIMARY          0xFFF4F7FB
#define COL_TEXT_SECONDARY        0xFF94A3B8
#define COL_TEXT_MUTED            0xFF6C7086
#define COL_DANGER                0xFFEF4444

// ============================================================================
// Global State
// ============================================================================

struct orbitfiles_state g_orbitfiles = {0};

static struct font* g_files_font = NULL;

// Sidebar items
static const char* g_sidebar_items[] = {
    "Home",
    "Drives",
    "Documents",
    "Wallpapers"
};
static const char* g_sidebar_paths[] = {
    "/home/arnav",
    "/",
    "/home/arnav/Documents",
    "/wallpapers"
};

// ============================================================================
// Helper Functions
// ============================================================================

static inline struct orbitfiles_tab* get_active_tab(void) {
    if (g_orbitfiles.active_tab >= 0 && g_orbitfiles.active_tab < g_orbitfiles.tab_count) {
        return &g_orbitfiles.tabs[g_orbitfiles.active_tab];
    }
    return NULL;
}

static inline int is_dir(const struct orbitfiles_entry* e) {
    return e->type == ORBITFILES_ENTRY_DIR;
}

static inline int is_wallpaper(const struct orbitfiles_entry* e) {
    return e->type == ORBITFILES_ENTRY_WALLPAPER;
}

static void orbitfiles_basename(const char* path, char* out, int max_len) {
    const char* last = path;
    const char* p = path;
    while (*p) {
        if (*p == '/') last = p + 1;
        p++;
    }
    if (last == path && *last == '/') {
        strncpy(out, "/", max_len - 1);
        out[max_len - 1] = '\0';
        return;
    }
    int len = (int)strlen(last);
    if (len >= max_len) len = max_len - 1;
    strncpy(out, last, len);
    out[len] = '\0';
}

static void orbitfiles_dirname(const char* path, char* out, int max_len) {
    const char* last = NULL;
    const char* p = path;
    while (*p) {
        if (*p == '/') last = p;
        p++;
    }
    if (!last || last == path) {
        strncpy(out, "/", max_len - 1);
        out[max_len - 1] = '\0';
        return;
    }
    int len = (int)(last - path);
    if (len >= max_len) len = max_len - 1;
    strncpy(out, path, len);
    out[len] = '\0';
}

// Convert file size to human readable (integer only, no FPU)
static void format_size(u32 size, char* out, int max_len) {
    if (size < 1024) {
        snprintf(out, max_len, "%u B", size);
    } else if (size < 1024 * 1024) {
        // Show as KB or KB.KB (e.g., 1.25 KB)
        u32 kb = size / 1024;
        u32 kb_frac = ((size % 1024) * 100) / 1024;  // Centi-KB for .xx display
        if (kb_frac >= 10) {
            snprintf(out, max_len, "%u.%u KB", kb, kb_frac / 10);
        } else {
            snprintf(out, max_len, "%u KB", kb);
        }
    } else {
        u32 mb = size / (1024 * 1024);
        snprintf(out, max_len, "%u MB", mb);
    }
}

// ============================================================================
// Tab Management
// ============================================================================

int orbitfiles_tab_add(const char* path) {
    if (g_orbitfiles.tab_count >= ORBITFILES_MAX_TABS) return -1;

    struct orbitfiles_tab* tab = &g_orbitfiles.tabs[g_orbitfiles.tab_count];
    memset(tab, 0, sizeof(struct orbitfiles_tab));

    strncpy(tab->path, path, sizeof(tab->path) - 1);
    orbitfiles_basename(path, tab->title, sizeof(tab->title));
    if (tab->title[0] == '\0') strcpy(tab->title, "Home");

    tab->view_mode = ORBITFILES_VIEW_GRID;
    tab->active = 1;
    tab->selected_index = -1;

    // Deactivate other tabs
    for (int i = 0; i < g_orbitfiles.tab_count; i++) {
        g_orbitfiles.tabs[i].active = 0;
    }

    int idx = g_orbitfiles.tab_count;
    g_orbitfiles.tab_count++;
    g_orbitfiles.active_tab = idx;

    orbitfiles_load_directory(tab, path);
    return idx;
}

void orbitfiles_tab_remove(int index) {
    if (index < 0 || index >= g_orbitfiles.tab_count) return;

    // Shift tabs left
    for (int i = index; i < g_orbitfiles.tab_count - 1; i++) {
        g_orbitfiles.tabs[i] = g_orbitfiles.tabs[i + 1];
    }
    g_orbitfiles.tab_count--;

    // Update active tab
    if (g_orbitfiles.active_tab >= g_orbitfiles.tab_count) {
        g_orbitfiles.active_tab = g_orbitfiles.tab_count - 1;
    }
    if (g_orbitfiles.active_tab >= 0) {
        g_orbitfiles.tabs[g_orbitfiles.active_tab].active = 1;
    }
}

void orbitfiles_tab_switch(int index) {
    if (index < 0 || index >= g_orbitfiles.tab_count) return;

    g_orbitfiles.tabs[g_orbitfiles.active_tab].active = 0;
    g_orbitfiles.active_tab = index;
    g_orbitfiles.tabs[index].active = 1;
}

struct orbitfiles_tab* orbitfiles_get_active_tab(void) {
    return get_active_tab();
}

void orbitfiles_tab_update_title(struct orbitfiles_tab* tab) {
    orbitfiles_basename(tab->path, tab->title, sizeof(tab->title));
    if (tab->title[0] == '\0') strcpy(tab->title, "Home");
}

// ============================================================================
// Directory Operations
// ============================================================================

void orbitfiles_load_directory(struct orbitfiles_tab* tab, const char* path) {
    if (!tab) return;

    strncpy(tab->path, path, sizeof(tab->path) - 1);
    orbitfiles_tab_update_title(tab);

    // Read directory via VFS
    struct vfs_file_info entries[ORBITFILES_MAX_ENTRIES];
    int count = vfs_list(path, entries, ORBITFILES_MAX_ENTRIES);

    tab->entry_count = 0;
    tab->selected_index = -1;

    if (count < 0) {
        serial_puts("orbitfiles: vfs_list failed\n");
        return;
    }

    for (int i = 0; i < count && tab->entry_count < ORBITFILES_MAX_ENTRIES; i++) {
        struct orbitfiles_entry* e = &tab->entries[tab->entry_count];

        strncpy(e->name, entries[i].name, sizeof(e->name) - 1);
        strncpy(e->path, entries[i].path, sizeof(e->path) - 1);
        e->size = entries[i].size;
        e->width = entries[i].width;
        e->height = entries[i].height;
        e->preview_color = entries[i].color;
        e->modified_time = 0; // Not tracked yet

        if (entries[i].type == VFS_TYPE_DIRECTORY) {
            e->type = ORBITFILES_ENTRY_DIR;
        } else if (entries[i].type == VFS_TYPE_WALLPAPER) {
            e->type = ORBITFILES_ENTRY_WALLPAPER;
        } else {
            e->type = ORBITFILES_ENTRY_FILE;
        }

        tab->entry_count++;
    }

    // Sort: directories first, then alphabetically
    for (int i = 0; i < tab->entry_count - 1; i++) {
        for (int j = i + 1; j < tab->entry_count; j++) {
            int dir_i = is_dir(&tab->entries[i]);
            int dir_j = is_dir(&tab->entries[j]);
            if (dir_i != dir_j) {
                if (!dir_i) {
                    // Swap
                    struct orbitfiles_entry tmp = tab->entries[i];
                    tab->entries[i] = tab->entries[j];
                    tab->entries[j] = tmp;
                }
            } else {
                if (strcmp(tab->entries[i].name, tab->entries[j].name) > 0) {
                    struct orbitfiles_entry tmp = tab->entries[i];
                    tab->entries[i] = tab->entries[j];
                    tab->entries[j] = tmp;
                }
            }
        }
    }

    serial_printf("orbitfiles: Loaded %d entries from %s\n", tab->entry_count, path);
}

void orbitfiles_navigate(const char* path) {
    struct orbitfiles_tab* tab = get_active_tab();
    if (!tab) return;

    // Check if path exists and is directory
    struct vfs_file_info info;
    if (vfs_stat(path, &info) == 0 && info.type == VFS_TYPE_DIRECTORY) {
        orbitfiles_load_directory(tab, path);
    }
}

void orbitfiles_navigate_up(void) {
    struct orbitfiles_tab* tab = get_active_tab();
    if (!tab) return;

    if (strcmp(tab->path, "/") == 0) return;

    char parent[256];
    orbitfiles_dirname(tab->path, parent, sizeof(parent));
    orbitfiles_navigate(parent);
}

void orbitfiles_navigate_back(void) {
    // TODO: Implement history stack
    (void)0;
}

void orbitfiles_navigate_forward(void) {
    // TODO: Implement history stack
    (void)0;
}

// ============================================================================
// Entry Operations
// ============================================================================

void orbitfiles_select_entry(int index) {
    struct orbitfiles_tab* tab = get_active_tab();
    if (!tab) return;
    if (index < -1 || index >= tab->entry_count) return;

    tab->selected_index = index;
    orbitfiles_update_preview(tab, index);
}

void orbitfiles_open_entry(int index) {
    struct orbitfiles_tab* tab = get_active_tab();
    if (!tab) return;
    if (index < 0 || index >= tab->entry_count) return;

    struct orbitfiles_entry* e = &tab->entries[index];

    if (is_dir(e)) {
        orbitfiles_navigate(e->path);
    } else if (is_wallpaper(e)) {
        // Preview wallpaper - update preview pane
        orbitfiles_update_preview(tab, index);
    } else {
        // Regular file - just preview
        orbitfiles_update_preview(tab, index);
    }
}

void orbitfiles_refresh(void) {
    struct orbitfiles_tab* tab = get_active_tab();
    if (tab) {
        orbitfiles_load_directory(tab, tab->path);
    }
}

// ============================================================================
// Preview Pane
// ============================================================================

void orbitfiles_update_preview(struct orbitfiles_tab* tab, int index) {
    if (!tab || index < 0 || index >= tab->entry_count) {
        g_orbitfiles.preview_type = 0;
        g_orbitfiles.preview_text_len = 0;
        return;
    }

    struct orbitfiles_entry* e = &tab->entries[index];

    if (is_dir(e)) {
        g_orbitfiles.preview_type = 0;
        g_orbitfiles.preview_text_len = 0;
    } else if (is_wallpaper(e)) {
        g_orbitfiles.preview_type = 2; // Wallpaper swatch
        g_orbitfiles.preview_text_len = 0;
    } else {
        // Text file - read content
        char content[4096];
        int bytes = vfs_read(e->path, content, sizeof(content) - 1);
        if (bytes > 0) {
            content[bytes] = '\0';
            strncpy(g_orbitfiles.preview_text, content, sizeof(g_orbitfiles.preview_text) - 1);
            g_orbitfiles.preview_text[sizeof(g_orbitfiles.preview_text) - 1] = '\0';
            g_orbitfiles.preview_text_len = bytes;
            g_orbitfiles.preview_type = 1; // Text preview
        } else {
            g_orbitfiles.preview_type = 0;
            g_orbitfiles.preview_text_len = 0;
        }
    }
}

void orbitfiles_toggle_preview(void) {
    g_orbitfiles.preview_collapsed = !g_orbitfiles.preview_collapsed;
    g_orbitfiles.preview_anim = g_orbitfiles.preview_collapsed ? 0 : 1000;
}

// ============================================================================
// Sidebar
// ============================================================================

void orbitfiles_sidebar_click(int item_index) {
    if (item_index < 0 || item_index >= 4) return;

    g_orbitfiles.sidebar_selected = item_index;
    orbitfiles_navigate(g_sidebar_paths[item_index]);
}

// ============================================================================
// View Mode
// ============================================================================

void orbitfiles_toggle_view_mode(void) {
    struct orbitfiles_tab* tab = get_active_tab();
    if (!tab) return;

    tab->view_mode = (tab->view_mode == ORBITFILES_VIEW_GRID) ? ORBITFILES_VIEW_LIST : ORBITFILES_VIEW_GRID;
}

// ============================================================================
// Search
// ============================================================================

void orbitfiles_update_search(const char* query) {
    if (!query) {
        g_orbitfiles.search_query[0] = '\0';
        g_orbitfiles.search_active = 0;
        return;
    }

    strncpy(g_orbitfiles.search_query, query, sizeof(g_orbitfiles.search_query) - 1);
    g_orbitfiles.search_active = (strlen(query) > 0);

    // Filter entries (simple implementation - just filter in place for display)
    struct orbitfiles_tab* tab = get_active_tab();
    if (tab && g_orbitfiles.search_active) {
        // For now just mark as active, full filtering would need a separate filtered array
    }
}

// ============================================================================
// Wallpaper Integration
// ============================================================================

int orbitfiles_set_as_wallpaper(int index) {
    struct orbitfiles_tab* tab = get_active_tab();
    if (!tab) return -1;
    if (index < 0 || index >= tab->entry_count) return -1;

    struct orbitfiles_entry* e = &tab->entries[index];
    if (!is_wallpaper(e)) return -1;

    // Find wallpaper index by name/path
    // For now, extract from path /wallpapers/<name>
    const char* name = e->name;

    // Try to match with wallpaper engine
    for (int i = 0; i < wallpaper_get_count(); i++) {
        struct wallpaper* wp = wallpaper_get(i);
        if (wp && strcmp(wp->name, name) == 0) {
            wallpaper_set(i);
            return 0;
        }
    }

    // If not found in engine, try VFS wallpaper index
    int wp_idx = -1;
    if (strncmp(e->path, "/wallpapers/", 12) == 0) {
        // Could parse index from name or use VFS
        wp_idx = vfs_wallpaper_set(atoi(name)); // Simplified
    }

    if (wp_idx >= 0) {
        wallpaper_set(wp_idx);
        return 0;
    }

    return -1;
}

// ============================================================================
// Core Functions
// ============================================================================

int orbitfiles_init(void) {
    memset(&g_orbitfiles, 0, sizeof(g_orbitfiles));

    g_files_font = font_load_builtin();
    if (!g_files_font) {
        serial_puts("orbitfiles: Font load failed\n");
        return -1;
    }

    g_orbitfiles.sidebar_width = ORBITFILES_SIDEBAR_WIDTH;
    g_orbitfiles.preview_width = ORBITFILES_PREVIEW_WIDTH;
    g_orbitfiles.preview_collapsed = 0;
    g_orbitfiles.preview_anim = 1000;

    // Create window
    g_orbitfiles.window = window_create("OrbitFiles", 280, 150, 1000, 550, 0);
    if (!g_orbitfiles.window) {
        serial_puts("orbitfiles: Window creation failed\n");
        return -1;
    }

    strncpy(g_orbitfiles.window->exec_name, "orbitfiles", sizeof(g_orbitfiles.window->exec_name) - 1);
    g_orbitfiles.window->accent_color = COL_ACCENT_EMERALD;
    g_orbitfiles.window->min_width = 700;
    g_orbitfiles.window->min_height = 400;

    // Add initial tab (Home)
    orbitfiles_tab_add("/home/arnav");

    g_orbitfiles.running = 1;
    window_center(g_orbitfiles.window);
    window_show(g_orbitfiles.window);

    shell_dock_set_running("orbitfiles", 1, (int)g_orbitfiles.window->id);

    serial_puts("OrbitFiles initialized\n");
    return 0;
}

void orbitfiles_update(u32 dt_ms) {
    (void)dt_ms;
    if (!g_orbitfiles.window || !g_orbitfiles.running) return;

    // Animation for preview pane
    if (g_orbitfiles.preview_collapsed) {
        if (g_orbitfiles.preview_anim > 0) {
            g_orbitfiles.preview_anim = (g_orbitfiles.preview_anim > 50) ? g_orbitfiles.preview_anim - 50 : 0;
        }
    } else {
        if (g_orbitfiles.preview_anim < 1000) {
            g_orbitfiles.preview_anim = (g_orbitfiles.preview_anim + 50 > 1000) ? 1000 : g_orbitfiles.preview_anim + 50;
        }
    }
}

void orbitfiles_render(struct graphics_context* ctx) {
    if (!g_orbitfiles.window || !g_orbitfiles.window->fb) return;

    graphics_init(ctx, g_orbitfiles.window->fb);

    int w = (int)g_orbitfiles.window->width;
    int h = (int)g_orbitfiles.window->height;

    // Window background (glass)
    struct rect win_bounds = { 0, 0, (u32)w, (u32)h };
    shell_draw_glass_panel(ctx, win_bounds, SHELL_WINDOW_RADIUS, COL_WINDOW_SURFACE, 230);
    graphics_draw_rounded_rect(ctx, win_bounds, SHELL_WINDOW_RADIUS, COL_BORDER);

    // Calculate layout
    int tab_bar_h = ORBITFILES_TAB_HEIGHT;
    int toolbar_h = ORBITFILES_TOOLBAR_HEIGHT;
    int status_h = ORBITFILES_STATUS_HEIGHT;
    int content_y = tab_bar_h + toolbar_h;
    int content_h = h - content_y - status_h;

    int sidebar_w = g_orbitfiles.sidebar_width;
    int preview_w = g_orbitfiles.preview_collapsed ? 0 : (int)((g_orbitfiles.preview_width * g_orbitfiles.preview_anim) / 1000);
    int center_x = sidebar_w;
    int center_w = w - sidebar_w - preview_w;

    // Draw tab bar
    struct rect tab_bar = { 0, 0, (u32)w, (u32)tab_bar_h };
    shell_draw_glass_panel(ctx, tab_bar, SHELL_WINDOW_RADIUS, COL_ELEVATED_SURFACE, 240);

    // Tabs
    int tab_x = 12;
    for (int i = 0; i < g_orbitfiles.tab_count; i++) {
        struct orbitfiles_tab* tab = &g_orbitfiles.tabs[i];
        int tab_w = font_measure_text(g_files_font, 13, tab->title) + 24;
        if (tab_w > 160) tab_w = 160;

        struct rect tab_rect = { tab_x, 4, (u32)tab_w, (u32)(tab_bar_h - 8) };
        color_t bg = tab->active ? COL_ACCENT_EMERALD : COL_ELEVATED_SURFACE;
        color_t fg = tab->active ? COL_OBSIDIAN_BG : COL_TEXT_PRIMARY;
        int radius = tab->active ? 6 : 4;

        graphics_fill_rounded_rect(ctx, tab_rect, radius, bg);
        graphics_draw_text(ctx, g_files_font, 13, tab_x + 12, 10, tab->title, fg);

        // Close button on hover (simplified)
        if (tab->active) {
            int close_x = tab_x + tab_w - 20;
            struct rect close_r = { close_x, 6, 16, 16 };
            graphics_fill_rounded_rect(ctx, close_r, 4, 0xFFEF4444);
            graphics_draw_text(ctx, g_files_font, 11, close_x + 4, 7, "x", 0xFFFFFFFF);
        }

        tab_x += tab_w + 4;
    }

    // New tab button
    struct rect new_tab_btn = { tab_x + 4, 4, 24, 24 };
    graphics_fill_rounded_rect(ctx, new_tab_btn, 6, COL_GLASS_SURFACE);
    graphics_draw_text(ctx, g_files_font, 18, tab_x + 10, 6, "+", COL_TEXT_SECONDARY);

    // Toolbar
    struct rect toolbar = { 0, tab_bar_h, (u32)w, (u32)toolbar_h };
    shell_draw_glass_panel(ctx, toolbar, 0, COL_ELEVATED_SURFACE, 220);

    // Navigation buttons
    int btn_y = tab_bar_h + 6;
    int btn_size = 32;
    int btn_x = 12;

    // Back
    struct rect back_btn = { btn_x, btn_y, (u32)btn_size, (u32)btn_size };
    graphics_fill_rounded_rect(ctx, back_btn, 6, COL_GLASS_SURFACE);
    graphics_draw_text(ctx, g_files_font, 16, btn_x + 10, btn_y + 7, "\xe2\x86\x90", COL_TEXT_PRIMARY); // Left arrow
    btn_x += btn_size + 4;

    // Forward
    struct rect fwd_btn = { btn_x, btn_y, (u32)btn_size, (u32)btn_size };
    graphics_fill_rounded_rect(ctx, fwd_btn, 6, COL_GLASS_SURFACE);
    graphics_draw_text(ctx, g_files_font, 16, btn_x + 10, btn_y + 7, "\xe2\x86\x92", COL_TEXT_PRIMARY); // Right arrow
    btn_x += btn_size + 4;

    // Up
    struct rect up_btn = { btn_x, btn_y, (u32)btn_size, (u32)btn_size };
    graphics_fill_rounded_rect(ctx, up_btn, 6, COL_GLASS_SURFACE);
    graphics_draw_text(ctx, g_files_font, 16, btn_x + 10, btn_y + 7, "\xe2\x86\x91", COL_TEXT_PRIMARY); // Up arrow
    btn_x += btn_size + 8;

    // Breadcrumb path
    struct orbitfiles_tab* tab = get_active_tab();
    if (tab) {
        char path_display[256];
        strncpy(path_display, tab->path, sizeof(path_display) - 1);
        // Replace /home/arnav with ~
        if (strncmp(path_display, "/home/arnav", 11) == 0) {
            char tmp[256];
            snprintf(tmp, sizeof(tmp), "~%s", path_display + 11);
            strcpy(path_display, tmp);
        }
        if (path_display[0] == '\0') strcpy(path_display, "/");

        graphics_draw_text(ctx, g_files_font, 13, btn_x, btn_y + 7, path_display, COL_TEXT_SECONDARY);
        btn_x += font_measure_text(g_files_font, 13, path_display) + 16;
    }

    // Search box (right side)
    int search_w = 200;
    int search_x = w - search_w - 12;
    struct rect search_box = { search_x, btn_y, (u32)search_w, (u32)btn_size };
    graphics_fill_rounded_rect(ctx, search_box, 6, COL_GLASS_SURFACE);
    graphics_draw_rounded_rect(ctx, search_box, 6, g_orbitfiles.search_active ? COL_ACCENT_EMERALD : COL_BORDER);

    graphics_draw_text(ctx, g_files_font, 13, search_x + 10, btn_y + 7,
                       g_orbitfiles.search_query[0] ? g_orbitfiles.search_query : "Search...",
                       g_orbitfiles.search_query[0] ? COL_TEXT_PRIMARY : COL_TEXT_MUTED);

    // View toggle button (left of search)
    int toggle_x = search_x - 50;
    struct rect toggle_btn = { toggle_x, btn_y, 44, (u32)btn_size };
    graphics_fill_rounded_rect(ctx, toggle_btn, 6, tab && tab->view_mode == ORBITFILES_VIEW_LIST ? COL_ACCENT_EMERALD : COL_GLASS_SURFACE);
    graphics_draw_text(ctx, g_files_font, 14, toggle_x + 12, btn_y + 7,
                       tab && tab->view_mode == ORBITFILES_VIEW_LIST ? "\xe2\x96\x88" : "\xe2\x97\x8a", // Grid/List icon
                       tab && tab->view_mode == ORBITFILES_VIEW_LIST ? COL_OBSIDIAN_BG : COL_TEXT_PRIMARY);

    // Content area
    // Sidebar
    struct rect sidebar = { 0, content_y, (u32)sidebar_w, (u32)content_h };
    shell_draw_glass_panel(ctx, sidebar, 0, COL_ELEVATED_SURFACE, 230);
    graphics_draw_rect(ctx, (struct rect){ sidebar_w, content_y, 1, (u32)content_h }, COL_BORDER);

    for (int i = 0; i < 4; i++) {
        int item_y = content_y + 16 + i * 44;
        struct rect item_rect = { 12, item_y, (u32)(sidebar_w - 24), 36 };
        color_t bg = (g_orbitfiles.sidebar_selected == i) ? COL_ACCENT_EMERALD : (g_orbitfiles.sidebar_hover_item == i ? COL_GLASS_SURFACE : 0);
        color_t fg = (g_orbitfiles.sidebar_selected == i) ? COL_OBSIDIAN_BG : COL_TEXT_PRIMARY;

        if (bg) graphics_fill_rounded_rect(ctx, item_rect, 8, bg);
        graphics_draw_text(ctx, g_files_font, 14, 24, item_y + 8, g_sidebar_items[i], fg);
    }

    // Center view
    if (center_w > 0 && tab) {
        struct rect center = { center_x, content_y, (u32)center_w, (u32)content_h };
        // Clip to center area
        graphics_set_clip(ctx, center);

        if (tab->view_mode == ORBITFILES_VIEW_GRID) {
            // Grid view
            int item_w = 120;
            int item_h = 100;
            int cols = center_w / item_w;
            if (cols < 1) cols = 1;
            int start_x = center_x + 16;
            int start_y = content_y + 16;

            for (int i = 0; i < tab->entry_count; i++) {
                int col = i % cols;
                int row = i / cols;
                int x = start_x + col * item_w;
                int y = start_y + row * item_h;

                if (y + item_h > content_y + content_h) break;

                struct orbitfiles_entry* e = &tab->entries[i];
                int selected = (tab->selected_index == i);
                color_t bg = selected ? COL_ACCENT_EMERALD : (g_orbitfiles.sidebar_hover_item == i ? COL_GLASS_SURFACE : 0);
                color_t fg = selected ? COL_OBSIDIAN_BG : COL_TEXT_PRIMARY;

                struct rect item_r = { x, y, (u32)(item_w - 8), (u32)(item_h - 8) };
                if (bg) graphics_fill_rounded_rect(ctx, item_r, 10, bg);
                graphics_draw_rounded_rect(ctx, item_r, 10, selected ? COL_ACCENT_EMERALD : COL_BORDER);

                // Icon/preview
                if (is_dir(e)) {
                    graphics_draw_text(ctx, g_files_font, 28, x + (item_w - 20) / 2, y + 10, "\xe2\x9c\x8f", fg); // Folder
                } else if (is_wallpaper(e)) {
                    // Draw mini swatch
                    struct rect swatch = { x + 10, y + 10, 50, 30 };
                    graphics_fill_rounded_rect(ctx, swatch, 6, e->preview_color);
                    graphics_draw_rounded_rect(ctx, swatch, 6, COL_BORDER);
                } else {
                    graphics_draw_text(ctx, g_files_font, 24, x + (item_w - 16) / 2, y + 10, "\xe2\x9c\x8e", fg); // File
                }

                // Name
                graphics_draw_text(ctx, g_files_font, 12, x + 8, y + 60, e->name, fg);

                // Size for files
                if (!is_dir(e)) {
                    char size_str[32];
                    format_size(e->size, size_str, sizeof(size_str));
                    graphics_draw_text(ctx, g_files_font, 11, x + 8, y + 78, size_str, COL_TEXT_MUTED);
                }
            }
        } else {
            // List view
            int row_h = 36;
            int start_y = content_y + 8;
            int visible_rows = content_h / row_h;

            for (int i = 0; i < tab->entry_count && i < visible_rows; i++) {
                struct orbitfiles_entry* e = &tab->entries[i];
                int y = start_y + i * row_h;
                int selected = (tab->selected_index == i);
                color_t bg = selected ? COL_ACCENT_EMERALD : 0;
                color_t fg = selected ? COL_OBSIDIAN_BG : COL_TEXT_PRIMARY;

                struct rect row = { center_x + 8, y, (u32)(center_w - 16), (u32)(row_h - 4) };
                if (bg) graphics_fill_rounded_rect(ctx, row, 6, bg);

                // Type icon
                const char* icon = is_dir(e) ? "\xe2\x9c\x8f" : (is_wallpaper(e) ? "\xe2\x9e\xa1" : "\xe2\x9c\x8e");
                graphics_draw_text(ctx, g_files_font, 16, center_x + 16, y + 6, icon, fg);

                // Name
                graphics_draw_text(ctx, g_files_font, 13, center_x + 44, y + 6, e->name, fg);

                // Size
                if (!is_dir(e)) {
                    char size_str[32];
                    format_size(e->size, size_str, sizeof(size_str));
                    graphics_draw_text(ctx, g_files_font, 11, center_x + center_w - 100, y + 6, size_str, COL_TEXT_MUTED);
                }
            }
        }

        graphics_clear_clip(ctx);
    }

    // Preview pane
    if (preview_w > 0) {
        int preview_x = w - preview_w;
        struct rect preview = { preview_x, content_y, (u32)preview_w, (u32)content_h };
        shell_draw_glass_panel(ctx, preview, 0, COL_ELEVATED_SURFACE, 230);
        graphics_draw_rect(ctx, (struct rect){ preview_x, content_y, 1, (u32)content_h }, COL_BORDER);

        int pad = 16;
        int px = preview_x + pad;
        int py = content_y + pad;
        int pw = preview_w - 2 * pad;

        if (g_orbitfiles.preview_type == 1 && tab && tab->selected_index >= 0) {
            // Text preview
            struct orbitfiles_entry* e = &tab->entries[tab->selected_index];
            graphics_draw_text(ctx, g_files_font, 13, px, py, e->name, COL_TEXT_SECONDARY);
            py += 24;

            // Draw text content (first few lines)
            char line[256];
            const char* src = g_orbitfiles.preview_text;
            for (int line_num = 0; line_num < 20 && *src && py < content_y + content_h - 20; line_num++) {
                int li = 0;
                while (*src && *src != '\n' && li < 255) {
                    line[li++] = *src++;
                }
                if (*src == '\n') src++;
                line[li] = '\0';
                graphics_draw_text(ctx, g_files_font, 12, px, py, line, COL_TEXT_MUTED);
                py += 16;
            }
        } else if (g_orbitfiles.preview_type == 2 && tab && tab->selected_index >= 0) {
            // Wallpaper swatch preview
            struct orbitfiles_entry* e = &tab->entries[tab->selected_index];
            graphics_draw_text(ctx, g_files_font, 13, px, py, e->name, COL_TEXT_SECONDARY);
            py += 24;

            // Large swatch
            struct rect swatch = { px, py, (u32)pw, 120 };
            graphics_fill_rounded_rect(ctx, swatch, 12, e->preview_color);
            graphics_draw_rounded_rect(ctx, swatch, 12, COL_BORDER);
            py += 140;

            // Metadata
            char info[128];
            snprintf(info, sizeof(info), "%dx%d", e->width, e->height);
            graphics_draw_text(ctx, g_files_font, 12, px, py, info, COL_TEXT_MUTED);
            py += 20;

            // Set as Wallpaper button
            struct rect set_btn = { px, py, (u32)pw, 40 };
            graphics_fill_rounded_rect(ctx, set_btn, 8, COL_ACCENT_EMERALD);
            graphics_draw_text(ctx, g_files_font, 14, px + pw / 2 - 60, py + 10, "Set as Wallpaper", COL_OBSIDIAN_BG);
        } else {
            // No selection
            graphics_draw_text(ctx, g_files_font, 14, px, py, "No preview", COL_TEXT_MUTED);
            py += 24;
            graphics_draw_text(ctx, g_files_font, 12, px, py, "Select a file to preview", COL_TEXT_MUTED);
        }
    }

    // Status bar
    struct rect status = { 0, h - status_h, (u32)w, (u32)status_h };
    shell_draw_glass_panel(ctx, status, 0, COL_ELEVATED_SURFACE, 220);
    graphics_draw_rect(ctx, (struct rect){ 0, h - status_h, (u32)w, 1 }, COL_BORDER);

    if (tab) {
        char status_text[128];
        int dirs = 0, files = 0, wallpapers = 0;
        for (int i = 0; i < tab->entry_count; i++) {
            if (is_dir(&tab->entries[i])) dirs++;
            else if (is_wallpaper(&tab->entries[i])) wallpapers++;
            else files++;
        }
        snprintf(status_text, sizeof(status_text), "%d folders, %d files", dirs, files + wallpapers);
        graphics_draw_text(ctx, g_files_font, 12, 16, h - status_h + 6, status_text, COL_TEXT_SECONDARY);
    }
}

void orbitfiles_handle_key(int keycode, int pressed, int shift, int ctrl, int alt, int super) {
    (void)shift; (void)alt; (void)super;
    if (!pressed) return;
    if (!g_orbitfiles.window) return;

    struct orbitfiles_tab* tab = get_active_tab();
    if (!tab) return;

    switch (keycode) {
        case KEY_ESC:
            if (g_orbitfiles.search_active) {
                g_orbitfiles.search_query[0] = '\0';
                g_orbitfiles.search_active = 0;
            } else if (g_orbitfiles.preview_type != 0) {
                g_orbitfiles.preview_type = 0;
            }
            break;

        case KEY_UP:
            if (tab->selected_index > 0) {
                orbitfiles_select_entry(tab->selected_index - 1);
            }
            break;

        case KEY_DOWN:
            if (tab->selected_index < tab->entry_count - 1) {
                orbitfiles_select_entry(tab->selected_index + 1);
            }
            break;

        case KEY_LEFT:
            if (tab->view_mode == ORBITFILES_VIEW_GRID && tab->selected_index >= 0) {
                int cols = (tab->entry_count > 0) ? (tab->entry_count + 3) / 4 : 4; // approximate
                if (tab->selected_index >= cols) {
                    orbitfiles_select_entry(tab->selected_index - cols);
                }
            }
            break;

        case KEY_RIGHT:
            if (tab->view_mode == ORBITFILES_VIEW_GRID && tab->selected_index >= 0) {
                int cols = (tab->entry_count > 0) ? (tab->entry_count + 3) / 4 : 4;
                if (tab->selected_index + cols < tab->entry_count) {
                    orbitfiles_select_entry(tab->selected_index + cols);
                }
            }
            break;

        case KEY_ENTER:
            if (tab->selected_index >= 0) {
                orbitfiles_open_entry(tab->selected_index);
            }
            break;

        case KEY_BACKSPACE:
            orbitfiles_navigate_up();
            break;

        case KEY_TAB:
            if (ctrl) {
                // Cycle tabs
                int next = (g_orbitfiles.active_tab + 1) % g_orbitfiles.tab_count;
                orbitfiles_tab_switch(next);
            }
            break;

        case KEY_F1:
            // New tab
            orbitfiles_tab_add("/home/arnav");
            break;

        case KEY_F2:
            // Toggle preview
            orbitfiles_toggle_preview();
            break;

        case KEY_F3:
            // Toggle view mode
            orbitfiles_toggle_view_mode();
            break;

        case KEY_W:
            if (ctrl && tab->selected_index >= 0) {
                orbitfiles_tab_remove(g_orbitfiles.active_tab);
            }
            break;
    }
}

void orbitfiles_handle_text(const char* text) {
    if (!text || !g_orbitfiles.search_active) return;

    // Simple text input for search box
    int len = (int)strlen(g_orbitfiles.search_query);
    int text_len = (int)strlen(text);

    if (len + text_len < (int)sizeof(g_orbitfiles.search_query) - 1) {
        strcat(g_orbitfiles.search_query, text);
        // TODO: Filter entries based on search
    }
}

void orbitfiles_handle_mouse(i32 x, i32 y, u8 buttons, u8 pressed) {
    if (!g_orbitfiles.window) return;

    struct orbitfiles_tab* tab = get_active_tab();
    int w = (int)g_orbitfiles.window->width;

    int tab_bar_h = ORBITFILES_TAB_HEIGHT;
    int toolbar_h = ORBITFILES_TOOLBAR_HEIGHT;
    int content_y = tab_bar_h + toolbar_h;
    int sidebar_w = g_orbitfiles.sidebar_width;
    int preview_w = g_orbitfiles.preview_collapsed ? 0 : (int)((g_orbitfiles.preview_width * g_orbitfiles.preview_anim) / 1000);
    int center_x = sidebar_w;
    int center_w = w - sidebar_w - preview_w;

    if (pressed) {
        // Tab bar clicks
        if (y < tab_bar_h) {
            int tab_x = 12;
            for (int i = 0; i < g_orbitfiles.tab_count; i++) {
                struct orbitfiles_tab* t = &g_orbitfiles.tabs[i];
                int tab_w = font_measure_text(g_files_font, 13, t->title) + 24;
                if (tab_w > 160) tab_w = 160;

                if (x >= tab_x && x < tab_x + tab_w) {
                    // Check close button
                    if (t->active && x >= tab_x + tab_w - 20 && x < tab_x + tab_w - 4) {
                        orbitfiles_tab_remove(i);
                    } else {
                        orbitfiles_tab_switch(i);
                    }
                    break;
                }
                tab_x += tab_w + 4;
            }
            // New tab button
            if (x >= tab_x + 4 && x < tab_x + 28) {
                orbitfiles_tab_add("/home/arnav");
            }
        }
        // Toolbar clicks
        else if (y < content_y) {
            int btn_size = 32;
            int btn_x = 12;

            // Back
            if (x >= btn_x && x < btn_x + btn_size) {
                orbitfiles_navigate_back();
            }
            btn_x += btn_size + 4;
            // Forward
            if (x >= btn_x && x < btn_x + btn_size) {
                orbitfiles_navigate_forward();
            }
            btn_x += btn_size + 4;
            // Up
            if (x >= btn_x && x < btn_x + btn_size) {
                orbitfiles_navigate_up();
            }
            // View toggle
            int toggle_x = w - 200 - 12 - 50;
            if (x >= toggle_x && x < toggle_x + 44) {
                orbitfiles_toggle_view_mode();
            }
            // Search box
            int search_x = w - 200 - 12;
            if (x >= search_x && x < search_x + 200) {
                g_orbitfiles.search_active = 1;
                // In a real implementation, would start text input here
            }
        }
        // Sidebar clicks
        else if (x < sidebar_w && y >= content_y) {
            for (int i = 0; i < 4; i++) {
                int item_y = content_y + 16 + i * 44;
                if (y >= item_y && y < item_y + 36) {
                    orbitfiles_sidebar_click(i);
                    break;
                }
            }
        }
        // Center view clicks
        else if (x >= center_x && x < center_x + center_w && tab) {
            if (tab->view_mode == ORBITFILES_VIEW_GRID) {
                int item_w = 120;
                int item_h = 100;
                int cols = center_w / item_w;
                if (cols < 1) cols = 1;
                int start_x = center_x + 16;
                int start_y = content_y + 16;

                for (int i = 0; i < tab->entry_count; i++) {
                    int col = i % cols;
                    int row = i / cols;
                    int ix = start_x + col * item_w;
                    int iy = start_y + row * item_h;

                    if (x >= ix && x < ix + item_w - 8 && y >= iy && y < iy + item_h - 8) {
                        if (buttons & 1) { // Left click
                            orbitfiles_select_entry(i);
                            if (tab->selected_index == i && tab->entries[i].type == ORBITFILES_ENTRY_DIR) {
                                orbitfiles_open_entry(i);
                            }
                        } else if (buttons & 2) { // Double click (simplified)
                            orbitfiles_open_entry(i);
                        }
                        break;
                    }
                }
            } else {
                // List view
                int row_h = 36;
                int start_y = content_y + 8;
                for (int i = 0; i < tab->entry_count; i++) {
                    int iy = start_y + i * row_h;
                    if (y >= iy && y < iy + row_h - 4) {
                        orbitfiles_select_entry(i);
                        if (tab->selected_index == i && tab->entries[i].type == ORBITFILES_ENTRY_DIR) {
                            orbitfiles_open_entry(i);
                        }
                        break;
                    }
                }
            }
        }
        // Preview pane clicks
        else if (x >= w - preview_w && preview_w > 0) {
            int px = w - preview_w + 16;
            int py = content_y + 16 + 140 + 20; // Position of Set as Wallpaper button
            int pw = preview_w - 32;
            if (g_orbitfiles.preview_type == 2 && tab && tab->selected_index >= 0) {
                if (x >= px && x < px + pw && y >= py && y < py + 40) {
                    orbitfiles_set_as_wallpaper(tab->selected_index);
                }
            }
        }
    } else {
        // Hover tracking
        g_orbitfiles.sidebar_hover_item = -1;
        if (x < sidebar_w && y >= content_y) {
            for (int i = 0; i < 4; i++) {
                int item_y = content_y + 16 + i * 44;
                if (y >= item_y && y < item_y + 36) {
                    g_orbitfiles.sidebar_hover_item = i;
                    break;
                }
            }
        }
    }
}

void orbitfiles_shutdown(void) {
    g_orbitfiles.running = 0;
    if (g_orbitfiles.window) {
        window_close(g_orbitfiles.window);
        g_orbitfiles.window = NULL;
    }
    shell_dock_set_running("orbitfiles", 0, -1);
    serial_puts("OrbitFiles shutdown\n");
}