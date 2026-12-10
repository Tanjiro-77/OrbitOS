/*
 * OrbitOS PS/2 Mouse Driver Implementation
 * PS/2 mouse on IRQ12, IntelliMouse support (scroll wheel)
 */

#include "mouse.h"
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

#define PS2_CONFIG_INT2       0x02  // Port 2 interrupt enable
#define PS2_CONFIG_DISABLE2   0x20  // Port 2 disable

// ============================================================================
// Global State
// ============================================================================

struct mouse_state g_mouse_state = {0};

// ============================================================================
// PS/2 Controller Communication (Port 2 - Mouse)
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

// Send command to mouse (port 2)
static int mouse_send_cmd(uint8_t cmd) {
    ps2_write_cmd(PS2_CMD_WRITE_PORT2);  // Next byte to port 2 (mouse)
    ps2_write_data(cmd);
    // Wait for ACK
    for (int i = 0; i < 1000; i++) {
        uint8_t resp = ps2_read_data();
        if (resp == MOUSE_ACK) return 0;
        if (resp == MOUSE_RESEND) return -1;
    }
    return -1;
}

// Read mouse response
static uint8_t mouse_read_response(void) {
    return ps2_read_data();
}

// ============================================================================
// Mouse Initialization
// ============================================================================

void mouse_init(void) {
    memset(&g_mouse_state, 0, sizeof(g_mouse_state));
    g_mouse_state.expected_bytes = 3;
    g_mouse_state.enabled = 0;

    // Disable mouse port first
    ps2_write_cmd(PS2_CMD_DISABLE_PORT2);

    // Enable mouse port
    ps2_write_cmd(PS2_CMD_ENABLE_PORT2);

    // Enable port 2 interrupt
    ps2_write_cmd(PS2_CMD_READ_CONFIG);
    uint8_t config = ps2_read_data();
    config |= PS2_CONFIG_INT2;
    ps2_write_cmd(PS2_CMD_WRITE_CONFIG);
    ps2_write_data(config);

    // Reset mouse
    if (mouse_send_cmd(MOUSE_CMD_RESET) != 0) {
        serial_puts("Mouse: Reset command failed\n");
        return;
    }
    uint8_t resp = mouse_read_response();  // BAT result
    if (resp != MOUSE_BAT_PASSED) {
        serial_printf("Mouse: BAT failed (0x%02X)\n", resp);
        return;
    }
    mouse_read_response();  // Device ID (0x00 for standard)

    // Try to enable IntelliMouse (scroll wheel) - set sample rate 200, 100, 80
    mouse_send_cmd(MOUSE_CMD_SET_SAMPLE);
    mouse_send_cmd(200);
    mouse_send_cmd(MOUSE_CMD_SET_SAMPLE);
    mouse_send_cmd(100);
    mouse_send_cmd(MOUSE_CMD_SET_SAMPLE);
    mouse_send_cmd(80);

    // Get device ID
    mouse_send_cmd(MOUSE_CMD_GET_DEVICE_ID);
    uint8_t device_id = mouse_read_response();

    if (device_id == MOUSE_ID_INTELLIMOUSE || device_id == MOUSE_ID_4D_MOUSE) {
        g_mouse_state.has_wheel = 1;
        g_mouse_state.expected_bytes = 4;
        serial_printf("Mouse: IntelliMouse detected (ID=0x%02X, wheel enabled)\n", device_id);
    } else {
        g_mouse_state.has_wheel = 0;
        g_mouse_state.expected_bytes = 3;
        serial_printf("Mouse: Standard PS/2 mouse (ID=0x%02X)\n", device_id);
    }

    // Enable data reporting (stream mode)
    mouse_send_cmd(MOUSE_CMD_ENABLE);

    // Register IRQ12 handler
    irq_register_handler(12, irq_mouse);

    // Unmask mouse IRQ (IRQ 12)
    pic_clear_mask(12);

    g_mouse_state.enabled = 1;
    serial_puts("PS/2 Mouse: Initialized\n");
}

// ============================================================================
// Mouse Packet Processing
// ============================================================================

void mouse_process_byte(u8 byte) {
    if (!g_mouse_state.enabled) return;

    // Byte 0 must have bit 3 set (always 1 for valid packet)
    if (g_mouse_state.packet_byte == 0) {
        if (!(byte & 0x08)) {
            // Invalid packet start, resync
            return;
        }
    }

    // Store byte
    switch (g_mouse_state.packet_byte) {
        case 0:
            g_mouse_state.packet.buttons = byte;
            break;
        case 1:
            g_mouse_state.packet.x = (i8)byte;
            break;
        case 2:
            g_mouse_state.packet.y = (i8)byte;
            break;
        case 3:
            g_mouse_state.packet.z = (i8)byte;
            break;
    }

    g_mouse_state.packet_byte++;

    // Check if packet complete
    if (g_mouse_state.packet_byte >= g_mouse_state.expected_bytes) {
        // Process complete packet
        g_mouse_state.x += g_mouse_state.packet.x;
        g_mouse_state.y -= g_mouse_state.packet.y;  // Y is inverted in PS/2
        g_mouse_state.buttons = g_mouse_state.packet.buttons & 0x07;

        // Reset for next packet
        g_mouse_state.packet_byte = 0;
    }
}

// ============================================================================
// Mouse State Access
// ============================================================================

void mouse_get_position(i32* x, i32* y) {
    if (x) *x = g_mouse_state.x;
    if (y) *y = g_mouse_state.y;
}

u8 mouse_get_buttons(void) {
    return g_mouse_state.buttons;
}

int mouse_has_wheel(void) {
    return g_mouse_state.has_wheel;
}

i8 mouse_get_scroll(void) {
    i8 scroll = g_mouse_state.packet.z;
    g_mouse_state.packet.z = 0;
    return scroll;
}

int mouse_is_available(void) {
    return g_mouse_state.enabled;
}