/*
 * OrbitOS PS/2 Keyboard Driver Implementation
 * Scancode Set 2, extended keys, modifier tracking, ring buffer
 */

#include "keyboard.h"
#include "serial.h"
#include "interrupt.h"
#include "kernel.h"
#include "string.h"

// ============================================================================
// I/O Port Access
// ============================================================================

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t val;
    __asm__ volatile ("inb %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

static inline void io_wait(void) {
    __asm__ volatile ("outb %%al, $0x80" : : "a"(0));
}

// ============================================================================
// PS/2 Controller Ports
// ============================================================================

#define PS2_DATA_PORT   0x60
#define PS2_CMD_PORT    0x64
#define PS2_STATUS_PORT 0x64

#define PS2_CMD_READ_CONFIG   0x20
#define PS2_CMD_WRITE_CONFIG  0x60
#define PS2_CMD_DISABLE_PORT2 0xA7
#define PS2_CMD_ENABLE_PORT2  0xA8
#define PS2_CMD_TEST_PORT2    0xA9
#define PS2_CMD_WRITE_PORT2   0xD4

#define PS2_CONFIG_INT1       0x01  // Port 1 interrupt enable
#define PS2_CONFIG_INT2       0x02  // Port 2 interrupt enable
#define PS2_CONFIG_SYS_FLAG   0x04  // System flag (POST)
#define PS2_CONFIG_DISABLE1   0x10  // Port 1 disable
#define PS2_CONFIG_DISABLE2   0x20  // Port 2 disable
#define PS2_CONFIG_TRANSLATE  0x40  // Translation mode

// Keyboard commands
#define KBD_CMD_SET_LEDS      0xED
#define KBD_CMD_ECHO          0xEE
#define KBD_CMD_SET_SCANCODE  0xF0
#define KBD_CMD_IDENTIFY      0xF2
#define KBD_CMD_SET_RATE      0xF3
#define KBD_CMD_ENABLE        0xF4
#define KBD_CMD_DISABLE       0xF5
#define KBD_CMD_RESET         0xFF

// Keyboard responses
#define KBD_ACK               0xFA
#define KBD_RESEND            0xFE
#define KBD_BAT_PASSED        0xAA
#define KBD_BAT_FAILED        0xFC

// ============================================================================
// Global State
// ============================================================================

struct keyboard_state g_kbd_state = {0};

// Scancode Set 2 to ASCII mapping (US layout)
// Index by make code (0x00-0x7F for non-extended, 0xE0XX for extended)
// We'll use a lookup table for common keys

static const char scancode_ascii[128] = {
    // 0x00 - 0x0F
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    // 0x10 - 0x1F
    0, 0, 0, 0, 0, 'q', '1', 0, 0, 0, 0, 'z', 's', 'a', 'w', '2',
    // 0x20 - 0x2F
    0, 'c', 'x', 'd', 'e', '4', '3', 0, 0, ' ', 'v', 'f', 't', 'r', '5', 0,
    // 0x30 - 0x3F
    0, 'n', 'b', 'h', 'g', 'y', '6', 0, 0, 0, 'm', 'j', 'u', '7', '8', 0,
    // 0x40 - 0x4F
    0, ',', 'k', 'i', 'o', '0', '9', 0, 0, '.', '/', 'l', ';', 'p', '-', 0,
    // 0x50 - 0x5F
    0, 0, '\'', 0, '[', '=', 0, 0, 0, 0, ']', 0, '\\', 0, 0, 0,
    // 0x60 - 0x6F
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    // 0x70 - 0x7F
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

static const char scancode_ascii_shift[128] = {
    // 0x00 - 0x0F
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    // 0x10 - 0x1F
    0, 0, 0, 0, 0, 'Q', '!', 0, 0, 0, 0, 'Z', 'S', 'A', 'W', '@',
    // 0x20 - 0x2F
    0, 'C', 'X', 'D', 'E', '$', '#', 0, 0, ' ', 'V', 'F', 'T', 'R', '%', 0,
    // 0x30 - 0x3F
    0, 'N', 'B', 'H', 'G', 'Y', '^', 0, 0, 0, 'M', 'J', 'U', '&', '*', 0,
    // 0x40 - 0x4F
    0, '<', 'K', 'I', 'O', ')', '(', 0, 0, '>', '?', 'L', ':', 'P', '_', 0,
    // 0x50 - 0x5F
    0, 0, '"', 0, '{', '+', 0, 0, 0, 0, '}', 0, '|', 0, 0, 0,
    // 0x60 - 0x6F
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    // 0x70 - 0x7F
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

// Extended scancode (E0 prefix) ASCII mapping
static const struct {
    u16 scancode;
    char ascii;
    char ascii_shift;
} extended_keys[] = {
    {0xE075, 0, 0},  // Up
    {0xE072, 0, 0},  // Down
    {0xE06B, 0, 0},  // Left
    {0xE074, 0, 0},  // Right
    {0xE071, 0, 0},  // Delete
    {0xE06C, 0, 0},  // Home
    {0xE069, 0, 0},  // End
    {0xE07D, 0, 0},  // Page Up
    {0xE07A, 0, 0},  // Page Down
    {0xE070, 0, 0},  // Insert
    {0xE014, 0, 0},  // Right Ctrl
    {0xE011, 0, 0},  // Right Alt
    {0, 0, 0}
};

// ============================================================================
// Keyboard Controller Communication
// ============================================================================

static int ps2_wait_input(void) {
    for (int i = 0; i < 10000; i++) {
        if (!(inb(PS2_STATUS_PORT) & 0x02)) return 0;  // Input buffer empty
        io_wait();
    }
    return -1;
}

static int ps2_wait_output(void) {
    for (int i = 0; i < 10000; i++) {
        if (inb(PS2_STATUS_PORT) & 0x01) return 0;  // Output buffer full
        io_wait();
    }
    return -1;
}

static void ps2_write_cmd(uint8_t cmd) {
    ps2_wait_input();
    outb(PS2_CMD_PORT, cmd);
}

static void ps2_write_data(uint8_t data) {
    ps2_wait_input();
    outb(PS2_DATA_PORT, data);
}

static uint8_t ps2_read_data(void) {
    ps2_wait_output();
    return inb(PS2_DATA_PORT);
}

// Send command to keyboard (port 1)
static int kbd_send_cmd(uint8_t cmd) {
    ps2_write_cmd(0xD4);  // Next byte to port 2 (keyboard)
    ps2_write_data(cmd);
    // Wait for ACK
    for (int i = 0; i < 1000; i++) {
        uint8_t resp = ps2_read_data();
        if (resp == KBD_ACK) return 0;
        if (resp == KBD_RESEND) return -1;
    }
    return -1;
}

// ============================================================================
// Keyboard Initialization
// ============================================================================

void keyboard_init(void) {
    memset(&g_kbd_state, 0, sizeof(g_kbd_state));

    // Disable both PS/2 ports
    ps2_write_cmd(PS2_CMD_DISABLE_PORT2);  // Disable port 2 (mouse)
    ps2_write_cmd(0xAD);                   // Disable port 1 (keyboard)

    // Flush output buffer
    while (inb(PS2_STATUS_PORT) & 0x01) {
        inb(PS2_DATA_PORT);
    }

    // Set scancode set 2
    kbd_send_cmd(KBD_CMD_SET_SCANCODE);
    ps2_write_data(0x02);  // Set 2
    uint8_t ack = ps2_read_data();  // Should be ACK
    (void)ack;

    // Enable keyboard
    kbd_send_cmd(KBD_CMD_ENABLE);

    // Enable port 1 interrupt
    ps2_write_cmd(PS2_CMD_READ_CONFIG);
    uint8_t config = ps2_read_data();
    config |= PS2_CONFIG_INT1;
    config &= ~PS2_CONFIG_TRANSLATE;  // Disable translation (we want raw set 2)
    ps2_write_cmd(PS2_CMD_WRITE_CONFIG);
    ps2_write_data(config);

    // Register IRQ1 handler
    irq_register_handler(1, irq_keyboard);

    // Unmask keyboard IRQ
    pic_clear_mask(1);

    serial_puts("PS/2 Keyboard: Initialized (Scancode Set 2)\n");
}

// ============================================================================
// Scancode Processing
// ============================================================================

void keyboard_process_scancode(u8 scancode) {
    // Handle prefixes
    if (scancode == 0xE0) {
        g_kbd_state.extended = 1;
        return;
    }

    if (scancode == 0xF0) {
        g_kbd_state.released = 1;
        return;
    }

    // Build full scancode
    u16 full_scancode = scancode;
    if (g_kbd_state.extended) {
        full_scancode |= 0xE000;
    }

    // Determine if pressed or released
    u8 pressed = g_kbd_state.released ? 0 : 1;

    // Update modifier state
    switch (full_scancode) {
        case KEY_LSHIFT:
        case KEY_RSHIFT:
            if (pressed) g_kbd_state.modifiers |= MOD_SHIFT;
            else g_kbd_state.modifiers &= ~MOD_SHIFT;
            break;
        case KEY_LCTRL:
        case 0xE014:  // Right Ctrl
            if (pressed) g_kbd_state.modifiers |= MOD_CTRL;
            else g_kbd_state.modifiers &= ~MOD_CTRL;
            break;
        case KEY_LALT:
        case 0xE011:  // Right Alt
            if (pressed) g_kbd_state.modifiers |= MOD_ALT;
            else g_kbd_state.modifiers &= ~MOD_ALT;
            break;
        case KEY_CAPS:
            if (pressed) g_kbd_state.modifiers ^= MOD_CAPS;
            break;
    }

    // Convert to ASCII
    char ascii = 0;
    if (pressed) {
        if (full_scancode & 0xE000) {
            // Extended key
            for (int i = 0; extended_keys[i].scancode; i++) {
                if (extended_keys[i].scancode == full_scancode) {
                    ascii = (g_kbd_state.modifiers & MOD_SHIFT) ?
                        extended_keys[i].ascii_shift : extended_keys[i].ascii;
                    break;
                }
            }
        } else if (full_scancode < 128) {
            ascii = (g_kbd_state.modifiers & MOD_SHIFT) ?
                scancode_ascii_shift[full_scancode] : scancode_ascii[full_scancode];
        }
    }

    // Create key event
    struct key_event event = {
        .scancode = full_scancode,
        .pressed = pressed,
        .modifiers = g_kbd_state.modifiers,
        .ascii = ascii
    };

    // Push to ring buffer
    if (g_kbd_state.count < KEY_BUFFER_SIZE) {
        g_kbd_state.buffer[g_kbd_state.head] = event;
        g_kbd_state.head = (g_kbd_state.head + 1) % KEY_BUFFER_SIZE;
        g_kbd_state.count++;
    }

    // Reset prefix state
    g_kbd_state.extended = 0;
    g_kbd_state.released = 0;
}

// ============================================================================
// Event Buffer Access
// ============================================================================

int keyboard_get_event(struct key_event* out) {
    if (g_kbd_state.count == 0) return 0;

    *out = g_kbd_state.buffer[g_kbd_state.tail];
    g_kbd_state.tail = (g_kbd_state.tail + 1) % KEY_BUFFER_SIZE;
    g_kbd_state.count--;
    return 1;
}

int keyboard_peek_event(struct key_event* out) {
    if (g_kbd_state.count == 0) return 0;

    *out = g_kbd_state.buffer[g_kbd_state.tail];
    return 1;
}

void keyboard_clear_buffer(void) {
    g_kbd_state.head = 0;
    g_kbd_state.tail = 0;
    g_kbd_state.count = 0;
}

// ============================================================================
// Scancode to ASCII
// ============================================================================

char scancode_to_ascii(u16 scancode, u8 modifiers) {
    if (scancode & 0xE000) {
        for (int i = 0; extended_keys[i].scancode; i++) {
            if (extended_keys[i].scancode == scancode) {
                return (modifiers & MOD_SHIFT) ?
                    extended_keys[i].ascii_shift : extended_keys[i].ascii;
            }
        }
        return 0;
    }

    if (scancode < 128) {
        return (modifiers & MOD_SHIFT) ?
            scancode_ascii_shift[scancode] : scancode_ascii[scancode];
    }
    return 0;
}

// ============================================================================
// Key Name (for debugging)
// ============================================================================

const char* key_name(u16 scancode) {
    static const struct { u16 code; const char* name; } names[] = {
        {KEY_A, "A"}, {KEY_B, "B"}, {KEY_C, "C"}, {KEY_D, "D"}, {KEY_E, "E"},
        {KEY_F, "F"}, {KEY_G, "G"}, {KEY_H, "H"}, {KEY_I, "I"}, {KEY_J, "J"},
        {KEY_K, "K"}, {KEY_L, "L"}, {KEY_M, "M"}, {KEY_N, "N"}, {KEY_O, "O"},
        {KEY_P, "P"}, {KEY_Q, "Q"}, {KEY_R, "R"}, {KEY_S, "S"}, {KEY_T, "T"},
        {KEY_U, "U"}, {KEY_V, "V"}, {KEY_W, "W"}, {KEY_X, "X"}, {KEY_Y, "Y"},
        {KEY_Z, "Z"},
        {KEY_0, "0"}, {KEY_1, "1"}, {KEY_2, "2"}, {KEY_3, "3"}, {KEY_4, "4"},
        {KEY_5, "5"}, {KEY_6, "6"}, {KEY_7, "7"}, {KEY_8, "8"}, {KEY_9, "9"},
        {KEY_F1, "F1"}, {KEY_F2, "F2"}, {KEY_F3, "F3"}, {KEY_F4, "F4"},
        {KEY_F5, "F5"}, {KEY_F6, "F6"}, {KEY_F7, "F7"}, {KEY_F8, "F8"},
        {KEY_F9, "F9"}, {KEY_F10, "F10"}, {KEY_F11, "F11"}, {KEY_F12, "F12"},
        {KEY_ESC, "Esc"}, {KEY_TAB, "Tab"}, {KEY_CAPS, "CapsLock"},
        {KEY_LSHIFT, "LShift"}, {KEY_RSHIFT, "RShift"},
        {KEY_LCTRL, "LCtrl"}, {0xE014, "RCtrl"},
        {KEY_LALT, "LAlt"}, {0xE011, "RAlt"},
        {KEY_SPACE, "Space"}, {KEY_ENTER, "Enter"},
        {KEY_BACKSPACE, "Backspace"}, {KEY_DELETE, "Delete"},
        {KEY_UP, "Up"}, {KEY_DOWN, "Down"}, {KEY_LEFT, "Left"}, {KEY_RIGHT, "Right"},
        {KEY_HOME, "Home"}, {KEY_END, "End"}, {KEY_PAGEUP, "PgUp"}, {KEY_PAGEDOWN, "PgDn"},
        {KEY_INSERT, "Insert"},
        {KEY_MINUS, "-"}, {KEY_EQUAL, "="}, {KEY_LBRACKET, "["}, {KEY_RBRACKET, "]"},
        {KEY_BACKSLASH, "\\"}, {KEY_SEMICOLON, ";"}, {KEY_QUOTE, "'"}, {KEY_GRAVE, "`"},
        {KEY_COMMA, ","}, {KEY_PERIOD, "."}, {KEY_SLASH, "/"},
        {0, NULL}
    };

    for (int i = 0; names[i].name; i++) {
        if (names[i].code == scancode) return names[i].name;
    }
    return "Unknown";
}