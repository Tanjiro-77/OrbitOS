/*
 * OrbitOS Terminal Application (OrbitTerm) Implementation
 * Floating terminal with glass UI, command history, tab completion
 */

#include "orbitterm.h"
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
#include "pmm.h"
#include "keyboard.h"

// ============================================================================
// Global State
// ============================================================================

struct terminal g_terminal = {0};
static struct font* g_term_font = NULL;

struct term_command g_term_commands[32];
int g_term_command_count = 0;

// ============================================================================
// Helper Functions
// ============================================================================

static void terminal_scroll_buffer_up(void) {
    // Move current screen to scrollback
    if (g_terminal.scrollback_count < TERM_SCROLLBACK_LINES) {
        g_terminal.scrollback[g_terminal.scrollback_count++] = g_terminal.screen[0];
    } else {
        // Shift scrollback
        for (int i = 1; i < TERM_SCROLLBACK_LINES; i++) {
            g_terminal.scrollback[i - 1] = g_terminal.scrollback[i];
        }
        g_terminal.scrollback[TERM_SCROLLBACK_LINES - 1] = g_terminal.screen[0];
    }

    // Shift screen up
    for (int y = 1; y < TERM_ROWS; y++) {
        g_terminal.screen[y - 1] = g_terminal.screen[y];
    }

    // Clear bottom line
    memset(&g_terminal.screen[TERM_ROWS - 1], 0, sizeof(struct term_line));
    g_terminal.screen[TERM_ROWS - 1].dirty = 1;

    // Adjust cursor
    if (g_terminal.cursor_y > 0) {
        g_terminal.cursor_y--;
    }
}

static void terminal_render_cell(struct graphics_context* ctx, int x, int y, struct term_cell* cell) {
    int px = x * g_terminal.char_width;
    int py = y * g_terminal.line_height;

    // Background
    if (cell->bg != TERM_BG || (g_terminal.select_active &&
        ((y > g_terminal.select_start_y || (y == g_terminal.select_start_y && x >= g_terminal.select_start_x)) &&
         (y < g_terminal.select_end_y || (y == g_terminal.select_end_y && x <= g_terminal.select_end_x))))) {
        color_t bg = cell->bg;
        if (g_terminal.select_active &&
            ((y > g_terminal.select_start_y || (y == g_terminal.select_start_y && x >= g_terminal.select_start_x)) &&
             (y < g_terminal.select_end_y || (y == g_terminal.select_end_y && x <= g_terminal.select_end_x)))) {
            bg = TERM_SELECTION;
        }
        struct rect r = { px, py, (u32)g_terminal.char_width, (u32)g_terminal.line_height };
        graphics_fill_rect(ctx, r, bg);
    }

    // Character
    if (cell->ch != 0 && cell->ch != ' ') {
        char str[2] = { cell->ch, '\0' };
        graphics_draw_text(ctx, g_term_font, (u32)(g_terminal.char_height - 2), px, py + 1, str, cell->fg);
    }
}

static void terminal_ensure_cursor_visible(void) {
    if (g_terminal.cursor_y < 0) g_terminal.cursor_y = 0;
    if (g_terminal.cursor_y >= TERM_ROWS) g_terminal.cursor_y = TERM_ROWS - 1;
    if (g_terminal.cursor_x < 0) g_terminal.cursor_x = 0;
    if (g_terminal.cursor_x >= TERM_COLS) g_terminal.cursor_x = TERM_COLS - 1;
}

static void terminal_process_input_buffer(void) {
    if (g_terminal.input_len == 0) {
        terminal_newline();
        terminal_draw_prompt();
        return;
    }

    // Null-terminate
    g_terminal.input_buffer[g_terminal.input_len] = '\0';

    // Add to history
    terminal_add_to_history(g_terminal.input_buffer);

    // Echo command
    terminal_newline();

    // Execute
    terminal_exec_command(g_terminal.input_buffer);

    // Clear input
    g_terminal.input_len = 0;
    g_terminal.input_pos = 0;
    terminal_draw_prompt();
}

// ============================================================================
// Core Functions
// ============================================================================

int terminal_init(void) {
    memset(&g_terminal, 0, sizeof(g_terminal));
    g_term_font = font_load_builtin();
    terminal_register_builtins();

    // Create terminal window
    g_terminal.window = window_create("OrbitTerm", 240, 110, 800, 500, 0);
    if (!g_terminal.window) {
        serial_puts("Failed to create terminal window\n");
        return -1;
    }

    strncpy(g_terminal.window->exec_name, "orbitterm", sizeof(g_terminal.window->exec_name) - 1);
    g_terminal.window->accent_color = TERM_ACCENT;
    g_terminal.window->min_width = 400;
    g_terminal.window->min_height = 300;

    // Calculate font metrics
    g_terminal.char_width = 8;   // Approximate for 8x16 font
    g_terminal.char_height = 16;
    g_terminal.line_height = 18;

    // Set initial prompt
    terminal_update_prompt();

    // Initialize screen buffer
    for (int y = 0; y < TERM_ROWS; y++) {
        g_terminal.screen[y].length = 0;
        g_terminal.screen[y].dirty = 1;
        for (int x = 0; x < TERM_COLS; x++) {
            g_terminal.screen[y].cells[x].ch = ' ';
            g_terminal.screen[y].cells[x].fg = TERM_FG;
            g_terminal.screen[y].cells[x].bg = TERM_BG;
            g_terminal.screen[y].cells[x].flags = 0;
        }
    }

    // Welcome message
    terminal_write_string("\n");
    terminal_write_string("  ╭────────────────────────────────────────╮\n");
    terminal_write_string("  │       Welcome to OrbitTerm v1.0      │\n");
    terminal_write_string("  │   OrbitOS Floating Terminal Shell    │\n");
    terminal_write_string("  ╰────────────────────────────────────────╯\n\n");
    terminal_write_string("  Type 'help' for available commands.\n");
    terminal_write_string("  Press Super+Return for app launcher.\n");
    terminal_write_string("  Press F2 to open another terminal.\n\n");

    terminal_draw_prompt();

    window_center(g_terminal.window);
    window_show(g_terminal.window);

    g_terminal.running = 1;
    g_terminal.scroll_enabled = 1;
    g_terminal.cursor_visible = 1;
    g_terminal.cursor_blink_timer = timer_get_ticks();

    shell_dock_set_running("orbitterm", 1, (int)g_terminal.window->id);

    serial_puts("OrbitTerm initialized\n");
    return 0;
}

