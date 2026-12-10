/*
 * OrbitOS Widget Toolkit Implementation
 * Reusable UI components for Installer, OOBE, and Applications
 */

#include "widgets.h"
#include "shell.h"
#include "graphics.h"
#include "font.h"
#include "keyboard.h"
#include "mouse.h"
#include "heap.h"
#include "string.h"
#include "serial.h"
#include "timer.h"

// ============================================================================
// Helper Functions
// ============================================================================

static inline int rect_contains(i32 x, i32 y, i32 rx, i32 ry, u32 rw, u32 rh) {
    return x >= rx && x < rx + (i32)rw && y >= ry && y < ry + (i32)rh;
}

static u32 font_get_height(struct font* font, u32 size_px) {
    struct font_metrics m = font_get_metrics(font, size_px);
    return m.line_height;
}

// ============================================================================
// Base Widget Functions
// ============================================================================

struct widget* widget_create(widget_type_t type, i32 x, i32 y, u32 width, u32 height) {
    struct widget* w = (struct widget*)kmalloc(sizeof(struct widget));
    if (!w) return NULL;

    memset(w, 0, sizeof(struct widget));
    w->type = type;
    w->x = x;
    w->y = y;
    w->w = width;
    w->h = height;
    w->state = WIDGET_STATE_IDLE;
    w->visible = 1;
    w->enabled = 1;
    w->focused = 0;
    w->data = NULL;
    w->parent = NULL;
    w->next = NULL;
    w->children = NULL;

    // Allocate type-specific data
    u64 data_size = 0;
    switch (type) {
        case WIDGET_BUTTON:         data_size = sizeof(struct button_data); break;
        case WIDGET_TEXT_INPUT:     data_size = sizeof(struct text_input_data); break;
        case WIDGET_DROPDOWN:       data_size = sizeof(struct dropdown_data); break;
        case WIDGET_CARD:           data_size = sizeof(struct card_data); break;
        case WIZARD_CARD:           data_size = sizeof(struct wizard_card_data); break;
        case WIDGET_PROGRESS_RING:  data_size = sizeof(struct progress_ring_data); break;
        case WIDGET_CAPACITY_BAR:   data_size = sizeof(struct capacity_bar_data); break;
        case WIDGET_CHECKLIST_ITEM: data_size = sizeof(struct checklist_item_data); break;
        case WIDGET_LABEL:          data_size = sizeof(struct label_data); break;
        case WIDGET_DIVIDER:        data_size = sizeof(struct divider_data); break;
        default: break;
    }

    if (data_size > 0) {
        w->data = kmalloc(data_size);
        if (w->data) {
            memset(w->data, 0, data_size);
        }
    }

    return w;
}

void widget_destroy(struct widget* w) {
    if (!w) return;

    // Destroy children
    struct widget* child = w->children;
    while (child) {
        struct widget* next = child->next;
        widget_destroy(child);
        child = next;
    }

    // Free type-specific data
    if (w->data) {
        kfree(w->data);
    }

    kfree(w);
}

void widget_set_visible(struct widget* w, int visible) {
    if (w) w->visible = visible;
}

void widget_set_enabled(struct widget* w, int enabled) {
    if (w) {
        w->enabled = enabled;
        w->state = enabled ? WIDGET_STATE_IDLE : WIDGET_STATE_DISABLED;
    }
}

void widget_set_focus(struct widget* w, int focus) {
    if (w) {
        w->focused = focus;
        if (focus && w->enabled) w->state = WIDGET_STATE_FOCUSED;
        else if (!focus) w->state = w->enabled ? WIDGET_STATE_IDLE : WIDGET_STATE_DISABLED;
    }
}

int widget_hit_test(struct widget* w, i32 x, i32 y) {
    if (!w || !w->visible) return 0;
    return rect_contains(x, y, w->x, w->y, w->w, w->h);
}

void widget_layout_vertical(struct widget* parent, i32 start_y, u32 spacing) {
    if (!parent) return;

    i32 y = start_y;
    struct widget* child = parent->children;
    while (child) {
        if (child->visible) {
            child->x = parent->x + WIDGET_SPACING_LG;
            child->y = y;
            child->w = parent->w - 2 * WIDGET_SPACING_LG;
            y += child->h + spacing;
        }
        child = child->next;
    }
}

// ============================================================================
// Input Handling
// ============================================================================

