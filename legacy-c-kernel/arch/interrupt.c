/*
 * OrbitOS Interrupt Implementation
 * GDT, TSS, IDT, PIC, Exception/IRQ Handlers
 */

#include "interrupt.h"
#include "serial.h"
#include "string.h"
#include "kernel.h"
#include "graphics.h"
#include "framebuffer.h"
#include "font.h"
#include "timer.h"

// ============================================================================
// External Assembly ISR/IRQ Stubs
// ============================================================================

extern void isr_stub_0(void);
extern void isr_stub_1(void);
extern void isr_stub_2(void);
extern void isr_stub_3(void);
extern void isr_stub_4(void);
extern void isr_stub_5(void);
extern void isr_stub_6(void);
extern void isr_stub_7(void);
extern void isr_stub_8(void);
extern void isr_stub_10(void);
extern void isr_stub_11(void);
extern void isr_stub_12(void);
extern void isr_stub_13(void);
extern void isr_stub_14(void);
extern void isr_stub_16(void);
extern void isr_stub_17(void);
extern void isr_stub_18(void);
extern void isr_stub_19(void);
extern void isr_stub_20(void);
extern void isr_stub_21(void);

extern void irq_stub_32(void);
extern void irq_stub_33(void);
extern void irq_stub_34(void);
extern void irq_stub_35(void);
extern void irq_stub_36(void);
extern void irq_stub_37(void);
extern void irq_stub_38(void);
extern void irq_stub_39(void);
extern void irq_stub_40(void);
extern void irq_stub_41(void);
extern void irq_stub_42(void);
extern void irq_stub_43(void);
extern void irq_stub_44(void);
extern void irq_stub_45(void);
extern void irq_stub_46(void);
extern void irq_stub_47(void);

// ============================================================================
// I/O Port Helpers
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
// Global State
// ============================================================================

static struct tss64 g_tss;
static struct idt_entry g_idt[IDT_ENTRIES];
static struct idt_ptr g_idtr;
static irq_handler_t g_irq_handlers[16] = {0};  // IRQ 0-15
static struct framebuffer* g_fb = NULL;
static struct graphics_context* g_gfx = NULL;
static struct font* g_font = NULL;

// ============================================================================
// GDT/TSS Implementation
// ============================================================================

// GDT entries (packed 8 bytes each)
static u64 g_gdt[GDT_ENTRIES + 1];  // +1 for TSS high part
static struct {
    u16 limit;
    u64 base;
} __attribute__((packed)) g_gdtr;

void gdt_init(void) {
    // Clear GDT
    memset(g_gdt, 0, sizeof(g_gdt));

    // NULL descriptor
    g_gdt[GDT_NULL] = 0x0000000000000000;

    // Kernel Code: Base=0, Limit=0xFFFFF, G=1 (4KiB granularity), D/B=0, L=1, P=1, DPL=0, Type=0xA (Execute/Read)
    // 0x00AF9A000000FFFF
    g_gdt[GDT_KERNEL_CODE] = 0x00AF9A000000FFFFULL;

    // Kernel Data: Base=0, Limit=0xFFFFF, G=1, D/B=0, L=0, P=1, DPL=0, Type=0x2 (Read/Write)
    // 0x00AF92000000FFFF
    g_gdt[GDT_KERNEL_DATA] = 0x00AF92000000FFFFULL;

    // User Code: Base=0, Limit=0xFFFFF, G=1, D/B=0, L=1, P=1, DPL=3, Type=0xA
    // 0x00AFFB000000FFFF
    g_gdt[GDT_USER_CODE] = 0x00AFFB000000FFFFULL;

    // User Data: Base=0, Limit=0xFFFFF, G=1, D/B=0, L=0, P=1, DPL=3, Type=0x2
    // 0x00AFF3000000FFFF
    g_gdt[GDT_USER_DATA] = 0x00AFF3000000FFFFULL;

    // TSS descriptor will be set by tss_init()
    // High 32 bits of TSS at GDT_TSS_HIGH

    // Load GDTR
    g_gdtr.limit = sizeof(g_gdt) - 1;
    g_gdtr.base = (u64)g_gdt;

    serial_puts("GDT: Initialized\n");
}

