/*
 * OrbitOS File Explorer (OrbitFiles) Application
 * Browser-style multi-tab file manager with sidebar, grid/list view, preview pane
 */

#ifndef ORBITFILES_H
#define ORBITFILES_H

#include <stdint.h>
#include "kernel.h"
#include "graphics.h"
#include "window.h"
#include "vfs.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Configuration
// ============================================================================

#define ORBITFILES_MAX_TABS           8
#define ORBITFILES_MAX_ENTRIES        512
#define ORBITFILES_SIDEBAR_WIDTH      190
#define ORBITFILES_PREVIEW_WIDTH      240
#define ORBITFILES_TOOLBAR_HEIGHT     44
#define ORBITFILES_TAB_HEIGHT         32
#define ORBITFILES_STATUS_HEIGHT      28

// View modes
#define ORBITFILES_VIEW_GRID          0
#define ORBITFILES_VIEW_LIST          1

// Entry types
#define ORBITFILES_ENTRY_DIR          0
#define ORBITFILES_ENTRY_FILE         1
#define ORBITFILES_ENTRY_WALLPAPER    2

// ============================================================================
// Data Structures
// ============================================================================

struct orbitfiles_entry {
    char name[128];
    char path[256];
    u32 type;           // ORBITFILES_ENTRY_DIR, FILE, WALLPAPER
    u32 size;           // File size in bytes
    i32 width;          // Image width (for wallpapers)
    i32 height;         // Image height (for wallpapers)
    color_t preview_color; // For wallpapers
    u64 modified_time;  // Modification time (ticks)
};

struct orbitfiles_tab {
    char path[256];                 // Current directory path
    char title[64];                 // Tab title (basename of path)
    struct orbitfiles_entry entries[ORBITFILES_MAX_ENTRIES];
    int entry_count;
    int selected_index;             // Currently selected entry
    int view_mode;                  // Grid or List
    int scroll_offset;              // For list view scrolling
    int active;                     // 1 if tab is active
};

struct orbitfiles_state {
    struct window* window;
    struct font* font;

    // Tabs
    struct orbitfiles_tab tabs[ORBITFILES_MAX_TABS];
    int tab_count;
    int active_tab;

    // App lifecycle
    int running;                    // 1 if app is running

    // UI state
    int sidebar_width;
    int preview_width;
    int preview_collapsed;
    int toolbar_hover;              // Hover state for toolbar buttons
    int sidebar_hover_item;         // Hovered sidebar item
    int sidebar_selected;           // Selected sidebar item (0=Home, 1=Drives, 2=Documents, 3=Wallpapers)

    // Preview pane
    int preview_type;               // 0=none, 1=text, 2=wallpaper, 3=image
    char preview_text[4096];        // Text preview buffer
    int preview_text_len;

    // Interaction
    int dragging_tab;               // Tab being dragged (-1 = none)
    int drag_offset_x;

    // Search filter
    char search_query[128];
    int search_active;

    // Animation
    u32 preview_anim;               // 0-1000 for preview expand/collapse
};

// Global state
extern struct orbitfiles_state g_orbitfiles;

// ============================================================================
// Core Functions
// ============================================================================

// Initialize OrbitFiles application
int orbitfiles_init(void);

// Main update loop
void orbitfiles_update(u32 dt_ms);

// Render to window framebuffer
void orbitfiles_render(struct graphics_context* ctx);

// Handle keyboard input
void orbitfiles_handle_key(int keycode, int pressed, int shift, int ctrl, int alt, int super);

// Handle text input (for search box)
void orbitfiles_handle_text(const char* text);

// Handle mouse input
void orbitfiles_handle_mouse(i32 x, i32 y, u8 buttons, u8 pressed);

// Shutdown
void orbitfiles_shutdown(void);

// ============================================================================
// Tab Management
// ============================================================================

// Add a new tab at path
int orbitfiles_tab_add(const char* path);

// Remove tab at index
void orbitfiles_tab_remove(int index);

// Switch to tab
void orbitfiles_tab_switch(int index);

// Get active tab
struct orbitfiles_tab* orbitfiles_get_active_tab(void);

// Update tab title from path
void orbitfiles_tab_update_title(struct orbitfiles_tab* tab);

// ============================================================================
// Directory Operations
// ============================================================================

// Load directory entries for a tab
void orbitfiles_load_directory(struct orbitfiles_tab* tab, const char* path);

// Navigate to path
void orbitfiles_navigate(const char* path);

// Go up one directory
void orbitfiles_navigate_up(void);

// Go back/forward in history (if implemented)
void orbitfiles_navigate_back(void);
void orbitfiles_navigate_forward(void);

// ============================================================================
// Entry Operations
// ============================================================================

// Select entry
void orbitfiles_select_entry(int index);

// Open entry (directory -> navigate, file -> preview, wallpaper -> set)
void orbitfiles_open_entry(int index);

// Refresh current directory
void orbitfiles_refresh(void);

// ============================================================================
// Preview Pane
// ============================================================================

// Update preview for selected entry
void orbitfiles_update_preview(struct orbitfiles_tab* tab, int index);

// Toggle preview pane
void orbitfiles_toggle_preview(void);

// ============================================================================
// Sidebar
// ============================================================================

// Handle sidebar click
void orbitfiles_sidebar_click(int item_index);

// ============================================================================
// View Mode
// ============================================================================

// Toggle grid/list view
void orbitfiles_toggle_view_mode(void);

// ============================================================================
// Search
// ============================================================================

// Update search query
void orbitfiles_update_search(const char* query);

// ============================================================================
// Wallpaper Integration
// ============================================================================

// Set selected entry as wallpaper (if it's a wallpaper type)
int orbitfiles_set_as_wallpaper(int index);

#ifdef __cplusplus
}
#endif

#endif // ORBITFILES_H