int widget_handle_key(struct widget* w, struct key_event* ev) {
    if (!w || !w->visible || !w->enabled) return 0;

    // Handle children first
    struct widget* child = w->children;
    while (child) {
        if (widget_handle_key(child, ev)) return 1;
        child = child->next;
    }

    // Type-specific handling
    switch (w->type) {
        case WIDGET_BUTTON: {
            struct button_data* data = (struct button_data*)w->data;
            if (ev->pressed && ev->ascii == '\r' && data->is_default) {
                if (data->on_click) data->on_click(w);
                return 1;
            }
            break;
        }
        case WIDGET_TEXT_INPUT: {
            struct text_input_data* data = (struct text_input_data*)w->data;
            if (ev->pressed) {
                if (ev->ascii >= 32 && ev->ascii <= 126) {
                    if (data->cursor_pos < data->buffer_size - 1) {
                        // Shift right to make room
                        for (int i = data->buffer_size - 2; i >= (int)data->cursor_pos; i--) {
                            data->buffer[i + 1] = data->buffer[i];
                        }
                        data->buffer[data->cursor_pos] = ev->ascii;
                        data->cursor_pos++;
                        data->buffer[data->cursor_pos] = '\0';
                        if (data->on_change) data->on_change(w, data->buffer);
                    }
                } else if (ev->scancode == KEY_BACKSPACE) {
                    if (data->cursor_pos > 0) {
                        data->cursor_pos--;
                        for (u32 i = data->cursor_pos; i < data->buffer_size - 1; i++) {
                            data->buffer[i] = data->buffer[i + 1];
                        }
                        if (data->on_change) data->on_change(w, data->buffer);
                    }
                } else if (ev->scancode == KEY_ENTER) {
                    if (data->on_enter) data->on_enter(w);
                    return 1;
                } else if (ev->scancode == KEY_LEFT) {
                    if (data->cursor_pos > 0) data->cursor_pos--;
                } else if (ev->scancode == KEY_RIGHT) {
                    if (data->cursor_pos < strlen(data->buffer)) data->cursor_pos++;
                }
            }
            break;
        }
        case WIDGET_DROPDOWN: {
            struct dropdown_data* data = (struct dropdown_data*)w->data;
            if (ev->pressed) {
                if (ev->scancode == KEY_ENTER || ev->scancode == KEY_SPACE) {
                    data->expanded = !data->expanded;
                    return 1;
                } else if (data->expanded) {
                    if (ev->scancode == KEY_UP) {
                        if (data->hover_index > 0) data->hover_index--;
                        else data->hover_index = data->item_count - 1;
                        return 1;
                    } else if (ev->scancode == KEY_DOWN) {
                        data->hover_index = (data->hover_index + 1) % data->item_count;
                        return 1;
                    } else if (ev->scancode == KEY_ENTER) {
                        if (data->hover_index >= 0 && data->hover_index < data->item_count) {
                            data->selected_index = data->hover_index;
                            data->expanded = 0;
                            if (data->on_select) data->on_select(w, data->hover_index, data->items[data->hover_index].value);
                        }
                        return 1;
                    } else if (ev->scancode == KEY_ESC) {
                        data->expanded = 0;
                        return 1;
                    }
                }
            }
            break;
        }
        default:
            break;
    }

    return 0;
}

int widget_handle_mouse(struct widget* w, i32 mx, i32 my, u8 buttons, u8 pressed) {
    if (!w || !w->visible || !w->enabled) return 0;

    int hit = widget_hit_test(w, mx, my);

    // Update hover state
    if (hit) {
        if (pressed && (buttons & MOUSE_BTN_LEFT)) {
            w->state = WIDGET_STATE_PRESSED;
        } else {
            w->state = WIDGET_STATE_HOVER;
        }
    } else {
        w->state = w->focused ? WIDGET_STATE_FOCUSED : WIDGET_STATE_IDLE;
    }

    // Handle children first (top to bottom)
    // We need to iterate children in reverse for proper z-order
    struct widget* children[32];
    int child_count = 0;
    struct widget* child = w->children;
    while (child && child_count < 32) {
        children[child_count++] = child;
        child = child->next;
    }
    for (int i = child_count - 1; i >= 0; i--) {
        if (widget_handle_mouse(children[i], mx, my, buttons, pressed)) return 1;
    }

    // Type-specific handling
    switch (w->type) {
        case WIDGET_BUTTON: {
            struct button_data* data = (struct button_data*)w->data;
            if (hit && !pressed && (buttons & MOUSE_BTN_LEFT) == 0 && w->state == WIDGET_STATE_PRESSED) {
                if (data->on_click) data->on_click(w);
                return 1;
            }
            break;
        }
        case WIDGET_TEXT_INPUT: {
            if (hit && pressed && (buttons & MOUSE_BTN_LEFT)) {
                widget_set_focus(w, 1);
                return 1;
            } else if (pressed && (buttons & MOUSE_BTN_LEFT) && !hit) {
                widget_set_focus(w, 0);
            }
            break;
        }
        case WIDGET_DROPDOWN: {
            struct dropdown_data* data = (struct dropdown_data*)w->data;
            if (hit && pressed && (buttons & MOUSE_BTN_LEFT)) {
                data->expanded = !data->expanded;
                return 1;
            }
            if (data->expanded) {
                // Check dropdown items
                i32 item_y = w->y + w->h;
                for (int i = 0; i < data->item_count && i < DROPDOWN_MAX_VISIBLE; i++) {
                    if (rect_contains(mx, my, w->x, item_y, w->w, WIDGET_DROPDOWN_HEIGHT)) {
                        data->hover_index = i;
                        if (pressed && (buttons & MOUSE_BTN_LEFT)) {
                            data->selected_index = i;
                            data->expanded = 0;
                            if (data->on_select) data->on_select(w, i, data->items[i].value);
                        }
                        return 1;
                    }
                    item_y += WIDGET_DROPDOWN_HEIGHT;
                }
            }
            break;
        }
        case WIDGET_CARD: {
            struct card_data* data = (struct card_data*)w->data;
            if (hit && pressed && (buttons & MOUSE_BTN_LEFT)) {
                data->selected = !data->selected;
                if (data->on_click) data->on_click(w);
                return 1;
            }
            break;
        }
        default:
            break;
    }

    return 0;
}

void widget_update_hover(struct widget* w, i32 mx, i32 my) {
    if (!w || !w->visible || !w->enabled) return;

    int hit = widget_hit_test(w, mx, my);

    if (hit && w->state != WIDGET_STATE_PRESSED && w->state != WIDGET_STATE_FOCUSED) {
        w->state = WIDGET_STATE_HOVER;
    } else if (!hit && w->state != WIDGET_STATE_FOCUSED) {
        w->state = WIDGET_STATE_IDLE;
    }

    // Update children
    struct widget* child = w->children;
    while (child) {
        widget_update_hover(child, mx, my);
        child = child->next;
    }
}

