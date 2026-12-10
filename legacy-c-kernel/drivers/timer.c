/*
 * OrbitOS PIT Timer Implementation
 * 1000 Hz tick rate with hlt-based sleep
 */

#include "timer.h"
#include "serial.h"
#include "interrupt.h"
#include "kernel.h"

// ============================================================================
// Global State
// ============================================================================

volatile u64 g_timer_ticks = 0;
static u64 g_last_frame_ticks = 0;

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
// Timer Initialization
// ============================================================================

void timer_init(void) {
    // Configure PIT Channel 0 for Mode 3 (Square Wave Generator)
    // Binary mode, low/high byte access
    u16 divisor = PIT_DIVISOR;

    outb(PIT_COMMAND, PIT_CMD_CH0 | PIT_CMD_LO_HI | PIT_CMD_MODE3 | PIT_CMD_BINARY);
    outb(PIT_CHANNEL0, divisor & 0xFF);        // Low byte
    outb(PIT_CHANNEL0, (divisor >> 8) & 0xFF); // High byte

    // Register IRQ0 handler
    irq_register_handler(0, irq_timer);

    // Unmask timer IRQ (IRQ 0)
    pic_clear_mask(0);

    serial_printf("PIT: Initialized at %u Hz (divisor=%u)\n", TIMER_FREQUENCY, divisor);
}

// ============================================================================
// IRQ Handler (called from interrupt.asm)
// ============================================================================

// irq_timer is defined in interrupt.c, just increments g_timer_ticks
// We define a helper here that the assembly stub can call
void timer_irq_handler(void) {
    g_timer_ticks++;
}

// ============================================================================
// Sleep Functions
// ============================================================================

void sleep_ms(u32 ms) {
    if (ms == 0) return;

    u64 target = g_timer_ticks + ms;

    // Use hlt to wait for interrupts
    while (g_timer_ticks < target) {
        __asm__ volatile ("hlt");
    }
}

void sleep_us(u32 us) {
    if (us == 0) return;

    // For microseconds, use a busy-wait with TSC or calibrated loop
    // Since we don't have TSC initialized yet, use a simple calibrated loop
    // Approximate: ~3 GHz CPU, 3 cycles per loop iteration = 1 ns per iteration
    // But we'll just use a rough approximation
    u64 iterations = (u64)us * 3000;  // Rough calibration for ~3 GHz

    for (volatile u64 i = 0; i < iterations; i++) {
        __asm__ volatile ("pause");
    }
}

// ============================================================================
// Frame Timing
// ============================================================================

u64 timer_frame_delta(void) {
    u64 current = g_timer_ticks;
    u64 delta = current - g_last_frame_ticks;
    g_last_frame_ticks = current;
    return delta;
}