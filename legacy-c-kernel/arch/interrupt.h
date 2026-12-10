/*
 * OrbitOS Interrupt Architecture
 * 64-bit GDT, TSS, IDT, and exception/IRQ handling
 */

#ifndef INTERRUPT_H
#define INTERRUPT_H

#include <stdint.h>
#include "kernel.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// GDT Descriptors
// ============================================================================

#define GDT_ENTRIES 7

// GDT selector indices
#define GDT_NULL        0
#define GDT_KERNEL_CODE 1
#define GDT_KERNEL_DATA 2
#define GDT_USER_CODE   3
#define GDT_USER_DATA   4
#define GDT_TSS         5
#define GDT_TSS_HIGH    6  // High 32 bits of TSS (64-bit TSS spans 2 entries)

// Selector values (index << 3 | RPL)
#define SEL_KERNEL_CODE (GDT_KERNEL_CODE << 3)
#define SEL_KERNEL_DATA (GDT_KERNEL_DATA << 3)
#define SEL_USER_CODE   ((GDT_USER_CODE << 3) | 3)
#define SEL_USER_DATA   ((GDT_USER_DATA << 3) | 3)
#define SEL_TSS         (GDT_TSS << 3)

// ============================================================================
// TSS (Task State Segment) - 64-bit
// ============================================================================

#define IST_STACK_SIZE  4096  // 4 KiB per IST stack
#define IST_COUNT       3     // IST1=Double Fault, IST2=NMI, IST3=General

struct tss64 {
    u32 reserved0;
    u64 rsp[3];              // RSP0, RSP1, RSP2 (for privilege levels 0,1,2)
    u64 reserved1;
    u64 ist[IST_COUNT];      // IST1..IST7 (we use 3)
    u64 reserved2;
    u16 reserved3;
    u16 iomap_base;
} __attribute__((packed));

// ============================================================================
// IDT (Interrupt Descriptor Table)
// ============================================================================

#define IDT_ENTRIES 256

// IDT gate types
#define IDT_TYPE_INTERRUPT_64  0xE  // 64-bit interrupt gate
#define IDT_TYPE_TRAP_64       0xF  // 64-bit trap gate
#define IDT_TYPE_TASK          0x5  // Task gate (not used)

// Exception vectors
#define EX_DE            0  // Divide Error
#define EX_DB            1  // Debug
#define EX_NMI           2  // Non-Maskable Interrupt
#define EX_BP            3  // Breakpoint
#define EX_OF            4  // Overflow
#define EX_BR            5  // Bound Range Exceeded
#define EX_UD            6  // Invalid Opcode
#define EX_NM            7  // Device Not Available
#define EX_DF            8  // Double Fault
#define EX_TS            10 // Invalid TSS
#define EX_NP            11 // Segment Not Present
#define EX_SS            12 // Stack Segment Fault
#define EX_GP            13 // General Protection Fault
#define EX_PF            14 // Page Fault
#define EX_MF            16 // x87 FPU Exception
#define EX_AC            17 // Alignment Check
#define EX_MC            18 // Machine Check
#define EX_XM            19 // SIMD Floating-Point Exception
#define EX_VE            20 // Virtualization Exception
#define EX_CP            21 // Control Protection Exception

// IRQ vectors (after PIC remapping)
#define IRQ_BASE         32
#define IRQ_TIMER        (IRQ_BASE + 0)   // PIT
#define IRQ_KEYBOARD     (IRQ_BASE + 1)   // PS/2 Keyboard
#define IRQ_CASCADE      (IRQ_BASE + 2)   // Slave PIC
#define IRQ_COM2         (IRQ_BASE + 3)   // COM2
#define IRQ_COM1         (IRQ_BASE + 4)   // COM1
#define IRQ_LPT2         (IRQ_BASE + 5)   // LPT2
#define IRQ_FLOPPY       (IRQ_BASE + 6)   // Floppy
#define IRQ_LPT1         (IRQ_BASE + 7)   // LPT1
#define IRQ_CMOS         (IRQ_BASE + 8)   // RTC
#define IRQ_FREE1        (IRQ_BASE + 9)   // Free
#define IRQ_FREE2        (IRQ_BASE + 10)  // Free
#define IRQ_FREE3        (IRQ_BASE + 11)  // Free
#define IRQ_MOUSE        (IRQ_BASE + 12)  // PS/2 Mouse
#define IRQ_FPU          (IRQ_BASE + 13)  // FPU
#define IRQ_ATA1         (IRQ_BASE + 14)  // Primary ATA
#define IRQ_ATA2         (IRQ_BASE + 15)  // Secondary ATA