void terminal_update(u32 dt_ms) {
    (void)dt_ms;
    if (!g_terminal.running) return;

    // Cursor blink
    u64 now = timer_get_ticks();
    if (now - g_terminal.cursor_blink_timer > 500) {  // 500ms blink
        g_terminal.cursor_blink_state = !g_terminal.cursor_blink_state;
        g_terminal.cursor_blink_timer = now;
        g_terminal.screen[g_terminal.cursor_y].dirty = 1;
    }

    // Re-render if dirty
    terminal_render();
}

void terminal_render(void) {
    if (!g_terminal.window || !(g_terminal.window->flags & WINDOW_FLAG_VISIBLE) || !g_terminal.window->fb) return;

    struct graphics_context ctx_buf;
    struct graphics_context* ctx = &ctx_buf;
    graphics_init(ctx, g_terminal.window->fb);

    // Clear window background (glass effect)
    struct rect win_bounds = { 0, 0, g_terminal.window->width, g_terminal.window->height };
    shell_draw_glass_panel(ctx, win_bounds, 12, TERM_BG, 230);

    // Draw border
    graphics_draw_rounded_rect(ctx, win_bounds, 12, TERM_BORDER);

    // Title bar area
    struct rect title_bar = { 0, 0, g_terminal.window->width, 32 };
    shell_draw_glass_panel(ctx, title_bar, 12, TERM_BG, 200);
    graphics_draw_text(ctx, g_term_font, 14, 16, 10, "OrbitTerm", TERM_ACCENT);

    // Window controls (close, maximize, minimize)
    int btn_y = 4;
    int btn_size = 24;
    int btn_x = (int)g_terminal.window->width - 12 - btn_size;
    // Close
    struct rect close_btn = { btn_x, btn_y, (u32)btn_size, (u32)btn_size };
    graphics_fill_rounded_rect(ctx, close_btn, 6, 0xFFEF4444);
    graphics_draw_text(ctx, g_term_font, 14, btn_x + 7, btn_y + 4, "x", 0xFFFFFFFF);
    // Maximize
    btn_x -= btn_size + 4;
    struct rect max_btn = { btn_x, btn_y, (u32)btn_size, (u32)btn_size };
    graphics_fill_rounded_rect(ctx, max_btn, 6, 0xFF10B981);
    graphics_draw_text(ctx, g_term_font, 14, btn_x + 7, btn_y + 4, "+", 0xFFFFFFFF);
    // Minimize
    btn_x -= btn_size + 4;
    struct rect min_btn = { btn_x, btn_y, (u32)btn_size, (u32)btn_size };
    graphics_fill_rounded_rect(ctx, min_btn, 6, 0xFFF59E0B);
    graphics_draw_text(ctx, g_term_font, 14, btn_x + 9, btn_y + 4, "-", 0xFFFFFFFF);

    // Terminal content area
    int content_x = 12;
    int content_y = 40;
    int content_w = (int)g_terminal.window->width - 24;
    int content_h = (int)g_terminal.window->height - 52;

    // Draw visible rows
    int visible_rows = content_h / g_terminal.line_height;
    if (visible_rows > TERM_ROWS) visible_rows = TERM_ROWS;

    for (int row = 0; row < visible_rows; row++) {
        struct term_line* line = &g_terminal.screen[row];
        if (!line->dirty && row != g_terminal.cursor_y) continue;

        int py = content_y + row * g_terminal.line_height;

        for (int col = 0; col < TERM_COLS; col++) {
            int px = content_x + col * g_terminal.char_width;
            if (px + g_terminal.char_width > content_x + content_w) break;

            struct term_cell* cell = &line->cells[col];
            terminal_render_cell(ctx, px, py, cell);
        }

        // Draw cursor on this line
        if (row == g_terminal.cursor_y && g_terminal.cursor_visible && g_terminal.cursor_blink_state) {
            int cx = content_x + g_terminal.cursor_x * g_terminal.char_width;
            int cy = py;
            struct rect cursor_rect = { cx, cy, 2, (u32)g_terminal.line_height };
            graphics_fill_rect(ctx, cursor_rect, TERM_CURSOR);
        }

        line->dirty = 0;
    }

    // Scroll indicator
    if (g_terminal.scrollback_pos > 0) {
        char scroll_info[48];
        snprintf(scroll_info, sizeof(scroll_info), " ^ Scrollback: %d lines ", g_terminal.scrollback_pos);
        u32 tw = font_measure_text(g_term_font, 11, scroll_info);
        u32 th = font_get_metrics(g_term_font, 11).line_height;
        struct rect si = { (i32)g_terminal.window->width - (i32)tw - 16, content_y + 4, tw + 8, th + 4 };
        shell_draw_glass_panel(ctx, si, 4, TERM_BG, 200);
        graphics_draw_text(ctx, g_term_font, 11, si.x + 4, si.y + 2, scroll_info, TERM_MUTED);
    }

    // Completion popup
    if (g_terminal.completion_count > 0) {
        int popup_x = content_x + g_terminal.cursor_x * g_terminal.char_width;
        int popup_y = content_y + (g_terminal.cursor_y + 1) * g_terminal.line_height;
        int popup_w = 200;
        int popup_h = g_terminal.completion_count * 20 + 8;

        struct rect popup = { popup_x, popup_y, (u32)popup_w, (u32)popup_h };
        shell_draw_glass_panel(ctx, popup, 8, TERM_BG, 240);
        graphics_draw_rounded_rect(ctx, popup, 8, TERM_ACCENT);

        for (int i = 0; i < g_terminal.completion_count; i++) {
            color_t fg = (i == g_terminal.completion_index) ? TERM_ACCENT : TERM_FG;
            color_t bg = (i == g_terminal.completion_index) ? (TERM_ACCENT | 0x30000000U) : 0;
            int iy = popup_y + 4 + i * 20;

            if (i == g_terminal.completion_index) {
                struct rect hl = { popup_x + 4, iy - 1, (u32)(popup_w - 8), 20 };
                graphics_fill_rect(ctx, hl, bg);
            }

            graphics_draw_text(ctx, g_term_font, 13, popup_x + 8, iy, g_terminal.completions[i], fg);
        }
    }
}