// ============================================================================
// Drawing Helpers
// ============================================================================

static void draw_button(struct widget* w, struct graphics_context* ctx, struct font* font) {
    struct button_data* data = (struct button_data*)w->data;
    if (!data) return;

    color_t bg = 0, border = 0, text = COL_TEXT_PRIMARY;
    int border_width = 0;

    switch (data->style) {
        case BUTTON_PRIMARY:
            if (w->state == WIDGET_STATE_PRESSED) bg = COL_ACCENT_PRESSED;
            else if (w->state == WIDGET_STATE_HOVER) bg = COL_ACCENT_HOVER;
            else bg = COL_ACCENT_EMERALD;
            text = COL_TEXT_PRIMARY;
            break;
        case BUTTON_SECONDARY:
            if (w->state == WIDGET_STATE_PRESSED) bg = COL_ELEVATED_SURFACE;
            else if (w->state == WIDGET_STATE_HOVER) bg = COL_WINDOW_SURFACE;
            else bg = COL_GLASS_SURFACE;
            border = COL_BORDER;
            border_width = 1;
            text = COL_TEXT_PRIMARY;
            break;
        case BUTTON_GHOST:
            bg = 0;
            if (w->state == WIDGET_STATE_HOVER) bg = COL_ELEVATED_SURFACE;
            else if (w->state == WIDGET_STATE_PRESSED) bg = COL_WINDOW_SURFACE;
            text = COL_TEXT_PRIMARY;
            break;
        case BUTTON_DANGER:
            if (w->state == WIDGET_STATE_PRESSED) bg = COL_DANGER;
            else if (w->state == WIDGET_STATE_HOVER) bg = COL_DANGER_HOVER;
            else bg = COL_DANGER;
            text = COL_TEXT_PRIMARY;
            break;
    }

    struct rect r = {w->x, w->y, w->w, w->h};
    if (bg != 0) {
        graphics_fill_rounded_rect(ctx, r, WIDGET_CORNER_RADIUS, bg);
    }
    if (border_width > 0) {
        graphics_draw_rounded_rect(ctx, r, WIDGET_CORNER_RADIUS, border);
    }

    // Draw text centered
    u32 font_size = 16;
    u32 text_w = font_measure_text(font, font_size, data->text);
    i32 tx = w->x + ((i32)w->w - (i32)text_w) / 2;
    i32 ty = w->y + ((i32)w->h - (i32)font_get_height(font, font_size)) / 2;
    graphics_draw_text(ctx, font, font_size, tx, ty, data->text, text);
}

static void draw_text_input(struct widget* w, struct graphics_context* ctx, struct font* font) {
    struct text_input_data* data = (struct text_input_data*)w->data;
    if (!data) return;

    color_t bg = w->focused ? COL_WINDOW_SURFACE : COL_GLASS_SURFACE;
    color_t border = w->focused ? COL_ACCENT_EMERALD : COL_BORDER;
    color_t text_color = COL_TEXT_PRIMARY;
    color_t placeholder_color = COL_TEXT_MUTED;

    struct rect r = {w->x, w->y, w->w, w->h};
    graphics_fill_rounded_rect(ctx, r, WIDGET_CORNER_RADIUS, bg);
    graphics_draw_rounded_rect(ctx, r, WIDGET_CORNER_RADIUS, border);

    u32 font_size = 16;
    i32 tx = w->x + WIDGET_INPUT_H_PADDING;
    i32 ty = w->y + ((i32)w->h - (i32)font_get_height(font, font_size)) / 2;

    if (strlen(data->buffer) > 0) {
        char* display = data->buffer;
        if (data->is_password) {
            // Show masked characters
            static char bullets[128];
            int len = (int)strlen(data->buffer);
            if (len > 127) len = 127;
            for (int i = 0; i < len; i++) bullets[i] = '*';
            bullets[len] = '\0';
            display = bullets;
        }
        graphics_draw_text(ctx, font, font_size, tx, ty, display, text_color);
    } else if (data->placeholder[0]) {
        graphics_draw_text(ctx, font, font_size, tx, ty, data->placeholder, placeholder_color);
    }

    // Draw cursor if focused
    if (w->focused) {
        u32 cursor_x = font_measure_text(font, font_size, data->buffer);
        if (data->is_password) {
            static char bullets[128];
            int len = (int)strlen(data->buffer);
            if (len > 127) len = 127;
            for (int i = 0; i < len; i++) bullets[i] = '*';
            bullets[len] = '\0';
            cursor_x = font_measure_text(font, font_size, bullets);
        }
        i32 cx = w->x + WIDGET_INPUT_H_PADDING + (i32)cursor_x;
        i32 cy = w->y + 8;
        graphics_fill_rect(ctx, (struct rect){cx, cy, 2, w->h - 16}, COL_ACCENT_EMERALD);
    }
}

