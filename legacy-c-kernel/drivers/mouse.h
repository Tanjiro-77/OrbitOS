/*
 * OrbitOS PS/2 Mouse Driver
 * PS/2 mouse on IRQ12, relative movement, scroll wheel, 3 buttons
 */

#ifndef MOUSE_H
#define MOUSE_H

#include <stdint.h>
#include "kernel.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Mouse Commands
// ============================================================================

#define MOUSE_CMD_RESET         0xFF
#define MOUSE_CMD_RESEND        0xFE
#define MOUSE_CMD_SET_DEFAULTS  0xF6
#define MOUSE_CMD_DISABLE       0xF5
#define MOUSE_CMD_ENABLE        0xF4
#define MOUSE_CMD_SET_SAMPLE    0xF3
#define MOUSE_CMD_GET_DEVICE_ID 0xF2
#define MOUSE_CMD_SET_RESOLUTION 0xE8
#define MOUSE_CMD_SET_SCALING11 0xE6
#define MOUSE_CMD_SET_SCALING21 0xE7
#define MOUSE_CMD_STATUS        0xE9
#define MOUSE_CMD_SET_STREAM    0xEA
#define MOUSE_CMD_READ_DATA     0xEB
#define MOUSE_CMD_SET_WRAP      0xEE
#define MOUSE_CMD_RESET_WRAP    0xEC
#define MOUSE_CMD_REMOTE_MODE   0xF0

// Mouse responses
#define MOUSE_ACK               0xFA
#define MOUSE_RESEND            0xFE
#define MOUSE_BAT_PASSED        0xAA
#define MOUSE_BAT_FAILED        0xFC
#define MOUSE_ID_INTELLIMOUSE   0x03  // IntelliMouse (scroll wheel)
#define MOUSE_ID_4D_MOUSE       0x04  // 4D mouse (5 buttons)

// ============================================================================
// Mouse Packet (3 bytes standard, 4 bytes for IntelliMouse)
// ============================================================================

struct mouse_packet {
    u8 buttons;        // Byte 0: Y overflow, X overflow, Y sign, X sign, 1, middle, right, left
    i8 x;              // Byte 1: X movement
    i8 y;              // Byte 2: Y movement
    i8 z;              // Byte 3: Z movement (scroll wheel, IntelliMouse only)
};

#define MOUSE_BTN_LEFT    (1 << 0)
#define MOUSE_BTN_RIGHT   (1 << 1)
#define MOUSE_BTN_MIDDLE  (1 << 2)
#define MOUSE_X_OVERFLOW  (1 << 6)
#define MOUSE_Y_OVERFLOW  (1 << 7)
#define MOUSE_X_SIGN      (1 << 4)
#define MOUSE_Y_SIGN      (1 << 5)

// ============================================================================
// Mouse State
// ============================================================================

struct mouse_state {
    struct mouse_packet packet;
    u8 packet_byte;        // Current byte being received (0-3)
    u8 expected_bytes;     // 3 for standard, 4 for IntelliMouse
    u8 has_wheel;          // 1 if scroll wheel detected
    u8 enabled;            // 1 if mouse is enabled
    i32 x;                 // Accumulated X position
    i32 y;                 // Accumulated Y position
    u8 buttons;            // Current button state
};

extern struct mouse_state g_mouse_state;

// ============================================================================
// Functions
// ============================================================================

// Initialize PS/2 mouse (port 2)
void mouse_init(void);

// Process a byte from mouse IRQ
void mouse_process_byte(u8 byte);

// Get current mouse position
void mouse_get_position(i32* x, i32* y);

// Get current button state
u8 mouse_get_buttons(void);

// Check if mouse has scroll wheel
int mouse_has_wheel(void);

// Get scroll wheel delta (since last call)
i8 mouse_get_scroll(void);

// Check if mouse is available
int mouse_is_available(void);

#ifdef __cplusplus
}
#endif

#endif // MOUSE_H