void terminal_handle_key(int keycode, int pressed, int shift, int ctrl, int alt, int super) {
    (void)shift;
    (void)alt;
    (void)super;
    if (!pressed) return;
    if (!g_terminal.running) return;

    // Handle scrollback mode
    if (g_terminal.scrollback_pos > 0) {
        switch (keycode) {
            case KEY_UP:
            case KEY_K:
                if (ctrl) terminal_scroll_up(1);
                break;
            case KEY_DOWN:
            case KEY_J:
                if (ctrl) terminal_scroll_down(1);
                break;
            case KEY_PAGEUP:
                terminal_scroll_up(TERM_ROWS / 2);
                break;
            case KEY_PAGEDOWN:
                terminal_scroll_down(TERM_ROWS / 2);
                break;
            case KEY_HOME:
                if (ctrl) terminal_scroll_to_top();
                break;
            case KEY_END:
                if (ctrl) terminal_scroll_to_bottom();
                break;
            case KEY_ESC:
            case KEY_C:
                if (ctrl) {
                    g_terminal.scrollback_pos = 0;
                    terminal_render();
                }
                break;
        }
        return;
    }

    // Handle completions
    if (g_terminal.completion_count > 0) {
        switch (keycode) {
            case KEY_TAB:
                g_terminal.completion_index = (g_terminal.completion_index + 1) % g_terminal.completion_count;
                terminal_apply_completion();
                return;
            case KEY_UP:
                g_terminal.completion_index = (g_terminal.completion_index - 1 + g_terminal.completion_count) % g_terminal.completion_count;
                terminal_apply_completion();
                return;
            case KEY_DOWN:
                g_terminal.completion_index = (g_terminal.completion_index + 1) % g_terminal.completion_count;
                terminal_apply_completion();
                return;
            case KEY_ENTER:
                terminal_apply_completion();
                g_terminal.completion_count = 0;
                return;
            case KEY_ESC:
                g_terminal.completion_count = 0;
                terminal_render();
                return;
        }
    }

    // Normal input handling
    switch (keycode) {
        case KEY_ENTER:
            terminal_process_input_buffer();
            break;

        case KEY_BACKSPACE:
            if (g_terminal.input_pos > 0) {
                // Shift left
                for (int i = g_terminal.input_pos - 1; i < g_terminal.input_len; i++) {
                    g_terminal.input_buffer[i] = g_terminal.input_buffer[i + 1];
                }
                g_terminal.input_len--;
                g_terminal.input_pos--;
                terminal_update_input_display();
            }
            break;

        case KEY_DELETE:
            if (g_terminal.input_pos < g_terminal.input_len) {
                for (int i = g_terminal.input_pos; i < g_terminal.input_len; i++) {
                    g_terminal.input_buffer[i] = g_terminal.input_buffer[i + 1];
                }
                g_terminal.input_len--;
                terminal_update_input_display();
            }
            break;

        case KEY_LEFT:
            if (ctrl) {
                // Move word left
                while (g_terminal.input_pos > 0 && g_terminal.input_buffer[g_terminal.input_pos - 1] == ' ') {
                    g_terminal.input_pos--;
                }
                while (g_terminal.input_pos > 0 && g_terminal.input_buffer[g_terminal.input_pos - 1] != ' ') {
                    g_terminal.input_pos--;
                }
            } else if (g_terminal.input_pos > 0) {
                g_terminal.input_pos--;
            }
            terminal_update_cursor_display();
            break;

        case KEY_RIGHT:
            if (ctrl) {
                // Move word right
                while (g_terminal.input_pos < g_terminal.input_len && g_terminal.input_buffer[g_terminal.input_pos] == ' ') {
                    g_terminal.input_pos++;
                }
                while (g_terminal.input_pos < g_terminal.input_len && g_terminal.input_buffer[g_terminal.input_pos] != ' ') {
                    g_terminal.input_pos++;
                }
            } else if (g_terminal.input_pos < g_terminal.input_len) {
                g_terminal.input_pos++;
            }
            terminal_update_cursor_display();
            break;

        case KEY_HOME:
            if (ctrl) {
                g_terminal.input_pos = 0;
            } else {
                g_terminal.input_pos = g_terminal.prompt_len;
            }
            terminal_update_cursor_display();
            break;

        case KEY_END:
            g_terminal.input_pos = g_terminal.input_len;
            terminal_update_cursor_display();
            break;

        case KEY_UP:
            terminal_history_up();
            break;

        case KEY_DOWN:
            terminal_history_down();
            break;

        case KEY_TAB:
            terminal_tab_complete();
            break;

        case KEY_C:
            if (ctrl) {
                // Clear input
                g_terminal.input_len = 0;
                g_terminal.input_pos = 0;
                terminal_newline();
                terminal_draw_prompt();
            }
            break;

        case KEY_L:
            if (ctrl) {
                terminal_clear();
                terminal_draw_prompt();
            }
            break;

        case KEY_K:
            if (ctrl) {
                terminal_clear_to_end_of_screen();
            }
            break;

        case KEY_U:
            if (ctrl) {
                g_terminal.input_len = 0;
                g_terminal.input_pos = 0;
                terminal_update_input_display();
            }
            break;

        case KEY_W:
            if (ctrl) {
                // Delete word back
                while (g_terminal.input_pos > 0 && g_terminal.input_buffer[g_terminal.input_pos - 1] == ' ') {
                    g_terminal.input_pos--;
                    g_terminal.input_len--;
                }
                while (g_terminal.input_pos > 0 && g_terminal.input_buffer[g_terminal.input_pos - 1] != ' ') {
                    g_terminal.input_pos--;
                    g_terminal.input_len--;
                }
                terminal_update_input_display();
            }
            break;

        default:
            break;
    }
}