static void draw_dropdown(struct widget* w, struct graphics_context* ctx, struct font* font) {
    struct dropdown_data* data = (struct dropdown_data*)w->data;
    if (!data) return;

    color_t bg = w->focused ? COL_WINDOW_SURFACE : COL_GLASS_SURFACE;
    color_t border = w->focused || data->expanded ? COL_ACCENT_EMERALD : COL_BORDER;

    struct rect r = {w->x, w->y, w->w, w->h};
    graphics_fill_rounded_rect(ctx, r, WIDGET_CORNER_RADIUS, bg);
    graphics_draw_rounded_rect(ctx, r, WIDGET_CORNER_RADIUS, border);

    // Draw selected item or placeholder
    u32 font_size = 16;
    i32 tx = w->x + WIDGET_INPUT_H_PADDING;
    i32 ty = w->y + ((i32)w->h - (i32)font_get_height(font, font_size)) / 2;

    if (data->selected_index >= 0 && data->selected_index < data->item_count) {
        graphics_draw_text(ctx, font, font_size, tx, ty, data->items[data->selected_index].label, COL_TEXT_PRIMARY);
    } else {
        graphics_draw_text(ctx, font, font_size, tx, ty, "Select...", COL_TEXT_MUTED);
    }

    // Draw dropdown arrow
    i32 arrow_x = w->x + (i32)w->w - 30;
    i32 arrow_y = w->y + (i32)w->h / 2;
    color_t arrow_color = data->expanded ? COL_ACCENT_EMERALD : COL_TEXT_SECONDARY;
    // Simple triangle
    for (int i = 0; i < 5; i++) {
        graphics_fill_rect(ctx, (struct rect){arrow_x - i, arrow_y - 2 + i, (u32)(2 * i + 1), 1}, arrow_color);
    }

    // Draw expanded list
    if (data->expanded) {
        i32 item_y = w->y + (i32)w->h;
        int visible_count = data->item_count < DROPDOWN_MAX_VISIBLE ? data->item_count : DROPDOWN_MAX_VISIBLE;

        // Background for dropdown list
        struct rect list_bg = {w->x, item_y, w->w, (u32)(visible_count * WIDGET_DROPDOWN_HEIGHT)};
        graphics_fill_rounded_rect(ctx, list_bg, WIDGET_CORNER_RADIUS, COL_WINDOW_SURFACE);
        graphics_draw_rounded_rect(ctx, list_bg, WIDGET_CORNER_RADIUS, COL_BORDER);

        for (int i = 0; i < visible_count; i++) {
            struct rect item_rect = {w->x, item_y, w->w, WIDGET_DROPDOWN_HEIGHT};
            if (i == data->hover_index) {
                graphics_fill_rounded_rect(ctx, item_rect, 0, COL_ELEVATED_SURFACE);
            }
            graphics_draw_text(ctx, font, font_size, tx, item_y + ((i32)WIDGET_DROPDOWN_HEIGHT - (i32)font_get_height(font, font_size)) / 2,
                              data->items[i].label, COL_TEXT_PRIMARY);
            item_y += WIDGET_DROPDOWN_HEIGHT;
        }
    }
}

static void draw_card(struct widget* w, struct graphics_context* ctx, struct font* font) {
    struct card_data* data = (struct card_data*)w->data;
    if (!data) return;

    color_t bg = data->selected ? COL_ELEVATED_SURFACE : COL_WINDOW_SURFACE;
    color_t border = data->selected ? COL_ACCENT_EMERALD : COL_BORDER;
    int border_w = data->selected ? 2 : 1;

    struct rect r = {w->x, w->y, w->w, w->h};
    graphics_fill_rounded_rect(ctx, r, WIDGET_CORNER_RADIUS, bg);
    if (border_w > 0) {
        for (int i = 0; i < border_w; i++) {
            graphics_draw_rounded_rect(ctx, (struct rect){r.x + i, r.y + i, r.w - (u32)(2 * i), r.h - (u32)(2 * i)}, WIDGET_CORNER_RADIUS, border);
        }
    }

    // Accent line on left
    if (data->selected) {
        graphics_fill_rect(ctx, (struct rect){w->x, w->y, 4, w->h}, data->accent_color);
    }

    // Title
    u32 title_size = 18;
    i32 tx = w->x + WIDGET_CARD_PADDING;
    i32 ty = w->y + WIDGET_CARD_PADDING;
    graphics_draw_text(ctx, font, title_size, tx, ty, data->title, COL_TEXT_PRIMARY);

    // Subtitle
    if (data->subtitle[0]) {
        ty += (i32)font_get_height(font, title_size) + 4;
        graphics_draw_text(ctx, font, 14, tx, ty, data->subtitle, COL_TEXT_SECONDARY);
    }

    // Detail
    if (data->detail[0]) {
        ty += 20;
        graphics_draw_text(ctx, font, 13, tx, ty, data->detail, COL_TEXT_MUTED);
    }
}

static void draw_wizard_card(struct widget* w, struct graphics_context* ctx, struct font* font) {
    struct wizard_card_data* data = (struct wizard_card_data*)w->data;
    if (!data) return;

    // Wizard card is centered on screen
    // Draw background card
    struct rect card_rect = {w->x, w->y, w->w, w->h};
    graphics_fill_rounded_rect(ctx, card_rect, SHELL_WIZARD_RADIUS, COL_WINDOW_SURFACE);
    graphics_draw_rounded_rect(ctx, card_rect, SHELL_WIZARD_RADIUS, COL_BORDER);

    // Step indicator
    char step_str[32];
    snprintf(step_str, sizeof(step_str), "Step %d of %d", data->step_number, data->total_steps);
    u32 step_size = 14;
    i32 step_x = w->x + WIDGET_SPACING_LG;
    i32 step_y = w->y + WIDGET_SPACING_LG;
    graphics_draw_text(ctx, font, step_size, step_x, step_y, step_str, COL_ACCENT_EMERALD);

    // Title
    u32 title_size = 28;
    i32 title_y = step_y + (i32)font_get_height(font, step_size) + WIDGET_SPACING_SM;
    graphics_draw_text(ctx, font, title_size, step_x, title_y, data->title, COL_TEXT_PRIMARY);

    // Subtitle
    if (data->subtitle[0]) {
        title_y += (i32)font_get_height(font, title_size) + WIDGET_SPACING_SM;
        graphics_draw_text(ctx, font, 16, step_x, title_y, data->subtitle, COL_TEXT_SECONDARY);
    }

    // Children are laid out by wizard_layout_widgets
    for (int i = 0; i < data->widget_count; i++) {
        if (data->widgets[i] && data->widgets[i]->visible) {
            widget_draw(data->widgets[i], ctx, font);
        }
    }

    // Draw action buttons at bottom
    i32 btn_y = w->y + (i32)w->h - WIDGET_BUTTON_HEIGHT - WIDGET_SPACING_LG;
    if (data->secondary_action) {
        data->secondary_action->x = w->x + WIDGET_SPACING_LG;
        data->secondary_action->y = btn_y;
        widget_draw(data->secondary_action, ctx, font);
    }
    if (data->primary_action) {
        data->primary_action->x = w->x + (i32)w->w - WIDGET_SPACING_LG - (i32)data->primary_action->w;
        data->primary_action->y = btn_y;
        widget_draw(data->primary_action, ctx, font);
    }
}

