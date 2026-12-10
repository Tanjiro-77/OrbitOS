/*
 * OrbitOS PIT Timer Driver
 * 1000 Hz tick rate, monotonic uptime, sleep functions
 */

#ifndef TIMER_H
#define TIMER_H

#include <stdint.h>
#include "kernel.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// PIT Constants
// ============================================================================

#define PIT_CHANNEL0    0x40
#define PIT_CHANNEL1    0x41
#define PIT_CHANNEL2    0x42
#define PIT_COMMAND     0x43

#define PIT_FREQUENCY   1193182  // Base frequency in Hz
#define TIMER_FREQUENCY 1000     // Target frequency (1000 Hz = 1 ms ticks)
#define PIT_DIVISOR     (PIT_FREQUENCY / TIMER_FREQUENCY)  // 1193

// PIT Command byte
#define PIT_CMD_CH0         0x00
#define PIT_CMD_CH1         0x40
#define PIT_CMD_CH2         0x80
#define PIT_CMD_READ_BACK   0xC0
#define PIT_CMD_LATCH       0x00
#define PIT_CMD_LO          0x10
#define PIT_CMD_HI          0x20
#define PIT_CMD_LO_HI       0x30
#define PIT_CMD_MODE0       0x00  // Interrupt on terminal count
#define PIT_CMD_MODE1       0x02  // Hardware re-triggerable one-shot
#define PIT_CMD_MODE2       0x04  // Rate generator
#define PIT_CMD_MODE3       0x06  // Square wave generator
#define PIT_CMD_MODE4       0x08  // Software triggered strobe
#define PIT_CMD_MODE5       0x0A  // Hardware triggered strobe
#define PIT_CMD_BCD         0x01  // BCD mode
#define PIT_CMD_BINARY      0x00  // 16-bit binary

// ============================================================================
// Timer State
// ============================================================================

// Monotonic tick counter (1000 ticks per second)
extern volatile u64 g_timer_ticks;

// Uptime in milliseconds
static inline u64 timer_uptime_ms(void) {
    return g_timer_ticks;
}

// Uptime in seconds
static inline u64 timer_uptime_s(void) {
    return g_timer_ticks / 1000;
}

// ============================================================================
// Functions
// ============================================================================

// Initialize PIT channel 0 to 1000 Hz
void timer_init(void);

// Sleep for specified milliseconds (uses hlt, not busy-wait)
void sleep_ms(u32 ms);

// Sleep for specified microseconds (busy-wait for short durations)
void sleep_us(u32 us);

// Get current tick count
static inline u64 timer_get_ticks(void) {
    return g_timer_ticks;
}

// Frame timing helper - returns ticks since last call
u64 timer_frame_delta(void);

#ifdef __cplusplus
}
#endif

#endif // TIMER_H