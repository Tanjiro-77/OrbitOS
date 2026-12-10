/*
 * OrbitOS COM1 Serial Driver
 * 115200 baud, 8N1, FIFO enabled
 */

#ifndef SERIAL_H
#define SERIAL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// COM1 I/O ports
#define COM1_BASE       0x3F8
#define COM1_DATA       (COM1_BASE + 0)
#define COM1_IER        (COM1_BASE + 1)  // Interrupt Enable Register
#define COM1_IIR        (COM1_BASE + 2)  // Interrupt Identification Register (read)
#define COM1_FCR        (COM1_BASE + 2)  // FIFO Control Register (write)
#define COM1_LCR        (COM1_BASE + 3)  // Line Control Register
#define COM1_MCR        (COM1_BASE + 4)  // Modem Control Register
#define COM1_LSR        (COM1_BASE + 5)  // Line Status Register
#define COM1_MSR        (COM1_BASE + 6)  // Modem Status Register
#define COM1_SCR        (COM1_BASE + 7)  // Scratch Register

// LCR bits
#define LCR_DLAB        0x80  // Divisor Latch Access Bit
#define LCR_8N1         0x03  // 8 data, no parity, 1 stop

// FCR bits
#define FCR_ENABLE      0x01  // Enable FIFOs
#define FCR_CLEAR_RX    0x02  // Clear RX FIFO
#define FCR_CLEAR_TX    0x04  // Clear TX FIFO
#define FCR_TRIGGER_14  0xC0  // Trigger at 14 bytes

// LSR bits
#define LSR_DR          0x01  // Data Ready
#define LSR_THRE        0x20  // Transmitter Holding Register Empty
#define LSR_TEMT        0x40  // Transmitter Empty

// Initialize COM1 serial port (115200 baud, 8N1, FIFO)
void serial_init(void);

// Write a single character to serial (blocking)
void serial_putc(char c);

// Write a string to serial
void serial_puts(const char* s);

// Write formatted string to serial
void serial_printf(const char* fmt, ...);

// Write hex byte
void serial_puthex8(uint8_t val);

// Write hex word
void serial_puthex16(uint16_t val);

// Write hex dword
void serial_puthex32(uint32_t val);

// Write hex qword
void serial_puthex64(uint64_t val);

// Check if transmit buffer is empty (non-blocking)
int serial_tx_ready(void);

#ifdef __cplusplus
}
#endif

#endif // SERIAL_H