void tss_init(void) {
    memset(&g_tss, 0, sizeof(g_tss));

    // Allocate IST stacks (for double fault, NMI, etc.)
    // For now, use static arrays - M2 will have proper heap
    static u8 ist1_stack[IST_STACK_SIZE] __attribute__((aligned(16)));
    static u8 ist2_stack[IST_STACK_SIZE] __attribute__((aligned(16)));
    static u8 ist3_stack[IST_STACK_SIZE] __attribute__((aligned(16)));

    // IST1 = Double Fault stack (top of stack)
    g_tss.ist[0] = (u64)ist1_stack + IST_STACK_SIZE;
    // IST2 = NMI stack
    g_tss.ist[1] = (u64)ist2_stack + IST_STACK_SIZE;
    // IST3 = General purpose
    g_tss.ist[2] = (u64)ist3_stack + IST_STACK_SIZE;

    // RSP0 for kernel privilege level (used on syscall/user->kernel transition)
    static u8 kernel_stack[16384] __attribute__((aligned(16)));
    g_tss.rsp[0] = (u64)kernel_stack + sizeof(kernel_stack);

    // I/O permission bitmap offset (at end of TSS)
    g_tss.iomap_base = sizeof(struct tss64);

    // Build TSS descriptor (64-bit TSS spans 2 GDT entries)
    u64 tss_base = (u64)&g_tss;
    u64 tss_limit = (u64)sizeof(g_tss) - 1;

    // Low 64 bits: Base[15:0] | Base[23:16]<<16 | Limit[15:0]<<32 | Type<<40 | DPL<<45 | P<<47 | Limit[19:16]<<48 | G<<55
    // Type = 0x9 (Available 64-bit TSS), DPL = 0, P = 1, G = 0
    u64 tss_low = (tss_base & 0xFFFF) |
                  ((tss_base >> 16) & 0xFF) << 16 |
                  (tss_limit & 0xFFFF) << 32 |
                  0x9ULL << 40 |      // Type = 9 (64-bit TSS available)
                  0x0ULL << 45 |      // DPL = 0
                  0x1ULL << 47 |      // Present = 1
                  ((tss_limit >> 16) & 0xF) << 48 |
                  0x0ULL << 55;       // G = 0 (byte granularity)

    u64 tss_high = (tss_base >> 32) & 0xFFFFFFFF;

    g_gdt[GDT_TSS] = tss_low;
    g_gdt[GDT_TSS_HIGH] = tss_high;

    // Reload GDT to pick up TSS
    g_gdtr.limit = sizeof(g_gdt) - 1;
    g_gdtr.base = (u64)g_gdt;

    // Load TR (Task Register)
    __asm__ volatile ("ltr %0" : : "r"((u16)SEL_TSS));

    serial_puts("TSS: Initialized with 3 IST stacks\n");
}

void gdt_reload(void) {
    __asm__ volatile ("lgdt %0" : : "m"(g_gdtr));
    // Reload segment registers
    __asm__ volatile (
        "mov %0, %%ds\n"
        "mov %0, %%es\n"
        "mov %0, %%fs\n"
        "mov %0, %%gs\n"
        "mov %0, %%ss\n"
        : : "r"((u16)SEL_KERNEL_DATA)
    );
    // CS is reloaded by far jump in boot.S, no need here
    serial_puts("GDT: Reloaded\n");
}

// ============================================================================
// IDT Implementation
// ============================================================================