void terminal_handle_text(const char* text) {
    if (!g_terminal.running) return;
    if (g_terminal.scrollback_pos > 0) return;
    if (g_terminal.completion_count > 0) return;

    for (int i = 0; text[i]; i++) {
        char c = text[i];
        if (c >= 32 && c <= 126) {  // Printable ASCII
            if (g_terminal.input_len < TERM_MAX_COMMAND_LEN - 1) {
                // Shift right
                for (int j = g_terminal.input_len; j > g_terminal.input_pos; j--) {
                    g_terminal.input_buffer[j] = g_terminal.input_buffer[j - 1];
                }
                g_terminal.input_buffer[g_terminal.input_pos] = c;
                g_terminal.input_len++;
                g_terminal.input_pos++;
                terminal_update_input_display();
            }
        }
    }
}

// ============================================================================
// Terminal Output Functions
// ============================================================================

void terminal_write(const char* str, int len) {
    for (int i = 0; i < len; i++) {
        terminal_putchar(str[i]);
    }
}

void terminal_write_string(const char* str) {
    terminal_write(str, strlen(str));
}

void terminal_putchar(char c) {
    if (c == '\n') {
        terminal_newline();
        return;
    }
    if (c == '\r') {
        g_terminal.cursor_x = 0;
        return;
    }
    if (c == '\b') {
        terminal_backspace();
        return;
    }
    if (c == '\t') {
        // Tab = 4 spaces
        for (int i = 0; i < 4; i++) terminal_putchar(' ');
        return;
    }

    if (g_terminal.cursor_x >= TERM_COLS) {
        terminal_newline();
    }

    if (g_terminal.cursor_y >= TERM_ROWS) {
        terminal_scroll_buffer_up();
    }

    struct term_cell* cell = &g_terminal.screen[g_terminal.cursor_y].cells[g_terminal.cursor_x];
    cell->ch = c;
    cell->fg = TERM_FG;
    cell->bg = TERM_BG;
    cell->flags = 0;

    if (g_terminal.cursor_x + 1 > g_terminal.screen[g_terminal.cursor_y].length) {
        g_terminal.screen[g_terminal.cursor_y].length = g_terminal.cursor_x + 1;
    }
    g_terminal.screen[g_terminal.cursor_y].dirty = 1;

    g_terminal.cursor_x++;
}

void terminal_newline(void) {
    g_terminal.cursor_x = 0;
    g_terminal.cursor_y++;

    if (g_terminal.cursor_y >= TERM_ROWS) {
        terminal_scroll_buffer_up();
    }
    g_terminal.screen[g_terminal.cursor_y].dirty = 1;
}

void terminal_backspace(void) {
    if (g_terminal.cursor_x > 0) {
        g_terminal.cursor_x--;
        struct term_cell* cell = &g_terminal.screen[g_terminal.cursor_y].cells[g_terminal.cursor_x];
        cell->ch = ' ';
        cell->fg = TERM_FG;
        cell->bg = TERM_BG;
        g_terminal.screen[g_terminal.cursor_y].dirty = 1;
    } else if (g_terminal.cursor_y > 0) {
        g_terminal.cursor_y--;
        g_terminal.cursor_x = g_terminal.screen[g_terminal.cursor_y].length;
        if (g_terminal.cursor_x > TERM_COLS - 1) g_terminal.cursor_x = TERM_COLS - 1;
    }
}

// ============================================================================
// Scrollback
// ============================================================================

void terminal_scroll_up(int lines) {
    if (g_terminal.scrollback_pos + lines <= g_terminal.scrollback_count) {
        g_terminal.scrollback_pos += lines;
    } else {
        g_terminal.scrollback_pos = g_terminal.scrollback_count;
    }
    terminal_render();
}

void terminal_scroll_down(int lines) {
    if (g_terminal.scrollback_pos >= lines) {
        g_terminal.scrollback_pos -= lines;
    } else {
        g_terminal.scrollback_pos = 0;
    }
    terminal_render();
}

void terminal_scroll_to_top(void) {
    g_terminal.scrollback_pos = g_terminal.scrollback_count;
    terminal_render();
}

void terminal_scroll_to_bottom(void) {
    g_terminal.scrollback_pos = 0;
    terminal_render();
}

// ============================================================================
// Cursor
// ============================================================================

void terminal_move_cursor(int x, int y) {
    if (x >= 0 && x < TERM_COLS) g_terminal.cursor_x = x;
    if (y >= 0 && y < TERM_ROWS) g_terminal.cursor_y = y;
    terminal_ensure_cursor_visible();
    terminal_update_cursor_display();
}

void terminal_hide_cursor(void) {
    g_terminal.cursor_visible = 0;
}

void terminal_show_cursor(void) {
    g_terminal.cursor_visible = 1;
}

void terminal_update_cursor_display(void) {
    g_terminal.screen[g_terminal.cursor_y].dirty = 1;
    terminal_ensure_cursor_visible();
}

void terminal_update_input_display(void) {
    // Update screen buffer with input line
    struct term_line* line = &g_terminal.screen[g_terminal.cursor_y];

    // Clear from prompt position
    for (int x = g_terminal.prompt_len; x < TERM_COLS; x++) {
        line->cells[x].ch = ' ';
        line->cells[x].fg = TERM_FG;
        line->cells[x].bg = TERM_BG;
    }

    // Write input buffer
    for (int i = 0; i < g_terminal.input_len; i++) {
        int x = g_terminal.prompt_len + i;
        if (x >= TERM_COLS) break;
        line->cells[x].ch = g_terminal.input_buffer[i];
        line->cells[x].fg = TERM_FG;
        line->cells[x].bg = TERM_BG;
    }

    line->length = g_terminal.prompt_len + g_terminal.input_len;
    line->dirty = 1;
    terminal_update_cursor_display();
}

// ============================================================================
// Clear
// ============================================================================

