/*
 * OrbitOS Widget Toolkit
 * Reusable UI components for Installer, OOBE, and Applications
 */

#ifndef WIDGETS_H
#define WIDGETS_H

#include <stdint.h>
#include "kernel.h"
#include "graphics.h"
#include "keyboard.h"
#include "mouse.h"

#ifdef __cplusplus
extern "C" {
#endif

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
#define COL_DANGER_HOVER          0xFFF87171
#define COL_SUCCESS               0xFF10B981
#define COL_WARNING               0xFFF59E0B

// ============================================================================
// Layout Metrics
// ============================================================================

#define WIDGET_CORNER_RADIUS      12
#define WIDGET_BUTTON_HEIGHT      44
#define WIDGET_BUTTON_H_PADDING   24
#define WIDGET_INPUT_HEIGHT       44
#define WIDGET_INPUT_H_PADDING    16
#define WIDGET_DROPDOWN_HEIGHT    44
#define WIDGET_CARD_PADDING       24
#define WIDGET_SPACING_SM         8
#define WIDGET_SPACING_MD         16
#define WIDGET_SPACING_LG         24
#define WIDGET_SPACING_XL         32

// Screen dimensions
#define SCREEN_WIDTH              1280
#define SCREEN_HEIGHT             720

// ============================================================================
// Widget Types & State
// ============================================================================

typedef enum {
    WIDGET_NONE = 0,
    WIDGET_BUTTON,
    WIDGET_TEXT_INPUT,
    WIDGET_DROPDOWN,
    WIDGET_CARD,
    WIZARD_CARD,
    WIDGET_PROGRESS_RING,
    WIDGET_CAPACITY_BAR,
    WIDGET_CHECKLIST_ITEM,
    WIDGET_LABEL,
    WIDGET_DIVIDER,
} widget_type_t;

typedef enum {
    WIDGET_STATE_IDLE = 0,
    WIDGET_STATE_HOVER,
    WIDGET_STATE_PRESSED,
    WIDGET_STATE_FOCUSED,
    WIDGET_STATE_DISABLED,
} widget_state_t;

// ============================================================================
// Base Widget Structure
// ============================================================================

struct widget {
    widget_type_t type;
    i32 x, y;
    u32 w, h;
    widget_state_t state;
    int visible;
    int enabled;
    int focused;
    void* data;  // Type-specific data
    struct widget* parent;
    struct widget* next;  // For sibling list
    struct widget* children;  // For child widgets
};

// ============================================================================
// Button
// ============================================================================

typedef enum {
    BUTTON_PRIMARY = 0,    // Emerald fill
    BUTTON_SECONDARY,      // Glass surface, border
    BUTTON_GHOST,          // Text only
    BUTTON_DANGER,         // Red fill
} button_style_t;

struct button_data {
    char text[64];
    button_style_t style;
    void (*on_click)(struct widget* btn);
    int is_default;  // Enter key triggers this
};

// ============================================================================
// Text Input
// ============================================================================

struct text_input_data {
    char* buffer;
    u32 buffer_size;
    u32 cursor_pos;
    u32 selection_start;  // For future selection support
    char placeholder[64];
    int is_password;
    int multiline;
    void (*on_change)(struct widget* input, const char* text);
    void (*on_enter)(struct widget* input);
};

// ============================================================================
// Dropdown / Select
// ============================================================================

#define DROPDOWN_MAX_ITEMS  32
#define DROPDOWN_MAX_VISIBLE 8

struct dropdown_item {
    char label[64];
    void* value;
};

struct dropdown_data {
    struct dropdown_item items[DROPDOWN_MAX_ITEMS];
    int item_count;
    int selected_index;
    int expanded;
    int hover_index;
    void (*on_select)(struct widget* dd, int index, void* value);
};

// ============================================================================
// Card (Drive Card for Installer)
// ============================================================================

struct card_data {
    char title[64];
    char subtitle[128];
    char detail[128];
    color_t accent_color;
    int selected;
    int tag;
    void (*on_click)(struct widget* card);
};

// ============================================================================
// Wizard Card (Full-screen centered card for Installer/OOBE steps)
// ============================================================================

#define WIZARD_MAX_WIDGETS  16

struct wizard_card_data {
    char title[128];
    char subtitle[256];
    struct widget* widgets[WIZARD_MAX_WIDGETS];
    int widget_count;
    struct widget* primary_action;
    struct widget* secondary_action;
    int step_number;
    int total_steps;
    // Animation state
    u32 step_transition_anim;     // 0-1000 for step transitions
    int animating_step_change;
};

// ============================================================================
// Progress Ring (Large centered circular progress)
// ============================================================================

struct progress_ring_data {
    u32 progress;  // 0 to 1000 (permille)
    u32 radius;
    u32 thickness;
    color_t color;
    char percentage_text[16];
    char label[64];
};

// ============================================================================
// Capacity Bar (Segmented horizontal bar for drive visualization)
// ============================================================================

#define CAPACITY_MAX_SEGMENTS  20

struct capacity_segment {
    u32 fraction;   // 0 to 1000 (permille)
    color_t color;
    char label[32];
};

struct capacity_bar_data {
    struct capacity_segment segments[CAPACITY_MAX_SEGMENTS];
    int segment_count;
    u32 height;
    char label[64];  // e.g., "465 GB / 512 GB"
};

// ============================================================================
// Checklist Item (for Installation Progress step)
// ============================================================================

typedef enum {
    CHECKLIST_PENDING = 0,
    CHECKLIST_IN_PROGRESS,
    CHECKLIST_COMPLETE,
    CHECKLIST_FAILED,
} checklist_status_t;

struct checklist_item_data {
    char label[128];
    checklist_status_t status;
    int step_number;  // 1-based
};

// ============================================================================
// Label
// ============================================================================

typedef enum {
    LABEL_HEADING = 0,  // Large heading
    LABEL_BODY,         // Body text
    LABEL_CAPTION,      // Small caption
    LABEL_MUTED,        // Muted secondary text
} label_style_t;

struct label_data {
    char text[256];
    label_style_t style;
    int centered;
};

// ============================================================================
// Divider
// ============================================================================

struct divider_data {
    int vertical;
    char label[64];  // Optional label in middle
};

// ============================================================================
// Core Widget Functions
// ============================================================================

// Base
struct widget* widget_create(widget_type_t type, i32 x, i32 y, u32 w, u32 h);
void widget_destroy(struct widget* w);
void widget_set_visible(struct widget* w, int visible);
void widget_set_enabled(struct widget* w, int enabled);
void widget_set_focus(struct widget* w, int focus);
int widget_hit_test(struct widget* w, i32 x, i32 y);

// Layout (simple vertical stack for wizard card)
void widget_layout_vertical(struct widget* parent, i32 start_y, u32 spacing);

// Input handling (returns 1 if event consumed)
int widget_handle_key(struct widget* w, struct key_event* ev);
int widget_handle_mouse(struct widget* w, i32 mx, i32 my, u8 buttons, u8 pressed);
void widget_update_hover(struct widget* w, i32 mx, i32 my);

// Drawing
void widget_draw(struct widget* w, struct graphics_context* ctx, struct font* font);

// ============================================================================
// Factory Functions
// ============================================================================

// Button
struct widget* button_create(i32 x, i32 y, u32 w, const char* text, button_style_t style, void (*on_click)(struct widget*));
struct widget* button_create_sized(i32 x, i32 y, u32 w, u32 h, const char* text, button_style_t style, void (*on_click)(struct widget*));

// Text Input
struct widget* text_input_create(i32 x, i32 y, u32 w, char* buffer, u32 buffer_size, const char* placeholder);
struct widget* text_input_create_password(i32 x, i32 y, u32 w, char* buffer, u32 buffer_size, const char* placeholder);

// Dropdown
struct widget* dropdown_create(i32 x, i32 y, u32 w, u32 h);
int dropdown_add_item(struct widget* dd, const char* label, void* value);
void dropdown_set_selected(struct widget* dd, int index);

// Card
struct widget* card_create(i32 x, i32 y, u32 w, u32 h, const char* title, const char* subtitle, const char* detail, color_t accent);
void card_set_selected(struct widget* card, int selected);

// Wizard Card (full-screen centered container)
struct widget* wizard_card_create(int step_number, int total_steps, const char* title, const char* subtitle);
void wizard_card_add_widget(struct widget* wizard, struct widget* child);
void wizard_card_set_actions(struct widget* wizard, struct widget* primary, struct widget* secondary);

// Progress Ring
struct widget* progress_ring_create(i32 cx, i32 cy, u32 radius, u32 thickness, color_t color);
void progress_ring_set_progress(struct widget* ring, u32 progress_permille);
void progress_ring_set_label(struct widget* ring, const char* label);

// Capacity Bar
struct widget* capacity_bar_create(i32 x, i32 y, u32 w, u32 h);
void capacity_bar_add_segment(struct widget* bar, u32 fraction_permille, color_t color, const char* label);
void capacity_bar_set_label(struct widget* bar, const char* label);

// Checklist Item
struct widget* checklist_item_create(i32 x, i32 y, u32 w, int step_number, const char* label);
void checklist_item_set_status(struct widget* item, checklist_status_t status);

// Label
struct widget* label_create(i32 x, i32 y, const char* text, label_style_t style);
struct widget* label_create_centered(i32 center_x, i32 y, const char* text, label_style_t style);

// Divider
struct widget* divider_create(i32 x, i32 y, u32 w, const char* label);

// ============================================================================
// Wizard Card Helpers (High-level API for Installer/OOBE steps)
// ============================================================================

// Creates a complete wizard card with standard layout
struct widget* wizard_step_create(int step, int total, const char* title, const char* subtitle);

// Standard button creators for wizard
struct widget* wizard_button_primary(const char* text, void (*on_click)(struct widget*));
struct widget* wizard_button_secondary(const char* text, void (*on_click)(struct widget*));
struct widget* wizard_button_danger(const char* text, void (*on_click)(struct widget*));

// Standard input creators for wizard
struct widget* wizard_text_input(char* buffer, u32 size, const char* placeholder);
struct widget* wizard_password_input(char* buffer, u32 size, const char* placeholder);
struct widget* wizard_dropdown(void);

// Layout helpers
void wizard_layout_widgets(struct widget* wizard, i32 start_y);

#ifdef __cplusplus
}
#endif

#endif // WIDGETS_H