void idt_init(void) {
    memset(g_idt, 0, sizeof(g_idt));

    // Exception handlers (0-31)
    // Vectors without error code: use trap gate (IF preserved) or interrupt gate (IF cleared)
    // We use interrupt gates (IF=0) for exceptions to prevent nested interrupts during panic
    // Double fault (8) MUST use interrupt gate with IST

    // Exception handlers - all use interrupt gates (IF cleared on entry)
    idt_set_gate(EX_DE, (u64)isr_stub_0, SEL_KERNEL_CODE, 0x8E, 0);   // Divide Error
    idt_set_gate(EX_DB, (u64)isr_stub_1, SEL_KERNEL_CODE, 0x8E, 0);   // Debug
    idt_set_gate(EX_NMI, (u64)isr_stub_2, SEL_KERNEL_CODE, 0x8E, 0);  // NMI
    idt_set_gate(EX_BP, (u64)isr_stub_3, SEL_KERNEL_CODE, 0x8E, 0);   // Breakpoint
    idt_set_gate(EX_OF, (u64)isr_stub_4, SEL_KERNEL_CODE, 0x8E, 0);   // Overflow
    idt_set_gate(EX_BR, (u64)isr_stub_5, SEL_KERNEL_CODE, 0x8E, 0);   // Bound Range
    idt_set_gate(EX_UD, (u64)isr_stub_6, SEL_KERNEL_CODE, 0x8E, 0);   // Invalid Opcode
    idt_set_gate(EX_NM, (u64)isr_stub_7, SEL_KERNEL_CODE, 0x8E, 0);   // Device Not Available
    idt_set_gate(EX_DF, (u64)isr_stub_8, SEL_KERNEL_CODE, 0x8E, 1);   // Double Fault (IST1!)
    idt_set_gate(EX_TS, (u64)isr_stub_10, SEL_KERNEL_CODE, 0x8E, 0);  // Invalid TSS
    idt_set_gate(EX_NP, (u64)isr_stub_11, SEL_KERNEL_CODE, 0x8E, 0);  // Segment Not Present
    idt_set_gate(EX_SS, (u64)isr_stub_12, SEL_KERNEL_CODE, 0x8E, 0);  // Stack Segment Fault
    idt_set_gate(EX_GP, (u64)isr_stub_13, SEL_KERNEL_CODE, 0x8E, 0);  // General Protection
    idt_set_gate(EX_PF, (u64)isr_stub_14, SEL_KERNEL_CODE, 0x8E, 0);  // Page Fault
    idt_set_gate(EX_MF, (u64)isr_stub_16, SEL_KERNEL_CODE, 0x8E, 0);  // x87 FPU
    idt_set_gate(EX_AC, (u64)isr_stub_17, SEL_KERNEL_CODE, 0x8E, 0);  // Alignment Check
    idt_set_gate(EX_MC, (u64)isr_stub_18, SEL_KERNEL_CODE, 0x8E, 0);  // Machine Check
    idt_set_gate(EX_XM, (u64)isr_stub_19, SEL_KERNEL_CODE, 0x8E, 0);  // SIMD
    idt_set_gate(EX_VE, (u64)isr_stub_20, SEL_KERNEL_CODE, 0x8E, 0);  // Virtualization
    idt_set_gate(EX_CP, (u64)isr_stub_21, SEL_KERNEL_CODE, 0x8E, 0);  // Control Protection

    // IRQ handlers (32-47) - use interrupt gates (IF cleared)
    for (int i = 0; i < 16; i++) {
        u64 handler_addr = 0;
        switch (i) {
            case 0: handler_addr = (u64)irq_stub_32; break;
            case 1: handler_addr = (u64)irq_stub_33; break;
            case 2: handler_addr = (u64)irq_stub_34; break;
            case 3: handler_addr = (u64)irq_stub_35; break;
            case 4: handler_addr = (u64)irq_stub_36; break;
            case 5: handler_addr = (u64)irq_stub_37; break;
            case 6: handler_addr = (u64)irq_stub_38; break;
            case 7: handler_addr = (u64)irq_stub_39; break;
            case 8: handler_addr = (u64)irq_stub_40; break;
            case 9: handler_addr = (u64)irq_stub_41; break;
            case 10: handler_addr = (u64)irq_stub_42; break;
            case 11: handler_addr = (u64)irq_stub_43; break;
            case 12: handler_addr = (u64)irq_stub_44; break;
            case 13: handler_addr = (u64)irq_stub_45; break;
            case 14: handler_addr = (u64)irq_stub_46; break;
            case 15: handler_addr = (u64)irq_stub_47; break;
        }
        idt_set_gate(IRQ_BASE + i, handler_addr, SEL_KERNEL_CODE, 0x8E, 0);
    }

    // Load IDTR
    g_idtr.limit = sizeof(g_idt) - 1;
    g_idtr.base = (u64)g_idt;
    idt_load();

    serial_puts("IDT: Initialized (256 entries)\n");
}