static void draw_progress_ring(struct widget* w, struct graphics_context* ctx, struct font* font) {
    struct progress_ring_data* data = (struct progress_ring_data*)w->data;
    if (!data) return;

    // Draw progress ring
    graphics_draw_progress_ring(ctx, w->x, w->y, data->radius, data->thickness, data->progress, data->color);

    // Draw percentage text
    u32 font_size = 48;
    u32 text_w = font_measure_text(font, font_size, data->percentage_text);
    i32 tx = w->x - (i32)(text_w / 2);
    i32 ty = w->y - (i32)(font_get_height(font, font_size) / 2);
    graphics_draw_text(ctx, font, font_size, tx, ty, data->percentage_text, COL_TEXT_PRIMARY);

    // Draw label below
    if (data->label[0]) {
        u32 label_size = 18;
        u32 label_w = font_measure_text(font, label_size, data->label);
        i32 lx = w->x - (i32)(label_w / 2);
        i32 ly = w->y + (i32)data->radius + 20;
        graphics_draw_text(ctx, font, label_size, lx, ly, data->label, COL_TEXT_SECONDARY);
    }
}

static void draw_capacity_bar(struct widget* w, struct graphics_context* ctx, struct font* font) {
    struct capacity_bar_data* data = (struct capacity_bar_data*)w->data;
    if (!data) return;

    u32 h = data->height ? data->height : 12;
    u32 segment_w = w->w / (u32)(data->segment_count > 0 ? data->segment_count : 1);

    // Draw segments
    i32 cur_x = w->x;
    for (int i = 0; i < data->segment_count; i++) {
        u32 seg_width = (segment_w * data->segments[i].fraction) / 1000U;
        if (seg_width > 0) {
            struct rect seg = {cur_x, w->y, seg_width, h};
            graphics_fill_rounded_rect(ctx, seg, h / 2, data->segments[i].color);
        }
        cur_x += (i32)segment_w;
    }

    // Draw label
    if (data->label[0]) {
        u32 font_size = 13;
        i32 ty = w->y + (i32)h + 6;
        graphics_draw_text(ctx, font, font_size, w->x, ty, data->label, COL_TEXT_SECONDARY);
    }
}

static void draw_checklist_item(struct widget* w, struct graphics_context* ctx, struct font* font) {
    struct checklist_item_data* data = (struct checklist_item_data*)w->data;
    if (!data) return;

    // Status indicator (circle)
    i32 cx = w->x + 16;
    i32 cy = w->y + (i32)w->h / 2;
    u32 radius = 10;

    color_t indicator_color = COL_BORDER;
    switch (data->status) {
        case CHECKLIST_PENDING:
            indicator_color = COL_BORDER;
            break;
        case CHECKLIST_IN_PROGRESS:
            indicator_color = COL_ACCENT_EMERALD;
            break;
        case CHECKLIST_COMPLETE:
            indicator_color = COL_SUCCESS;
            break;
        case CHECKLIST_FAILED:
            indicator_color = COL_DANGER;
            break;
    }

    // Draw circle outline or fill
    if (data->status == CHECKLIST_PENDING) {
        graphics_draw_arc(ctx, cx, cy, radius, 2, 0, 360, indicator_color);
    } else if (data->status == CHECKLIST_IN_PROGRESS) {
        // Animated spinner
        u64 ticks = timer_get_ticks();
        u32 progress = (u32)(ticks % 1000);
        graphics_draw_progress_ring(ctx, cx, cy, radius, 2, progress, indicator_color);
    } else {
        graphics_fill_rounded_rect(ctx, (struct rect){cx - (i32)radius, cy - (i32)radius, radius * 2, radius * 2}, radius, indicator_color);
        // Draw checkmark or X
        if (data->status == CHECKLIST_COMPLETE) {
            // Simple checkmark using lines
            graphics_fill_rect(ctx, (struct rect){cx - 3, cy - 1, 2, 5}, COL_TEXT_PRIMARY);
            graphics_fill_rect(ctx, (struct rect){cx - 1, cy + 2, 5, 2}, COL_TEXT_PRIMARY);
        } else {
            // X for failed
            graphics_fill_rect(ctx, (struct rect){cx - 4, cy - 4, 8, 2}, COL_TEXT_PRIMARY);
            graphics_fill_rect(ctx, (struct rect){cx + 4, cy - 4, 2, 8}, COL_TEXT_PRIMARY);
        }
    }

    // Label
    u32 font_size = 15;
    i32 tx = w->x + 40;
    i32 ty = w->y + ((i32)w->h - (i32)font_get_height(font, font_size)) / 2;
    graphics_draw_text(ctx, font, font_size, tx, ty, data->label, COL_TEXT_PRIMARY);

    // Step number
    char step_str[8];
    snprintf(step_str, sizeof(step_str), "%d", data->step_number);
    u32 step_w = font_measure_text(font, 13, step_str);
    i32 sx = w->x + (i32)w->w - (i32)step_w - 16;
    graphics_draw_text(ctx, font, 13, sx, ty, step_str, COL_TEXT_MUTED);
}