void terminal_clear(void) {
    for (int y = 0; y < TERM_ROWS; y++) {
        for (int x = 0; x < TERM_COLS; x++) {
            g_terminal.screen[y].cells[x].ch = ' ';
            g_terminal.screen[y].cells[x].fg = TERM_FG;
            g_terminal.screen[y].cells[x].bg = TERM_BG;
        }
        g_terminal.screen[y].length = 0;
        g_terminal.screen[y].dirty = 1;
    }
    g_terminal.cursor_x = 0;
    g_terminal.cursor_y = 0;
    g_terminal.scrollback_pos = 0;
    g_terminal.scrollback_count = 0;
}

void terminal_clear_line(int y) {
    if (y >= 0 && y < TERM_ROWS) {
        for (int x = 0; x < TERM_COLS; x++) {
            g_terminal.screen[y].cells[x].ch = ' ';
            g_terminal.screen[y].cells[x].fg = TERM_FG;
            g_terminal.screen[y].cells[x].bg = TERM_BG;
        }
        g_terminal.screen[y].length = 0;
        g_terminal.screen[y].dirty = 1;
    }
}

void terminal_clear_to_end_of_line(void) {
    struct term_line* line = &g_terminal.screen[g_terminal.cursor_y];
    for (int x = g_terminal.cursor_x; x < TERM_COLS; x++) {
        line->cells[x].ch = ' ';
        line->cells[x].fg = TERM_FG;
        line->cells[x].bg = TERM_BG;
    }
    line->length = g_terminal.cursor_x;
    line->dirty = 1;
}

void terminal_clear_to_end_of_screen(void) {
    terminal_clear_to_end_of_line();
    for (int y = g_terminal.cursor_y + 1; y < TERM_ROWS; y++) {
        terminal_clear_line(y);
    }
}

// ============================================================================
// History
// ============================================================================

void terminal_add_to_history(const char* cmd) {
    if (!cmd || !*cmd) return;

    // Don't duplicate consecutive commands
    if (g_terminal.history_count > 0 &&
        strcmp(g_terminal.history[g_terminal.history_count - 1], cmd) == 0) {
        return;
    }

    if (g_terminal.history_count < TERM_HISTORY_COUNT) {
        strncpy(g_terminal.history[g_terminal.history_count], cmd, TERM_MAX_COMMAND_LEN - 1);
        g_terminal.history_count++;
    } else {
        // Shift
        for (int i = 1; i < TERM_HISTORY_COUNT; i++) {
            strcpy(g_terminal.history[i - 1], g_terminal.history[i]);
        }
        strncpy(g_terminal.history[TERM_HISTORY_COUNT - 1], cmd, TERM_MAX_COMMAND_LEN - 1);
    }
    g_terminal.history_pos = g_terminal.history_count;
}

void terminal_history_up(void) {
    if (g_terminal.history_count == 0) return;

    if (g_terminal.history_pos == g_terminal.history_count) {
        // Save current input
        strncpy(g_terminal.history[g_terminal.history_count], g_terminal.input_buffer, TERM_MAX_COMMAND_LEN - 1);
    }

    if (g_terminal.history_pos > 0) {
        g_terminal.history_pos--;
        strncpy(g_terminal.input_buffer, g_terminal.history[g_terminal.history_pos], TERM_MAX_COMMAND_LEN - 1);
        g_terminal.input_len = strlen(g_terminal.input_buffer);
        g_terminal.input_pos = g_terminal.input_len;
        terminal_update_input_display();
    }
}

void terminal_history_down(void) {
    if (g_terminal.history_count == 0) return;

    if (g_terminal.history_pos < g_terminal.history_count - 1) {
        g_terminal.history_pos++;
        strncpy(g_terminal.input_buffer, g_terminal.history[g_terminal.history_pos], TERM_MAX_COMMAND_LEN - 1);
        g_terminal.input_len = strlen(g_terminal.input_buffer);
        g_terminal.input_pos = g_terminal.input_len;
        terminal_update_input_display();
    } else if (g_terminal.history_pos == g_terminal.history_count - 1) {
        g_terminal.history_pos = g_terminal.history_count;
        // Restore saved input
        strncpy(g_terminal.input_buffer, g_terminal.history[g_terminal.history_count], TERM_MAX_COMMAND_LEN - 1);
        g_terminal.input_len = strlen(g_terminal.input_buffer);
        g_terminal.input_pos = g_terminal.input_len;
        terminal_update_input_display();
    }
}

// ============================================================================
// Tab Completion
// ============================================================================

void terminal_tab_complete(void) {
    if (g_terminal.input_len == 0) return;

    // Find the current word being completed
    int word_start = g_terminal.input_pos;
    while (word_start > 0 && g_terminal.input_buffer[word_start - 1] != ' ') {
        word_start--;
    }

    int word_len = g_terminal.input_pos - word_start;
    if (word_len == 0) return;

    strncpy(g_terminal.completion_prefix, &g_terminal.input_buffer[word_start], word_len);
    g_terminal.completion_prefix[word_len] = '\0';

    g_terminal.completion_count = 0;
    g_terminal.completion_index = 0;

    // Match commands
    for (int i = 0; i < g_term_command_count && g_terminal.completion_count < TERM_TAB_COMPLETIONS; i++) {
        if (strncmp(g_term_commands[i].name, g_terminal.completion_prefix, word_len) == 0) {
            strncpy(g_terminal.completions[g_terminal.completion_count], g_term_commands[i].name, TERM_MAX_COMMAND_LEN - 1);
            g_terminal.completion_count++;
        }
    }

    // Match filesystem entries if path-like
    if (strchr(g_terminal.completion_prefix, '/') || g_terminal.completion_prefix[0] == '.') {
        // Could add VFS completion here
    }

    if (g_terminal.completion_count == 1) {
        // Auto-complete single match
        terminal_apply_completion();
        g_terminal.completion_count = 0;
    } else if (g_terminal.completion_count > 1) {
        // Show completions
        terminal_show_completions();
    }
}