void idt_set_gate(u8 vector, u64 handler, u16 selector, u8 type_attr, u8 ist) {
    struct idt_entry* entry = &g_idt[vector];
    entry->offset_low = handler & 0xFFFF;
    entry->selector = selector;
    entry->ist = ist;
    entry->type_attr = type_attr;
    entry->offset_mid = (handler >> 16) & 0xFFFF;
    entry->offset_high = (handler >> 32) & 0xFFFFFFFF;
    entry->reserved = 0;
}

void idt_load(void) {
    __asm__ volatile ("lidt %0" : : "m"(g_idtr));
}

// ============================================================================
// PIC Implementation
// ============================================================================

#define PIC1_CMD  0x20
#define PIC1_DATA 0x21
#define PIC2_CMD  0xA0
#define PIC2_DATA 0xA1
#define PIC_EOI   0x20

#define ICW1_ICW4       0x01
#define ICW1_SINGLE     0x02
#define ICW1_INTERVAL4  0x04
#define ICW1_LEVEL      0x08
#define ICW1_INIT       0x10

#define ICW4_8086       0x01
#define ICW4_AUTO       0x02
#define ICW4_BUF_SLAVE  0x08
#define ICW4_BUF_MASTER 0x0C
#define ICW4_SFNM       0x10

void pic_remap(void) {
    u8 master_mask = inb(PIC1_DATA);
    u8 slave_mask = inb(PIC2_DATA);

    // Start initialization sequence
    outb(PIC1_CMD, ICW1_INIT | ICW1_ICW4);
    outb(PIC2_CMD, ICW1_INIT | ICW1_ICW4);

    // Vector offsets
    outb(PIC1_DATA, IRQ_BASE);        // Master PIC vector offset (32)
    outb(PIC2_DATA, IRQ_BASE + 8);    // Slave PIC vector offset (40)

    // Tell master PIC there's a slave at IRQ2
    outb(PIC1_DATA, 0x04);
    // Tell slave PIC its cascade identity
    outb(PIC2_DATA, 0x02);

    // 8086 mode
    outb(PIC1_DATA, ICW4_8086);
    outb(PIC2_DATA, ICW4_8086);

    // Restore masks (but we'll mask all except timer, keyboard, mouse)
    outb(PIC1_DATA, master_mask);
    outb(PIC2_DATA, slave_mask);

    // Mask all IRQs initially
    pic_set_mask(0);  // Timer
    pic_set_mask(1);  // Keyboard
    for (int i = 2; i < 16; i++) {
        if (i != 12) pic_set_mask(i);  // Keep mouse (IRQ12) unmasked for now
    }
    pic_clear_mask(12);  // Mouse

    serial_printf("PIC: Remapped to vectors 0x%02x-0x%02x\n", IRQ_BASE, IRQ_BASE + 15);
}

void pic_set_mask(u8 irq) {
    u16 port = (irq < 8) ? PIC1_DATA : PIC2_DATA;
    if (irq >= 8) irq -= 8;
    u8 mask = inb(port) | (1 << irq);
    outb(port, mask);
}

void pic_clear_mask(u8 irq) {
    u16 port = (irq < 8) ? PIC1_DATA : PIC2_DATA;
    if (irq >= 8) irq -= 8;
    u8 mask = inb(port) & ~(1 << irq);
    outb(port, mask);
}

void pic_send_eoi(u8 irq) {
    if (irq >= 8) {
        outb(PIC2_CMD, PIC_EOI);
    }
    outb(PIC1_CMD, PIC_EOI);
}

// ============================================================================
// IRQ Handler Registration
// ============================================================================

void irq_register_handler(u8 irq, irq_handler_t handler) {
    if (irq < 16) {
        g_irq_handlers[irq] = handler;
    }
}

void irq_unregister_handler(u8 irq) {
    if (irq < 16) {
        g_irq_handlers[irq] = NULL;
    }
}

// ============================================================================
// Exception Handlers (C implementations)
// ============================================================================

static const char* exception_names[] = {
    "Divide Error",
    "Debug",
    "Non-Maskable Interrupt",
    "Breakpoint",
    "Overflow",
    "Bound Range Exceeded",
    "Invalid Opcode",
    "Device Not Available",
    "Double Fault",
    "Coprocessor Segment Overrun",  // Reserved
    "Invalid TSS",
    "Segment Not Present",
    "Stack Segment Fault",
    "General Protection Fault",
    "Page Fault",
    "Reserved",
    "x87 FPU Exception",
    "Alignment Check",
    "Machine Check",
    "SIMD Floating-Point Exception",
    "Virtualization Exception",
    "Control Protection Exception"
};