static void draw_label(struct widget* w, struct graphics_context* ctx, struct font* font) {
    struct label_data* data = (struct label_data*)w->data;
    if (!data) return;

    u32 font_size;
    color_t color;
    switch (data->style) {
        case LABEL_HEADING:
            font_size = 28;
            color = COL_TEXT_PRIMARY;
            break;
        case LABEL_BODY:
            font_size = 16;
            color = COL_TEXT_PRIMARY;
            break;
        case LABEL_CAPTION:
            font_size = 13;
            color = COL_TEXT_SECONDARY;
            break;
        case LABEL_MUTED:
            font_size = 14;
            color = COL_TEXT_MUTED;
            break;
        default:
            font_size = 16;
            color = COL_TEXT_PRIMARY;
    }

    i32 tx = data->centered ? w->x - (i32)(font_measure_text(font, font_size, data->text) / 2) : w->x;
    graphics_draw_text(ctx, font, font_size, tx, w->y, data->text, color);
}

static void draw_divider(struct widget* w, struct graphics_context* ctx, struct font* font) {
    struct divider_data* data = (struct divider_data*)w->data;
    if (!data) return;

    if (data->vertical) {
        graphics_fill_rect(ctx, (struct rect){w->x, w->y, 1, w->h}, COL_BORDER);
    } else {
        if (data->label[0]) {
            // Draw line - label - line
            u32 font_size = 13;
            u32 label_w = font_measure_text(font, font_size, data->label);
            i32 mid = w->x + (i32)w->w / 2;
            i32 label_x = mid - (i32)(label_w / 2);
            i32 y = w->y + (i32)w->h / 2;

            // Left line
            if (label_x - w->x > 8) {
                graphics_fill_rect(ctx, (struct rect){w->x, y, (u32)(label_x - w->x - 8), 1}, COL_BORDER);
            }
            // Label
            graphics_draw_text(ctx, font, font_size, label_x, y - (i32)(font_get_height(font, font_size) / 2), data->label, COL_TEXT_MUTED);
            // Right line
            i32 right_start = label_x + (i32)label_w + 8;
            if (w->x + (i32)w->w > right_start) {
                graphics_fill_rect(ctx, (struct rect){right_start, y, (u32)(w->x + (i32)w->w - right_start), 1}, COL_BORDER);
            }
        } else {
            graphics_fill_rect(ctx, (struct rect){w->x, w->y + (i32)w->h / 2, w->w, 1}, COL_BORDER);
        }
    }
}

// ============================================================================
// Main Draw Dispatch
// ============================================================================

void widget_draw(struct widget* w, struct graphics_context* ctx, struct font* font) {
    if (!w || !w->visible) return;

    switch (w->type) {
        case WIDGET_BUTTON:
            draw_button(w, ctx, font);
            break;
        case WIDGET_TEXT_INPUT:
            draw_text_input(w, ctx, font);
            break;
        case WIDGET_DROPDOWN:
            draw_dropdown(w, ctx, font);
            break;
        case WIDGET_CARD:
            draw_card(w, ctx, font);
            break;
        case WIZARD_CARD:
            draw_wizard_card(w, ctx, font);
            break;
        case WIDGET_PROGRESS_RING:
            draw_progress_ring(w, ctx, font);
            break;
        case WIDGET_CAPACITY_BAR:
            draw_capacity_bar(w, ctx, font);
            break;
        case WIDGET_CHECKLIST_ITEM:
            draw_checklist_item(w, ctx, font);
            break;
        case WIDGET_LABEL:
            draw_label(w, ctx, font);
            break;
        case WIDGET_DIVIDER:
            draw_divider(w, ctx, font);
            break;
        default:
            break;
    }

    // Draw children
    struct widget* child = w->children;
    while (child) {
        widget_draw(child, ctx, font);
        child = child->next;
    }
}

// ============================================================================
// Factory Functions
// ============================================================================

struct widget* button_create(i32 x, i32 y, u32 w, const char* text, button_style_t style, void (*on_click)(struct widget*)) {
    struct widget* btn = widget_create(WIDGET_BUTTON, x, y, w, WIDGET_BUTTON_HEIGHT);
    if (!btn) return NULL;

    struct button_data* data = (struct button_data*)btn->data;
    strncpy(data->text, text, sizeof(data->text) - 1);
    data->style = style;
    data->on_click = on_click;
    data->is_default = 0;

    return btn;
}

struct widget* button_create_sized(i32 x, i32 y, u32 w, u32 h, const char* text, button_style_t style, void (*on_click)(struct widget*)) {
    struct widget* btn = widget_create(WIDGET_BUTTON, x, y, w, h);
    if (!btn) return NULL;

    struct button_data* data = (struct button_data*)btn->data;
    strncpy(data->text, text, sizeof(data->text) - 1);
    data->style = style;
    data->on_click = on_click;
    data->is_default = 0;

    return btn;
}

struct widget* text_input_create(i32 x, i32 y, u32 w, char* buffer, u32 buffer_size, const char* placeholder) {
    struct widget* input = widget_create(WIDGET_TEXT_INPUT, x, y, w, WIDGET_INPUT_HEIGHT);
    if (!input) return NULL;

