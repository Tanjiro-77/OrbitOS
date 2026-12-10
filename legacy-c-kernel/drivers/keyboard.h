/*
 * OrbitOS PS/2 Keyboard Driver
 * Scancode Set 2, key events with modifiers
 */

#ifndef KEYBOARD_H
#define KEYBOARD_H

#include <stdint.h>
#include "kernel.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Key Codes (Scancode Set 2 make codes)
// ============================================================================

#define KEY_UNKNOWN     0

// Letters
#define KEY_A           0x1C
#define KEY_B           0x32
#define KEY_C           0x21
#define KEY_D           0x23
#define KEY_E           0x24
#define KEY_F           0x2B
#define KEY_G           0x34
#define KEY_H           0x33
#define KEY_I           0x43
#define KEY_J           0x3B
#define KEY_K           0x42
#define KEY_L           0x4B
#define KEY_M           0x3A
#define KEY_N           0x31
#define KEY_O           0x44
#define KEY_P           0x4D
#define KEY_Q           0x15
#define KEY_R           0x2D
#define KEY_S           0x1B
#define KEY_T           0x2C
#define KEY_U           0x3C
#define KEY_V           0x2A
#define KEY_W           0x1D
#define KEY_X           0x22
#define KEY_Y           0x35
#define KEY_Z           0x1A

// Numbers
#define KEY_0           0x45
#define KEY_1           0x16
#define KEY_2           0x1E
#define KEY_3           0x26
#define KEY_4           0x25
#define KEY_5           0x2E
#define KEY_6           0x36
#define KEY_7           0x3D
#define KEY_8           0x3E
#define KEY_9           0x46

// Function keys
#define KEY_F1          0x05
#define KEY_F2          0x06
#define KEY_F3          0x04
#define KEY_F4          0x0C
#define KEY_F5          0x03
#define KEY_F6          0x0B
#define KEY_F7          0x83
#define KEY_F8          0x0A
#define KEY_F9          0x01
#define KEY_F10         0x09
#define KEY_F11         0x78
#define KEY_F12         0x07

// Special keys
#define KEY_ESC         0x76
#define KEY_TAB         0x0D
#define KEY_CAPS        0x58
#define KEY_LSHIFT      0x12
#define KEY_RSHIFT      0x59
#define KEY_LCTRL       0x14
#define KEY_RCTRL       0xE014  // Extended
#define KEY_LALT        0x11
#define KEY_RALT        0xE011  // Extended
#define KEY_LMETA       0xE01F  // Extended (Left Super)
#define KEY_RMETA       0xE027  // Extended (Right Super)
#define KEY_SPACE       0x29
#define KEY_ENTER       0x5A
#define KEY_BACKSPACE   0x66
#define KEY_DELETE      0xE071  // Extended

// Arrow keys (extended)
#define KEY_UP          0xE075
#define KEY_DOWN        0xE072
#define KEY_LEFT        0xE06B
#define KEY_RIGHT       0xE074
#define KEY_HOME        0xE06C
#define KEY_END         0xE069
#define KEY_PAGEUP      0xE07D
#define KEY_PAGEDOWN    0xE07A
#define KEY_INSERT      0xE070

// Symbols (US layout)
#define KEY_MINUS       0x4E
#define KEY_EQUAL       0x55
#define KEY_LBRACKET    0x54
#define KEY_RBRACKET    0x5B
#define KEY_BACKSLASH   0x5D
#define KEY_SEMICOLON   0x4C
#define KEY_QUOTE       0x52
#define KEY_GRAVE       0x0E
#define KEY_COMMA       0x41
#define KEY_PERIOD      0x49
#define KEY_SLASH       0x4A

// ============================================================================
// Modifiers
// ============================================================================

#define MOD_SHIFT       (1 << 0)
#define MOD_CTRL        (1 << 1)
#define MOD_ALT         (1 << 2)
#define MOD_CAPS        (1 << 3)
#define MOD_NUM         (1 << 4)
#define MOD_SCROLL      (1 << 5)

// ============================================================================
// Key Event
// ============================================================================

struct key_event {
    u16 scancode;      // Raw scancode (make code)
    u8 pressed;        // 1 = pressed, 0 = released
    u8 modifiers;      // Active modifiers
    char ascii;        // ASCII character (0 if none)
};

// ============================================================================
// Ring Buffer for Key Events
// ============================================================================

#define KEY_BUFFER_SIZE 256

struct keyboard_state {
    struct key_event buffer[KEY_BUFFER_SIZE];
    u32 head;
    u32 tail;
    u32 count;
    u8 modifiers;
    u8 extended;       // E0 prefix seen
    u8 released;       // F0 prefix seen (break code)
};

// ============================================================================
// Functions
// ============================================================================

// Initialize keyboard controller and PS/2 port
void keyboard_init(void);

// Process a raw scancode from the keyboard IRQ
void keyboard_process_scancode(u8 scancode);

// Get next key event from buffer (non-blocking)
// Returns 1 if event available, 0 if buffer empty
int keyboard_get_event(struct key_event* out);

// Peek at next key event without removing it
int keyboard_peek_event(struct key_event* out);

// Clear the event buffer
void keyboard_clear_buffer(void);

// Get current modifier state
static inline u8 keyboard_get_modifiers(void) {
    extern struct keyboard_state g_kbd_state;
    return g_kbd_state.modifiers;
}

// Convert scancode to ASCII (US layout)
char scancode_to_ascii(u16 scancode, u8 modifiers);

// Key name for debugging
const char* key_name(u16 scancode);

#ifdef __cplusplus
}
#endif

#endif // KEYBOARD_H