static void exception_common(struct cpu_state* frame, const char* name, u8 vector) {
    // Disable interrupts
    __asm__ volatile ("cli");

    // Log to serial
    serial_puts("\n\n========================================\n");
    serial_puts("       EXCEPTION: ");
    serial_puts(name);
    serial_puts("\n========================================\n");
    serial_printf("Vector:  %u (0x%02x)\n", vector, vector);
    serial_printf("Error:   0x%llx\n", frame->error_code);
    serial_printf("RIP:     0x%llx\n", frame->rip);
    serial_printf("CS:      0x%llx\n", frame->cs);
    serial_printf("RFLAGS:  0x%llx\n", frame->rflags);
    serial_printf("RSP:     0x%llx\n", frame->rsp);
    serial_printf("SS:      0x%llx\n", frame->ss);
    serial_puts("\nGeneral Registers:\n");
    serial_printf("RAX: 0x%llx  RBX: 0x%llx  RCX: 0x%llx  RDX: 0x%llx\n",
                  frame->rax, frame->rbx, frame->rcx, frame->rdx);
    serial_printf("RSI: 0x%llx  RDI: 0x%llx  RBP: 0x%llx  RSP: 0x%llx\n",
                  frame->rsi, frame->rdi, frame->rbp, frame->rsp);
    serial_printf("R8:  0x%llx  R9:  0x%llx  R10: 0x%llx  R11: 0x%llx\n",
                  frame->r8, frame->r9, frame->r10, frame->r11);
    serial_printf("R12: 0x%llx  R13: 0x%llx  R14: 0x%llx  R15: 0x%llx\n",
                  frame->r12, frame->r13, frame->r14, frame->r15);

    // For page fault, also print CR2
    if (vector == EX_PF) {
        u64 cr2;
        __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
        serial_printf("CR2 (fault addr): 0x%llx\n", cr2);
        serial_printf("Error code decode: P=%u W/R=%u U/S=%u RSVD=%u I/D=%u\n",
                      frame->error_code & 1,
                      (frame->error_code >> 1) & 1,
                      (frame->error_code >> 2) & 1,
                      (frame->error_code >> 3) & 1,
                      (frame->error_code >> 4) & 1);
    }

    // Draw panic screen if graphics initialized
    if (g_fb && g_gfx && g_font) {
        char msg[256];
        snprintf(msg, sizeof(msg), "Exception: %s (vector %u)", name, vector);
        panic_screen_draw(frame, msg);
    }

    serial_puts("\nSystem halted.\n");
    serial_puts("========================================\n\n");

    // Halt forever
    while (1) {
        __asm__ volatile ("hlt");
    }
}

void isr_divide_error(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_DE], EX_DE);
}

void isr_debug(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_DB], EX_DB);
}

void isr_nmi(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_NMI], EX_NMI);
}

void isr_breakpoint(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_BP], EX_BP);
}

void isr_overflow(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_OF], EX_OF);
}

void isr_bound_range(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_BR], EX_BR);
}

void isr_invalid_opcode(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_UD], EX_UD);
}

void isr_device_not_available(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_NM], EX_NM);
}

void isr_double_fault(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_DF], EX_DF);
}

void isr_invalid_tss(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_TS], EX_TS);
}

void isr_segment_not_present(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_NP], EX_NP);
}

void isr_stack_segment_fault(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_SS], EX_SS);
}

void isr_general_protection(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_GP], EX_GP);
}

void isr_page_fault(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_PF], EX_PF);
}

void isr_fpu_exception(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_MF], EX_MF);
}

void isr_alignment_check(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_AC], EX_AC);
}

void isr_machine_check(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_MC], EX_MC);
}

void isr_simd_exception(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_XM], EX_XM);
}

void isr_virtualization(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_VE], EX_VE);
}

void isr_control_protection(struct cpu_state* frame) {
    exception_common(frame, exception_names[EX_CP], EX_CP);
}

// ============================================================================
// IRQ Handlers
// ============================================================================

void irq_timer(struct cpu_state* frame) {
    (void)frame;
    g_timer_ticks++;
    pic_send_eoi(0);
}