    struct text_input_data* data = (struct text_input_data*)input->data;
    data->buffer = buffer;
    data->buffer_size = buffer_size;
    data->cursor_pos = 0;
    data->selection_start = 0;
    strncpy(data->placeholder, placeholder, sizeof(data->placeholder) - 1);
    data->is_password = 0;
    data->multiline = 0;
    data->on_change = NULL;
    data->on_enter = NULL;

    if (buffer) buffer[0] = '\0';

    return input;
}

struct widget* text_input_create_password(i32 x, i32 y, u32 w, char* buffer, u32 buffer_size, const char* placeholder) {
    struct widget* input = text_input_create(x, y, w, buffer, buffer_size, placeholder);
    if (input) {
        struct text_input_data* data = (struct text_input_data*)input->data;
        data->is_password = 1;
    }
    return input;
}

struct widget* dropdown_create(i32 x, i32 y, u32 w, u32 h) {
    struct widget* dd = widget_create(WIDGET_DROPDOWN, x, y, w, h);
    if (!dd) return NULL;

    struct dropdown_data* data = (struct dropdown_data*)dd->data;
    data->item_count = 0;
    data->selected_index = -1;
    data->expanded = 0;
    data->hover_index = 0;
    data->on_select = NULL;

    return dd;
}

int dropdown_add_item(struct widget* dd, const char* label, void* value) {
    if (!dd || dd->type != WIDGET_DROPDOWN) return 0;
    struct dropdown_data* data = (struct dropdown_data*)dd->data;
    if (data->item_count >= DROPDOWN_MAX_ITEMS) return 0;

    strncpy(data->items[data->item_count].label, label, sizeof(data->items[0].label) - 1);
    data->items[data->item_count].value = value;
    data->item_count++;

    if (data->selected_index == -1) data->selected_index = 0;
    return 1;
}

void dropdown_set_selected(struct widget* dd, int index) {
    if (!dd || dd->type != WIDGET_DROPDOWN) return;
    struct dropdown_data* data = (struct dropdown_data*)dd->data;
    if (index >= 0 && index < data->item_count) {
        data->selected_index = index;
    }
}

struct widget* card_create(i32 x, i32 y, u32 w, u32 h, const char* title, const char* subtitle, const char* detail, color_t accent) {
    struct widget* card = widget_create(WIDGET_CARD, x, y, w, h);
    if (!card) return NULL;

    struct card_data* data = (struct card_data*)card->data;
    strncpy(data->title, title, sizeof(data->title) - 1);
    strncpy(data->subtitle, subtitle ? subtitle : "", sizeof(data->subtitle) - 1);
    strncpy(data->detail, detail ? detail : "", sizeof(data->detail) - 1);
    data->accent_color = accent;
    data->selected = 0;
    data->on_click = NULL;

    return card;
}

void card_set_selected(struct widget* card, int selected) {
    if (!card || card->type != WIDGET_CARD) return;
    struct card_data* data = (struct card_data*)card->data;
    data->selected = selected;
}

struct widget* wizard_card_create(int step_number, int total_steps, const char* title, const char* subtitle) {
    struct widget* wizard = widget_create(WIZARD_CARD, 0, 0, 900, 600);
    if (!wizard) return NULL;

    struct wizard_card_data* data = (struct wizard_card_data*)wizard->data;
    data->step_number = step_number;
    data->total_steps = total_steps;
    strncpy(data->title, title, sizeof(data->title) - 1);
    strncpy(data->subtitle, subtitle ? subtitle : "", sizeof(data->subtitle) - 1);
    data->widget_count = 0;
    data->primary_action = NULL;
    data->secondary_action = NULL;
    data->step_transition_anim = 1000;  // Start fully visible
    data->animating_step_change = 0;

    // Center on screen
    wizard->x = (SCREEN_WIDTH - wizard->w) / 2;
    wizard->y = (SCREEN_HEIGHT - wizard->h) / 2;

    return wizard;
}

void wizard_card_add_widget(struct widget* wizard, struct widget* child) {
    if (!wizard || wizard->type != WIZARD_CARD || !child) return;
    struct wizard_card_data* data = (struct wizard_card_data*)wizard->data;
    if (data->widget_count < WIZARD_MAX_WIDGETS) {
        child->parent = wizard;
        data->widgets[data->widget_count++] = child;
    }
}

void wizard_card_set_actions(struct widget* wizard, struct widget* primary, struct widget* secondary) {
    if (!wizard || wizard->type != WIZARD_CARD) return;
    struct wizard_card_data* data = (struct wizard_card_data*)wizard->data;
    data->primary_action = primary;
    data->secondary_action = secondary;
    if (primary) primary->parent = wizard;
    if (secondary) secondary->parent = wizard;
}

struct widget* progress_ring_create(i32 cx, i32 cy, u32 radius, u32 thickness, color_t color) {
    struct widget* ring = widget_create(WIDGET_PROGRESS_RING, cx - (i32)radius, cy - (i32)radius, radius * 2, radius * 2);
    if (!ring) return NULL;

    struct progress_ring_data* data = (struct progress_ring_data*)ring->data;
    data->progress = 0;
    data->radius = radius;
    data->thickness = thickness;
    data->color = color;
    data->percentage_text[0] = '\0';
    data->label[0] = '\0';

    // Adjust position to center
    ring->x = cx;
    ring->y = cy;

    return ring;
}

void progress_ring_set_progress(struct widget* ring, u32 progress_permille) {
    if (!ring || ring->type != WIDGET_PROGRESS_RING) return;
    struct progress_ring_data* data = (struct progress_ring_data*)ring->data;
    if (progress_permille > 1000) progress_permille = 1000;
    data->progress = progress_permille;
    snprintf(data->percentage_text, sizeof(data->percentage_text), "%u%%", progress_permille / 10U);
}

