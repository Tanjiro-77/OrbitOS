/*
 * OrbitOS Kernel Panic Implementation
 */

#include "panic.h"
#include "serial.h"
#include "string.h"
#include <stdarg.h>

__attribute__((noreturn)) void kernel_panic(const char* fmt, ...) {
    // Disable interrupts
    __asm__ volatile ("cli");

    // Print panic header
    serial_puts("\n\n========================================\n");
    serial_puts("           KERNEL PANIC\n");
    serial_puts("========================================\n");

    // Print formatted message
    if (fmt) {
        char buf[512];
        va_list args;
        va_start(args, fmt);
        vsnprintf(buf, sizeof(buf), fmt, args);
        va_end(args);
        serial_puts(buf);
        serial_puts("\n");
    }

    // Print register state (if available)
    // Note: In a real implementation, we'd capture registers at panic entry
    serial_puts("\nSystem halted. Reboot required.\n");
    serial_puts("========================================\n\n");

    // Halt forever
    while (1) {
        __asm__ volatile ("hlt");
    }
}