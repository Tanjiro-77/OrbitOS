/*
 * OrbitOS COM1 Serial Driver Implementation
 */

#include "serial.h"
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

// ============================================================================
// Serial Initialization
// ============================================================================

void serial_init(void) {
    // Disable all interrupts
    outb(COM1_IER, 0x00);

    // Enable DLAB to set baud rate divisor
    outb(COM1_LCR, LCR_DLAB);

    // Set divisor for 115200 baud (1843200 / 115200 = 16)
    // Divisor = 1 (low byte), 0 (high byte)
    outb(COM1_DATA, 0x01);
    outb(COM1_IER, 0x00);

    // 8N1, disable DLAB
    outb(COM1_LCR, LCR_8N1);

    // Enable FIFOs, clear them, set trigger level to 14 bytes
    outb(COM1_FCR, FCR_ENABLE | FCR_CLEAR_RX | FCR_CLEAR_TX | FCR_TRIGGER_14);

    // Enable RTS/DTR (modem control)
    outb(COM1_MCR, 0x0B);  // RTS + DTR + OUT2

    // Test if COM1 works - write to scratch register and read back
    outb(COM1_SCR, 0xAE);
    if (inb(COM1_SCR) != 0xAE) {
        // COM1 not present, but we continue anyway for QEMU
    }
    outb(COM1_SCR, 0x00);
}

// ============================================================================
// Character Output
// ============================================================================

void serial_putc(char c) {
    // Wait for transmitter holding register to be empty
    while (!(inb(COM1_LSR) & LSR_THRE)) {
        __asm__ volatile ("pause");
    }
    outb(COM1_DATA, (uint8_t)c);
}

void serial_puts(const char* s) {
    while (*s) {
        if (*s == '\n') {
            serial_putc('\r');
        }
        serial_putc(*s++);
    }
}

// ============================================================================
// Formatted Output
// ============================================================================

void serial_printf(const char* fmt, ...) {
    char buf[256];
    va_list args;
    va_start(args, fmt);
    int len = vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    for (int i = 0; i < len; i++) {
        if (buf[i] == '\n') serial_putc('\r');
        serial_putc(buf[i]);
    }
}

// ============================================================================
// Hex Output Helpers
// ============================================================================

static const char hex_chars[] = "0123456789ABCDEF";

void serial_puthex8(uint8_t val) {
    serial_putc(hex_chars[(val >> 4) & 0xF]);
    serial_putc(hex_chars[val & 0xF]);
}

void serial_puthex16(uint16_t val) {
    serial_puthex8(val >> 8);
    serial_puthex8(val & 0xFF);
}

void serial_puthex32(uint32_t val) {
    serial_puthex16(val >> 16);
    serial_puthex16(val & 0xFFFF);
}

void serial_puthex64(uint64_t val) {
    serial_puthex32(val >> 32);
    serial_puthex32(val & 0xFFFFFFFF);
}

// ============================================================================
// Transmit Ready Check
// ============================================================================

int serial_tx_ready(void) {
    return inb(COM1_LSR) & LSR_THRE;
}