// Spurious IRQ vectors
#define IRQ_SPURIOUS_MASTER  (IRQ_BASE + 7)
#define IRQ_SPURIOUS_SLAVE   (IRQ_BASE + 15)

struct idt_entry {
    u16 offset_low;      // Offset bits 0-15
    u16 selector;        // Code segment selector
    u8  ist;             // IST index (0 = none)
    u8  type_attr;       // Gate type + DPL + Present
    u16 offset_mid;      // Offset bits 16-31
    u32 offset_high;     // Offset bits 32-63
    u32 reserved;        // Reserved
} __attribute__((packed));

struct idt_ptr {
    u16 limit;
    u64 base;
} __attribute__((packed));

// ============================================================================
// CPU Exception Frame (pushed by assembly stub)
// ============================================================================

struct cpu_state {
    // Pushed by common stub (in reverse order of push)
    u64 r15, r14, r13, r12, r11, r10, r9, r8;
    u64 rdi, rsi, rbp, rbx, rdx, rcx, rax;
    u64 vector;          // Interrupt vector number
    u64 error_code;      // Error code (0 for exceptions without error code)

    // Pushed by CPU (iretq frame)
    u64 rip;
    u64 cs;
    u64 rflags;
    u64 rsp;
    u64 ss;
} __attribute__((packed));

// ============================================================================
// Function Declarations
// ============================================================================

// GDT/TSS
void gdt_init(void);
void tss_init(void);
void gdt_reload(void);

// IDT
void idt_init(void);
void idt_set_gate(u8 vector, u64 handler, u16 selector, u8 type_attr, u8 ist);
void idt_load(void);

// PIC
void pic_remap(void);
void pic_set_mask(u8 irq);
void pic_clear_mask(u8 irq);
void pic_send_eoi(u8 irq);

// Exception handlers (C implementations)
void isr_divide_error(struct cpu_state* frame);
void isr_debug(struct cpu_state* frame);
void isr_nmi(struct cpu_state* frame);
void isr_breakpoint(struct cpu_state* frame);
void isr_overflow(struct cpu_state* frame);
void isr_bound_range(struct cpu_state* frame);
void isr_invalid_opcode(struct cpu_state* frame);
void isr_device_not_available(struct cpu_state* frame);
void isr_double_fault(struct cpu_state* frame);
void isr_invalid_tss(struct cpu_state* frame);
void isr_segment_not_present(struct cpu_state* frame);
void isr_stack_segment_fault(struct cpu_state* frame);
void isr_general_protection(struct cpu_state* frame);
void isr_page_fault(struct cpu_state* frame);
void isr_fpu_exception(struct cpu_state* frame);
void isr_alignment_check(struct cpu_state* frame);
void isr_machine_check(struct cpu_state* frame);
void isr_simd_exception(struct cpu_state* frame);
void isr_virtualization(struct cpu_state* frame);
void isr_control_protection(struct cpu_state* frame);

// IRQ handlers
void irq_timer(struct cpu_state* frame);
void irq_keyboard(struct cpu_state* frame);
void irq_mouse(struct cpu_state* frame);
void irq_spurious(struct cpu_state* frame);

// Generic handler registration
typedef void (*irq_handler_t)(struct cpu_state* frame);
void irq_register_handler(u8 irq, irq_handler_t handler);
void irq_unregister_handler(u8 irq);

// Panic screen (graphical)
void panic_screen_draw(struct cpu_state* frame, const char* message);

#ifdef __cplusplus
}
#endif

#endif // INTERRUPT_H