void terminal_apply_completion(void) {
    if (g_terminal.completion_count == 0) return;
    if (g_terminal.completion_index >= g_terminal.completion_count) return;

    // Find word start
    int word_start = g_terminal.input_pos;
    while (word_start > 0 && g_terminal.input_buffer[word_start - 1] != ' ') {
        word_start--;
    }

    // Replace word with completion
    const char* completion = g_terminal.completions[g_terminal.completion_index];
    int comp_len = (int)strlen(completion);
    int prefix_len = (int)strlen(g_terminal.completion_prefix);

    // Shift remaining text
    for (int i = g_terminal.input_len + comp_len - prefix_len - 1; i >= word_start + comp_len; i--) {
        if (i < TERM_MAX_COMMAND_LEN - 1) {
            g_terminal.input_buffer[i] = g_terminal.input_buffer[i - comp_len + prefix_len];
        }
    }

    // Copy completion
    for (int i = 0; i < comp_len; i++) {
        g_terminal.input_buffer[word_start + i] = completion[i];
    }

    g_terminal.input_len = g_terminal.input_len - prefix_len + comp_len;
    g_terminal.input_pos = word_start + comp_len;

    // Add space if it's a command
    for (int i = 0; i < g_term_command_count; i++) {
        if (strcmp(g_term_commands[i].name, completion) == 0) {
            if (g_terminal.input_len < TERM_MAX_COMMAND_LEN - 1) {
                g_terminal.input_buffer[g_terminal.input_len++] = ' ';
                g_terminal.input_pos++;
            }
            break;
        }
    }

    terminal_update_input_display();
    g_terminal.completion_count = 0;
}

void terminal_show_completions(void) {
    terminal_render();  // Trigger render with completions visible
}

// ============================================================================
// Prompt
// ============================================================================

void terminal_update_prompt(void) {
    (void)vfs_getcwd();
    snprintf(g_terminal.prompt, sizeof(g_terminal.prompt), "> ");
    g_terminal.prompt_len = (int)strlen(g_terminal.prompt);
}

void terminal_draw_prompt(void) {
    terminal_ensure_cursor_visible();

    // Clear current line from prompt position
    struct term_line* line = &g_terminal.screen[g_terminal.cursor_y];
    for (int x = 0; x < TERM_COLS; x++) {
        line->cells[x].ch = ' ';
        line->cells[x].fg = TERM_FG;
        line->cells[x].bg = TERM_BG;
    }

    // Draw prompt
    for (int i = 0; i < g_terminal.prompt_len; i++) {
        line->cells[i].ch = g_terminal.prompt[i];
        line->cells[i].fg = TERM_ACCENT;
        line->cells[i].bg = TERM_BG;
    }

    line->length = g_terminal.prompt_len;
    line->dirty = 1;

    // Reset input
    g_terminal.input_len = 0;
    g_terminal.input_pos = 0;
    g_terminal.cursor_x = g_terminal.prompt_len;
}

// ============================================================================
// Built-in Commands
// ============================================================================

int terminal_exec_command(const char* cmd) {
    char argv[16][TERM_MAX_COMMAND_LEN];
    char* argv_ptrs[16];
    for (int i = 0; i < 16; i++) argv_ptrs[i] = argv[i];

    int argc = terminal_parse_args(cmd, argv_ptrs, 16);
    if (argc == 0) return 0;

    struct term_command* tc = terminal_find_command(argv_ptrs[0]);
    if (tc) {
        tc->func(argc, argv_ptrs);
        return 0;
    }

    terminal_write_string("command not found: ");
    terminal_write_string(argv_ptrs[0]);
    terminal_write_string("\n");
    terminal_write_string("Type 'help' for available commands.\n");
    return -1;
}

int terminal_parse_args(const char* cmdline, char* argv[], int max_args) {
    int argc = 0;
    const char* p = cmdline;

    while (*p && argc < max_args) {
        // Skip whitespace
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;

        // Handle quotes
        char* dest = argv[argc];
        int in_quotes = 0;
        char quote_char = 0;

        if (*p == '"' || *p == '\'') {
            in_quotes = 1;
            quote_char = *p++;
        }

        while (*p && argc < max_args) {
            if (in_quotes) {
                if (*p == quote_char) {
                    p++;
                    break;
                }
            } else {
                if (*p == ' ' || *p == '\t') break;
            }
            *dest++ = *p++;
        }
        *dest = '\0';
        argc++;
    }

    return argc;
}

void terminal_register_command(const char* name, const char* description, term_cmd_func_t func) {
    if (g_term_command_count >= 32) return;

    struct term_command* tc = &g_term_commands[g_term_command_count++];
    tc->name = name;
    tc->description = description;
    tc->func = func;
}

struct term_command* terminal_find_command(const char* name) {
    for (int i = 0; i < g_term_command_count; i++) {
        if (strcmp(g_term_commands[i].name, name) == 0) {
            return &g_term_commands[i];
        }
    }
    return NULL;
}

// ============================================================================
// Command Implementations
// ============================================================================