void progress_ring_set_label(struct widget* ring, const char* label) {
    if (!ring || ring->type != WIDGET_PROGRESS_RING) return;
    struct progress_ring_data* data = (struct progress_ring_data*)ring->data;
    strncpy(data->label, label, sizeof(data->label) - 1);
}

struct widget* capacity_bar_create(i32 x, i32 y, u32 w, u32 h) {
    struct widget* bar = widget_create(WIDGET_CAPACITY_BAR, x, y, w, h);
    if (!bar) return NULL;

    struct capacity_bar_data* data = (struct capacity_bar_data*)bar->data;
    data->segment_count = 0;
    data->height = h;
    data->label[0] = '\0';

    return bar;
}

void capacity_bar_add_segment(struct widget* bar, u32 fraction_permille, color_t color, const char* label) {
    if (!bar || bar->type != WIDGET_CAPACITY_BAR) return;
    struct capacity_bar_data* data = (struct capacity_bar_data*)bar->data;
    if (data->segment_count >= CAPACITY_MAX_SEGMENTS) return;

    data->segments[data->segment_count].fraction = fraction_permille;
    data->segments[data->segment_count].color = color;
    strncpy(data->segments[data->segment_count].label, label ? label : "", sizeof(data->segments[0].label) - 1);
    data->segment_count++;
}

void capacity_bar_set_label(struct widget* bar, const char* label) {
    if (!bar || bar->type != WIDGET_CAPACITY_BAR) return;
    struct capacity_bar_data* data = (struct capacity_bar_data*)bar->data;
    strncpy(data->label, label, sizeof(data->label) - 1);
}

struct widget* checklist_item_create(i32 x, i32 y, u32 w, int step_number, const char* label) {
    struct widget* item = widget_create(WIDGET_CHECKLIST_ITEM, x, y, w, 40);
    if (!item) return NULL;

    struct checklist_item_data* data = (struct checklist_item_data*)item->data;
    strncpy(data->label, label, sizeof(data->label) - 1);
    data->status = CHECKLIST_PENDING;
    data->step_number = step_number;

    return item;
}

void checklist_item_set_status(struct widget* item, checklist_status_t status) {
    if (!item || item->type != WIDGET_CHECKLIST_ITEM) return;
    struct checklist_item_data* data = (struct checklist_item_data*)item->data;
    data->status = status;
}

struct widget* label_create(i32 x, i32 y, const char* text, label_style_t style) {
    struct widget* lbl = widget_create(WIDGET_LABEL, x, y, 0, 0);
    if (!lbl) return NULL;

    struct label_data* data = (struct label_data*)lbl->data;
    strncpy(data->text, text, sizeof(data->text) - 1);
    data->style = style;
    data->centered = 0;

    // Estimate size
    // Will be calculated at draw time
    lbl->w = 400;
    lbl->h = 30;

    return lbl;
}

struct widget* label_create_centered(i32 center_x, i32 y, const char* text, label_style_t style) {
    struct widget* lbl = label_create(center_x, y, text, style);
    if (lbl) {
        struct label_data* data = (struct label_data*)lbl->data;
        data->centered = 1;
    }
    return lbl;
}

struct widget* divider_create(i32 x, i32 y, u32 w, const char* label) {
    struct widget* div = widget_create(WIDGET_DIVIDER, x, y, w, 1);
    if (!div) return NULL;

    struct divider_data* data = (struct divider_data*)div->data;
    data->vertical = 0;
    strncpy(data->label, label ? label : "", sizeof(data->label) - 1);

    return div;
}

// ============================================================================
// Wizard Card Helpers (High-level API)
// ============================================================================

struct widget* wizard_step_create(int step, int total, const char* title, const char* subtitle) {
    return wizard_card_create(step, total, title, subtitle);
}

struct widget* wizard_button_primary(const char* text, void (*on_click)(struct widget*)) {
    return button_create(0, 0, 160, text, BUTTON_PRIMARY, on_click);
}

struct widget* wizard_button_secondary(const char* text, void (*on_click)(struct widget*)) {
    return button_create(0, 0, 160, text, BUTTON_SECONDARY, on_click);
}

struct widget* wizard_button_danger(const char* text, void (*on_click)(struct widget*)) {
    return button_create(0, 0, 160, text, BUTTON_DANGER, on_click);
}

struct widget* wizard_text_input(char* buffer, u32 size, const char* placeholder) {
    return text_input_create(0, 0, 400, buffer, size, placeholder);
}

struct widget* wizard_password_input(char* buffer, u32 size, const char* placeholder) {
    return text_input_create_password(0, 0, 400, buffer, size, placeholder);
}

struct widget* wizard_dropdown(void) {
    return dropdown_create(0, 0, 400, WIDGET_DROPDOWN_HEIGHT);
}

void wizard_layout_widgets(struct widget* wizard, i32 start_y) {
    if (!wizard || wizard->type != WIZARD_CARD) return;
    struct wizard_card_data* data = (struct wizard_card_data*)wizard->data;

    i32 y = start_y;
    i32 left = wizard->x + WIDGET_SPACING_LG;
    u32 width = wizard->w - 2 * WIDGET_SPACING_LG;

    for (int i = 0; i < data->widget_count; i++) {
        struct widget* child = data->widgets[i];
        if (child && child->visible) {
            child->x = left;
            child->y = y;
            child->w = width;
            y += child->h + WIDGET_SPACING_MD;
        }
    }
}