void irq_keyboard(struct cpu_state* frame) {
    (void)frame;
    // Keyboard driver will handle the actual scancode reading
    pic_send_eoi(1);
}

void irq_mouse(struct cpu_state* frame) {
    (void)frame;
    // Mouse driver will handle the actual packet reading
    pic_send_eoi(12);
}

void irq_spurious(struct cpu_state* frame) {
    (void)frame;
    // Spurious IRQ - check if it's master IRQ7 or slave IRQ15
    u8 isr_master = inb(PIC1_CMD);  // Read ISR
    u8 isr_slave = inb(PIC2_CMD);

    // Master IRQ7 (vector 39) spurious check
    if (!(isr_master & 0x80)) {
        // Spurious master IRQ7 - don't send EOI to master
        return;
    }

    // Slave IRQ15 (vector 47) spurious check
    if (!(isr_slave & 0x80)) {
        // Spurious slave IRQ15 - send EOI to master only
        outb(PIC1_CMD, PIC_EOI);
        return;
    }

    // Real interrupt - send EOI to both
    pic_send_eoi(frame->vector - IRQ_BASE);
}

// ============================================================================
// Panic Screen (Graphical)
// ============================================================================

#define PANIC_BG       0xFF070B0E  // Obsidian
#define PANIC_RED      0xFFEF4444  // Danger red
#define PANIC_TEXT     0xFFF4F7FB  // Primary text
#define PANIC_TEXT_DIM 0xFF94A3B8  // Secondary text

void panic_screen_draw(struct cpu_state* frame, const char* message) {
    if (!g_fb || !g_gfx || !g_font) return;

    // Clear to obsidian
    graphics_clear(g_gfx, PANIC_BG);

    i32 cx = (i32)(g_fb->width / 2);
    i32 cy = (i32)(g_fb->height / 2);

    // Draw a central panel
    i32 panel_w = 900;
    i32 panel_h = 500;
    i32 panel_x = cx - panel_w / 2;
    i32 panel_y = cy - panel_h / 2;

    // Panel background (elevated surface with alpha)
    graphics_fill_rounded_rect(g_gfx, (struct rect){panel_x, panel_y, (u32)panel_w, (u32)panel_h}, 14, 0xF016222C);
    // Border
    graphics_draw_rounded_rect(g_gfx, (struct rect){panel_x, panel_y, (u32)panel_w, (u32)panel_h}, 14, PANIC_RED);

    // Title
    graphics_draw_text_centered(g_gfx, g_font, 48, cx, panel_y + 40, "KERNEL PANIC", PANIC_RED);

    // Message
    graphics_draw_text_centered(g_gfx, g_font, 24, cx, panel_y + 110, message, PANIC_TEXT);

    // Register dump
    char buf[256];
    i32 y = panel_y + 160;
    i32 x_left = panel_x + 40;

    snprintf(buf, sizeof(buf), "RIP:  0x%llx", frame->rip);
    graphics_draw_text(g_gfx, g_font, 16, x_left, y, buf, PANIC_TEXT_DIM); y += 28;
    snprintf(buf, sizeof(buf), "RSP:  0x%llx", frame->rsp);
    graphics_draw_text(g_gfx, g_font, 16, x_left, y, buf, PANIC_TEXT_DIM); y += 28;
    snprintf(buf, sizeof(buf), "RFLAGS: 0x%llx", frame->rflags);
    graphics_draw_text(g_gfx, g_font, 16, x_left, y, buf, PANIC_TEXT_DIM); y += 28;
    snprintf(buf, sizeof(buf), "Error:  0x%llx", frame->error_code);
    graphics_draw_text(g_gfx, g_font, 16, x_left, y, buf, PANIC_TEXT_DIM); y += 28;
    snprintf(buf, sizeof(buf), "RAX: 0x%llx  RBX: 0x%llx", frame->rax, frame->rbx);
    graphics_draw_text(g_gfx, g_font, 16, x_left, y, buf, PANIC_TEXT_DIM); y += 28;
    snprintf(buf, sizeof(buf), "RCX: 0x%llx  RDX: 0x%llx", frame->rcx, frame->rdx);
    graphics_draw_text(g_gfx, g_font, 16, x_left, y, buf, PANIC_TEXT_DIM); y += 28;
    snprintf(buf, sizeof(buf), "RSI: 0x%llx  RDI: 0x%llx", frame->rsi, frame->rdi);
    graphics_draw_text(g_gfx, g_font, 16, x_left, y, buf, PANIC_TEXT_DIM); y += 28;
    snprintf(buf, sizeof(buf), "RBP: 0x%llx  R8:  0x%llx", frame->rbp, frame->r8);
    graphics_draw_text(g_gfx, g_font, 16, x_left, y, buf, PANIC_TEXT_DIM); y += 28;
    snprintf(buf, sizeof(buf), "R9:  0x%llx  R10: 0x%llx", frame->r9, frame->r10);
    graphics_draw_text(g_gfx, g_font, 16, x_left, y, buf, PANIC_TEXT_DIM); y += 28;
    snprintf(buf, sizeof(buf), "R11: 0x%llx  R12: 0x%llx", frame->r11, frame->r12);
    graphics_draw_text(g_gfx, g_font, 16, x_left, y, buf, PANIC_TEXT_DIM); y += 28;
    snprintf(buf, sizeof(buf), "R13: 0x%llx  R14: 0x%llx", frame->r13, frame->r14);
    graphics_draw_text(g_gfx, g_font, 16, x_left, y, buf, PANIC_TEXT_DIM); y += 28;
    snprintf(buf, sizeof(buf), "R15: 0x%llx", frame->r15);
    graphics_draw_text(g_gfx, g_font, 16, x_left, y, buf, PANIC_TEXT_DIM); y += 28;

    // CR2 for page faults
    if (frame->vector == EX_PF) {
        u64 cr2;
        __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
        y += 10;
        snprintf(buf, sizeof(buf), "CR2 (fault addr): 0x%llx", cr2);
        graphics_draw_text(g_gfx, g_font, 16, x_left, y, buf, PANIC_TEXT_DIM);
    }

    // Present to screen
    framebuffer_present_full(g_fb);
}