void term_cmd_help(int argc, char* argv[]) {
    (void)argc; (void)argv;
    terminal_write_string("\nAvailable commands:\n\n");

    // Group commands
    const char* categories[] = {
        "System", "Files", "Window/Shell", "Wallpaper", "Info"
    };

    for (int cat = 0; cat < 5; cat++) {
        terminal_write_string("  ");
        terminal_write_string(categories[cat]);
        terminal_write_string(":\n");

        for (int i = 0; i < g_term_command_count; i++) {
            // Simple categorization by name prefix
            int show = 0;
            if (cat == 0 && (strncmp(g_term_commands[i].name, "reboot", 6) == 0 ||
                             strncmp(g_term_commands[i].name, "shutdown", 8) == 0 ||
                             strncmp(g_term_commands[i].name, "version", 7) == 0 ||
                             strncmp(g_term_commands[i].name, "uptime", 6) == 0 ||
                             strncmp(g_term_commands[i].name, "meminfo", 7) == 0 ||
                             strncmp(g_term_commands[i].name, "help", 4) == 0 ||
                             strncmp(g_term_commands[i].name, "clear", 5) == 0 ||
                             strncmp(g_term_commands[i].name, "echo", 4) == 0 ||
                             strncmp(g_term_commands[i].name, "theme", 5) == 0)) show = 1;
            if (cat == 1 && (strncmp(g_term_commands[i].name, "ls", 2) == 0 ||
                             strncmp(g_term_commands[i].name, "cd", 2) == 0 ||
                             strncmp(g_term_commands[i].name, "pwd", 3) == 0 ||
                             strncmp(g_term_commands[i].name, "mkdir", 5) == 0 ||
                             strncmp(g_term_commands[i].name, "cat", 3) == 0 ||
                             strncmp(g_term_commands[i].name, "rm", 2) == 0)) show = 1;
            if (cat == 2 && (strncmp(g_term_commands[i].name, "ps", 2) == 0 ||
                             strncmp(g_term_commands[i].name, "kill", 4) == 0 ||
                             strncmp(g_term_commands[i].name, "focus", 5) == 0 ||
                             strncmp(g_term_commands[i].name, "overview", 8) == 0)) show = 1;
            if (cat == 3 && strncmp(g_term_commands[i].name, "wallpaper", 9) == 0) show = 1;
            if (cat == 4 && (strncmp(g_term_commands[i].name, "orbitfetch", 10) == 0)) show = 1;

            if (show) {
                terminal_write_string("    ");
                terminal_write_string(g_term_commands[i].name);
                int pad = 16 - strlen(g_term_commands[i].name);
                for (int p = 0; p < pad; p++) terminal_write_string(" ");
                terminal_write_string(g_term_commands[i].description);
                terminal_write_string("\n");
            }
        }
        terminal_write_string("\n");
    }

    terminal_write_string("Shortcuts:\n");
    terminal_write_string("  Ctrl+C       Clear input / Cancel\n");
    terminal_write_string("  Ctrl+L       Clear screen\n");
    terminal_write_string("  Ctrl+K       Clear to end of screen\n");
    terminal_write_string("  Ctrl+U       Clear line\n");
    terminal_write_string("  Ctrl+W       Delete word back\n");
    terminal_write_string("  Tab          Auto-complete\n");
    terminal_write_string("  Up/Down      Command history\n");
    terminal_write_string("  Ctrl+Up/Down Scrollback\n");
    terminal_write_string("  Super+Return App launcher\n");
    terminal_write_string("  Super+Space  Spotlight search\n");
    terminal_write_string("  Super+C      Control Center\n");
    terminal_write_string("  Super+Tab    Window overview\n");
    terminal_write_string("  F2           New terminal\n\n");
}

void term_cmd_clear(int argc, char* argv[]) {
    (void)argc; (void)argv;
    terminal_clear();
}

void term_cmd_echo(int argc, char* argv[]) {
    for (int i = 1; i < argc; i++) {
        terminal_write_string(argv[i]);
        if (i < argc - 1) terminal_write_string(" ");
    }
    terminal_write_string("\n");
}

void term_cmd_orbitfetch(int argc, char* argv[]) {
    (void)argc; (void)argv;

    terminal_write_string("\n");
    terminal_write_string("        ▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄\n");
    terminal_write_string("       █ OrbitOS                              █\n");
    terminal_write_string("       █  Floating Desktop Shell              █\n");
    terminal_write_string("       █▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀█\n");
    terminal_write_string("       █                                      █\n");

    u64 total_mem = pmm_get_total_memory();
    u64 free_mem = pmm_get_free_memory();
    u64 used_mem = total_mem - free_mem;

    char buf[128];
    snprintf(buf, sizeof(buf), "       █  OS: OrbitOS Milestone 4             █\n");
    terminal_write_string(buf);
    snprintf(buf, sizeof(buf), "       █  Kernel: x86_64 Freestanding         █\n");
    terminal_write_string(buf);
    snprintf(buf, sizeof(buf), "       █  Memory: %llu MB / %llu MB           █\n", used_mem / (1024*1024), total_mem / (1024*1024));
    terminal_write_string(buf);
    snprintf(buf, sizeof(buf), "       █  Uptime: %llu seconds                █\n", timer_get_ticks() / 1000);
    terminal_write_string(buf);
    snprintf(buf, sizeof(buf), "       █  Shell: OrbitTerm                    █\n");
    terminal_write_string(buf);
    snprintf(buf, sizeof(buf), "       █  Wallpaper: %s               █\n", wallpaper_get_current()->name);
    terminal_write_string(buf);
    terminal_write_string("       █                                      █\n");
    terminal_write_string("       █▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄█\n\n");
}

void term_cmd_theme(int argc, char* argv[]) {
    if (argc < 2) {
        terminal_write_string("Usage: theme <accent|background> <value>\n");
        terminal_write_string("  Accents: emerald, cyan, amber, violet, rose\n");
        return;
    }

    if (strcmp(argv[1], "accent") == 0 && argc >= 3) {
        color_t accent = 0xFF10B981;  // emerald default
        if (strcmp(argv[2], "cyan") == 0) accent = 0xFF06B6D4;
        else if (strcmp(argv[2], "amber") == 0) accent = 0xFFF59E0B;
        else if (strcmp(argv[2], "violet") == 0) accent = 0xFF8B5CF6;
        else if (strcmp(argv[2], "rose") == 0) accent = 0xFFF43F5E;

        // Update shell accent across all dock items
        for (int i = 0; i < g_shell.dock_count; i++) {
            // Update dock items to use new accent (only terminal for now, or all if we want)
            // For now, update terminal and control center
            if (strcmp(g_shell.dock[i].exec_name, "orbitterm") == 0) {
                g_shell.dock[i].accent_color = accent;
            }
        }

        // Update terminal window accent
        if (g_terminal.window) {
            g_terminal.window->accent_color = accent;
        }

        // Update shell global accent for new windows
        // This will apply to newly created windows
        shell_set_accent(accent);

        terminal_write_string("Accent color updated across shell\n");
    } else {
        terminal_write_string("Unknown theme option\n");
    }
}

