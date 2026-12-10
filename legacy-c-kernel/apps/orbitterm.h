/*
 * OrbitOS Terminal Application (OrbitTerm)
 * Floating terminal with glass UI, command history, tab completion
 */

#ifndef ORBITTERM_H
#define ORBITTERM_H

#include <stdint.h>
#include "kernel.h"
#include "window.h"
#include "vfs.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Terminal Configuration
// ============================================================================

#define TERM_ROWS               30
#define TERM_COLS               100
#define TERM_HISTORY_SIZE       1000
#define TERM_SCROLLBACK_LINES   500
#define TERM_MAX_COMMAND_LEN    256
#define TERM_HISTORY_COUNT      50
#define TERM_TAB_COMPLETIONS    16

// Terminal colors (OrbitOS design tokens)
#define TERM_BG                 0xFF070B0E
#define TERM_FG                 0xFFE2E8F0
#define TERM_CURSOR             0xFF10B981
#define TERM_CURSOR_BG          0xFF10B981
#define TERM_SELECTION          0x4010B981
#define TERM_ACCENT             0xFF10B981
#define TERM_MUTED              0xFF64748B
#define TERM_WARNING            0xFFF59E0B
#define TERM_ERROR              0xFFEF4444
#define TERM_SUCCESS            0xFF10B981
#define TERM_BORDER             0xFF1E293B
#define TERM_GLASS_BG           0xE0070B0E

// ============================================================================
// Terminal State
// ============================================================================

struct term_cell {
    char ch;
    color_t fg;
    color_t bg;
    uint8_t flags;  // bold, underline, etc.
};

struct term_line {
    struct term_cell cells[TERM_COLS];
    int length;
    int dirty;
};

struct terminal {
    struct window* window;

    // Screen buffer
    struct term_line screen[TERM_ROWS];
    struct term_line scrollback[TERM_SCROLLBACK_LINES];
    int scrollback_count;
    int scrollback_pos;  // 0 = current screen, >0 = scrolled up

    // Cursor
    int cursor_x, cursor_y;
    int cursor_visible;
    u64 cursor_blink_timer;
    int cursor_blink_state;

    // Input line
    char input_buffer[TERM_MAX_COMMAND_LEN];
    int input_len;
    int input_pos;  // Cursor position in input

    // Command history
    char history[TERM_HISTORY_COUNT][TERM_MAX_COMMAND_LEN];
    int history_count;
    int history_pos;  // Current position in history (-1 = current input)

    // Tab completion
    char completions[TERM_TAB_COMPLETIONS][TERM_MAX_COMMAND_LEN];
    int completion_count;
    int completion_index;
    char completion_prefix[TERM_MAX_COMMAND_LEN];

    // Prompt
    char prompt[64];
    int prompt_len;

    // State
    int running;
    int scroll_enabled;
    int bell_pending;

    // Font metrics
    int char_width;
    int char_height;
    int line_height;

    // Selection
    int select_active;
    int select_start_x, select_start_y;
    int select_end_x, select_end_y;
};

// ============================================================================
// Global State
// ============================================================================

extern struct terminal g_terminal;

// ============================================================================
// Core Functions
// ============================================================================

// Initialize terminal (creates window and sets up state)
int terminal_init(void);

// Main terminal loop (call each frame)
void terminal_update(u32 dt_ms);

// Render terminal to window
void terminal_render(void);

// Handle input
void terminal_handle_key(int keycode, int pressed, int shift, int ctrl, int alt, int super);
void terminal_handle_text(const char* text);

// Terminal output functions
void terminal_write(const char* str, int len);
void terminal_write_string(const char* str);
void terminal_putchar(char c);
void terminal_newline(void);
void terminal_backspace(void);

// Scrollback
void terminal_scroll_up(int lines);
void terminal_scroll_down(int lines);
void terminal_scroll_to_top(void);
void terminal_scroll_to_bottom(void);

// Cursor
void terminal_move_cursor(int x, int y);
void terminal_hide_cursor(void);
void terminal_show_cursor(void);

// Clear
void terminal_clear(void);
void terminal_clear_line(int y);
void terminal_clear_to_end_of_line(void);
void terminal_clear_to_end_of_screen(void);

// History
void terminal_add_to_history(const char* cmd);
void terminal_history_up(void);
void terminal_history_down(void);

// Tab completion
void terminal_tab_complete(void);
void terminal_apply_completion(void);
void terminal_show_completions(void);

// Display helpers
void terminal_update_cursor_display(void);
void terminal_update_input_display(void);
void terminal_register_builtins(void);

// Prompt
void terminal_update_prompt(void);
void terminal_draw_prompt(void);

// Built-in commands
int terminal_exec_command(const char* cmd);
int terminal_exec_builtin(const char* cmd, int argc, char* argv[]);

// Command handlers
void term_cmd_help(int argc, char* argv[]);
void term_cmd_clear(int argc, char* argv[]);
void term_cmd_echo(int argc, char* argv[]);
void term_cmd_orbitfetch(int argc, char* argv[]);
void term_cmd_theme(int argc, char* argv[]);
void term_cmd_wallpaper(int argc, char* argv[]);
void term_cmd_ls(int argc, char* argv[]);
void term_cmd_cd(int argc, char* argv[]);
void term_cmd_pwd(int argc, char* argv[]);
void term_cmd_mkdir(int argc, char* argv[]);
void term_cmd_cat(int argc, char* argv[]);
void term_cmd_rm(int argc, char* argv[]);
void term_cmd_ps(int argc, char* argv[]);
void term_cmd_kill(int argc, char* argv[]);
void term_cmd_reboot(int argc, char* argv[]);
void term_cmd_shutdown(int argc, char* argv[]);
void term_cmd_version(int argc, char* argv[]);
void term_cmd_uptime(int argc, char* argv[]);
void term_cmd_meminfo(int argc, char* argv[]);

// Utility
void terminal_bell(void);
void terminal_set_title(const char* title);
void terminal_resize(int cols, int rows);
void terminal_shutdown(void);

// ============================================================================
// Command Registration
// ============================================================================

typedef void (*term_cmd_func_t)(int argc, char* argv[]);

struct term_command {
    const char* name;
    const char* description;
    term_cmd_func_t func;
};

extern struct term_command g_term_commands[];
extern int g_term_command_count;

// Register a command
void terminal_register_command(const char* name, const char* description, term_cmd_func_t func);

// Find command by name
struct term_command* terminal_find_command(const char* name);

// ============================================================================
// Parsing
// ============================================================================

// Parse command line into argc/argv
int terminal_parse_args(const char* cmdline, char* argv[], int max_args);

#ifdef __cplusplus
}
#endif

#endif // ORBITTERM_H