// ============================================================================
// Common C Dispatchers (called from isr_stubs.S)
// ============================================================================

void isr_dispatch(struct cpu_state* frame) {
    switch (frame->vector) {
        case EX_DE: isr_divide_error(frame); break;
        case EX_DB: isr_debug(frame); break;
        case EX_NMI: isr_nmi(frame); break;
        case EX_BP: isr_breakpoint(frame); break;
        case EX_OF: isr_overflow(frame); break;
        case EX_BR: isr_bound_range(frame); break;
        case EX_UD: isr_invalid_opcode(frame); break;
        case EX_NM: isr_device_not_available(frame); break;
        case EX_DF: isr_double_fault(frame); break;
        case EX_TS: isr_invalid_tss(frame); break;
        case EX_NP: isr_segment_not_present(frame); break;
        case EX_SS: isr_stack_segment_fault(frame); break;
        case EX_GP: isr_general_protection(frame); break;
        case EX_PF: isr_page_fault(frame); break;
        case EX_MF: isr_fpu_exception(frame); break;
        case EX_AC: isr_alignment_check(frame); break;
        case EX_MC: isr_machine_check(frame); break;
        case EX_XM: isr_simd_exception(frame); break;
        case EX_VE: isr_virtualization(frame); break;
        case EX_CP: isr_control_protection(frame); break;
        default: {
            const char* name = (frame->vector < sizeof(exception_names) / sizeof(exception_names[0]))
                                   ? exception_names[frame->vector]
                                   : "Unknown Exception";
            exception_common(frame, name, (u8)frame->vector);
            break;
        }
    }
}

void irq_dispatch(struct cpu_state* frame) {
    if (frame->vector >= IRQ_BASE && frame->vector < IRQ_BASE + 16) {
        u8 irq = (u8)(frame->vector - IRQ_BASE);
        if (g_irq_handlers[irq]) {
            g_irq_handlers[irq](frame);
            return;
        }
    }
    irq_spurious(frame);
}

// ============================================================================
// Graphics context setup (called from kernel)
// ============================================================================

void interrupt_set_graphics(struct framebuffer* fb, struct graphics_context* gfx, struct font* font) {
    g_fb = fb;
    g_gfx = gfx;
    g_font = font;
}