void term_cmd_wallpaper(int argc, char* argv[]) {
    if (argc < 2) {
        wallpaper_cmd_current(argc, argv);
        return;
    }

    if (strcmp(argv[1], "list") == 0) {
        wallpaper_cmd_list(argc, argv);
    } else if (strcmp(argv[1], "next") == 0) {
        wallpaper_cmd_next(argc, argv);
    } else if (strcmp(argv[1], "prev") == 0) {
        wallpaper_cmd_prev(argc, argv);
    } else if (strcmp(argv[1], "set") == 0) {
        wallpaper_cmd_set(argc, argv);
    } else {
        terminal_write_string("Usage: wallpaper [list|next|prev|set <index>]\n");
    }
}

void term_cmd_ls(int argc, char* argv[]) {
    vfs_cmd_ls(argc, argv);
}

void term_cmd_cd(int argc, char* argv[]) {
    vfs_cmd_cd(argc, argv);
    terminal_update_prompt();  // Update prompt with new CWD
}

void term_cmd_pwd(int argc, char* argv[]) {
    vfs_cmd_pwd(argc, argv);
}

void term_cmd_mkdir(int argc, char* argv[]) {
    vfs_cmd_mkdir(argc, argv);
}

void term_cmd_cat(int argc, char* argv[]) {
    vfs_cmd_cat(argc, argv);
}

void term_cmd_rm(int argc, char* argv[]) {
    vfs_cmd_rm(argc, argv);
}

void term_cmd_ps(int argc, char* argv[]) {
    (void)argc; (void)argv;
    struct window* windows[32];
    int count = window_get_all(windows, 32);
    terminal_write_string("PID    NAME              STATE\n");
    for (int i = 0; i < count; i++) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%-6d %-16s %s\n", windows[i]->id, windows[i]->title,
            windows[i]->minimized ? "Minimized" : (windows[i]->maximized ? "Maximized" : "Normal"));
        terminal_write_string(buf);
    }
}

void term_cmd_kill(int argc, char* argv[]) {
    if (argc < 2) {
        terminal_write_string("Usage: kill <window_id>\n");
        return;
    }
    int id = atoi(argv[1]);
    struct window* win = window_find(id);
    if (win) {
        window_close(win);
        terminal_write_string("Window closed\n");
    } else {
        terminal_write_string("No such window\n");
    }
}

void term_cmd_reboot(int argc, char* argv[]) {
    (void)argc; (void)argv;
    terminal_write_string("Rebooting...\n");
    // Would trigger reboot
    asm volatile("cli; hlt");
}

void term_cmd_shutdown(int argc, char* argv[]) {
    (void)argc; (void)argv;
    terminal_write_string("Shutting down...\n");
    asm volatile("cli; hlt");
}

void term_cmd_version(int argc, char* argv[]) {
    (void)argc; (void)argv;
    terminal_write_string("OrbitOS Milestone 4\n");
    terminal_write_string("Build: 2026-12-07\n");
    terminal_write_string("Arch: x86_64\n");
}

void term_cmd_uptime(int argc, char* argv[]) {
    (void)argc; (void)argv;
    u64 ticks = timer_get_ticks();
    u64 seconds = ticks / 1000;
    u64 hours = seconds / 3600;
    u64 minutes = (seconds % 3600) / 60;
    u64 secs = seconds % 60;
    char buf[64];
    snprintf(buf, sizeof(buf), "Uptime: %lluh %llum %llus\n", hours, minutes, secs);
    terminal_write_string(buf);
}

void term_cmd_meminfo(int argc, char* argv[]) {
    (void)argc; (void)argv;
    u64 total = pmm_get_total_memory();
    u64 free = pmm_get_free_memory();
    u64 used = total - free;
    terminal_write_string("Memory Information:\n");
    char buf[64];
    snprintf(buf, sizeof(buf), "  Total: %llu MB\n", total / (1024*1024));
    terminal_write_string(buf);
    snprintf(buf, sizeof(buf), "  Used:  %llu MB\n", used / (1024*1024));
    terminal_write_string(buf);
    snprintf(buf, sizeof(buf), "  Free:  %llu MB\n", free / (1024*1024));
    terminal_write_string(buf);
}

// ============================================================================
// Utility
// ============================================================================

void terminal_bell(void) {
    g_terminal.bell_pending = 1;
    // Could play sound
}

void terminal_set_title(const char* title) {
    if (g_terminal.window) {
        strncpy(g_terminal.window->title, title, sizeof(g_terminal.window->title) - 1);
    }
}

void terminal_resize(int cols, int rows) {
    // Would need to reallocate buffers
    (void)cols; (void)rows;
}

void terminal_shutdown(void) {
    g_terminal.running = 0;
    if (g_terminal.window) {
        window_close(g_terminal.window);
        g_terminal.window = NULL;
    }
    shell_dock_set_running("orbitterm", 0, -1);
}

// Register all built-in commands
void terminal_register_builtins(void) {
    terminal_register_command("help", "Show this help", term_cmd_help);
    terminal_register_command("clear", "Clear screen", term_cmd_clear);
    terminal_register_command("echo", "Print arguments", term_cmd_echo);
    terminal_register_command("orbitfetch", "Show system info", term_cmd_orbitfetch);
    terminal_register_command("theme", "Change theme", term_cmd_theme);
    terminal_register_command("wallpaper", "Wallpaper control", term_cmd_wallpaper);
    terminal_register_command("ls", "List directory", term_cmd_ls);
    terminal_register_command("cd", "Change directory", term_cmd_cd);
    terminal_register_command("pwd", "Print working directory", term_cmd_pwd);
    terminal_register_command("mkdir", "Create directory", term_cmd_mkdir);
    terminal_register_command("cat", "Show file contents", term_cmd_cat);
    terminal_register_command("rm", "Remove file", term_cmd_rm);
    terminal_register_command("ps", "List windows", term_cmd_ps);
    terminal_register_command("kill", "Close window", term_cmd_kill);
    terminal_register_command("reboot", "Reboot system", term_cmd_reboot);
    terminal_register_command("shutdown", "Shutdown system", term_cmd_shutdown);
    terminal_register_command("version", "Show version", term_cmd_version);
    terminal_register_command("uptime", "Show uptime", term_cmd_uptime);
    terminal_register_command("meminfo", "Show memory info", term_cmd_meminfo);
}