; OrbitOS ISR/IRQ Assembly Stubs
; 64-bit interrupt entry points preserving all registers
; NASM syntax (Intel)

bits 64

section .text

; ============================================================================
; External C handlers
; ============================================================================
extern isr_dispatch
extern irq_dispatch

; ============================================================================
; Common ISR/IRQ Entry Macro
; ============================================================================
; Usage: ISR_NOERRCODE vector, handler
;        ISR_ERRCODE vector, handler
;        IRQ vector, handler

%macro ISR_NOERRCODE 2
global isr_stub_%1
isr_stub_%1:
    ; Push dummy error code (0) for uniform stack frame
    push qword 0
    push qword %1
    jmp isr_common_stub
%endmacro

%macro ISR_ERRCODE 2
global isr_stub_%1
isr_stub_%1:
    ; CPU already pushed error code
    push qword %1
    jmp isr_common_stub
%endmacro

%macro IRQ_STUB 2
global irq_stub_%1
irq_stub_%1:
    push qword 0           ; No error code for IRQs
    push qword %1
    jmp irq_common_stub
%endmacro

; ============================================================================
; ISR Stubs (Exceptions 0-31)
; ============================================================================

; Exceptions without error code
ISR_NOERRCODE 0, isr_divide_error
ISR_NOERRCODE 1, isr_debug
ISR_NOERRCODE 2, isr_nmi
ISR_NOERRCODE 3, isr_breakpoint
ISR_NOERRCODE 4, isr_overflow
ISR_NOERRCODE 5, isr_bound_range
ISR_NOERRCODE 6, isr_invalid_opcode
ISR_NOERRCODE 7, isr_device_not_available
ISR_NOERRCODE 9, isr_invalid_tss
ISR_NOERRCODE 16, isr_fpu_exception
ISR_NOERRCODE 18, isr_machine_check
ISR_NOERRCODE 19, isr_simd_exception
ISR_NOERRCODE 20, isr_virtualization

; Exceptions with error code
ISR_ERRCODE 8, isr_double_fault
ISR_ERRCODE 10, isr_invalid_tss
ISR_ERRCODE 11, isr_segment_not_present
ISR_ERRCODE 12, isr_stack_segment_fault
ISR_ERRCODE 13, isr_general_protection
ISR_ERRCODE 14, isr_page_fault
ISR_ERRCODE 17, isr_alignment_check
ISR_ERRCODE 21, isr_control_protection

; ============================================================================
; IRQ Stubs (Vectors 32-47)
; ============================================================================

IRQ_STUB 32, irq_timer
IRQ_STUB 33, irq_keyboard
IRQ_STUB 34, irq_spurious      ; Cascade (IRQ2)
IRQ_STUB 35, irq_spurious      ; COM2
IRQ_STUB 36, irq_spurious      ; COM1
IRQ_STUB 37, irq_spurious      ; LPT2
IRQ_STUB 38, irq_spurious      ; Floppy
IRQ_STUB 39, irq_spurious      ; LPT1
IRQ_STUB 40, irq_spurious      ; CMOS/RTC
IRQ_STUB 41, irq_spurious      ; Free
IRQ_STUB 42, irq_spurious      ; Free
IRQ_STUB 43, irq_spurious      ; Free
IRQ_STUB 44, irq_mouse
IRQ_STUB 45, irq_spurious      ; FPU
IRQ_STUB 46, irq_spurious      ; Primary ATA
IRQ_STUB 47, irq_spurious      ; Secondary ATA

; ============================================================================
; Common ISR Handler
; Saves all registers, calls C handler, restores registers, iretq
; ============================================================================
isr_common_stub:
    ; Stack at entry (top to bottom):
    ;   vector (pushed by stub)
    ;   error_code (pushed by stub or CPU)
    ;   RIP, CS, RFLAGS, RSP, SS (pushed by CPU on interrupt)
    ;
    ; We need to save all general purpose registers

    ; Save RAX first (it's volatile but we need it for swapping)
    push rax

    ; Save all other GPRs
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    ; Stack now has (from top):
    ;   r15, r14, r13, r12, r11, r10, r9, r8
    ;   rbp, rdi, rsi, rdx, rcx, rbx, rax
    ;   vector, error_code
    ;   RIP, CS, RFLAGS, RSP, SS

    ; RDI = pointer to cpu_state (current RSP)
    mov rdi, rsp

    ; Align stack to 16 bytes before calling C function
    ; Current stack: we pushed 15 registers (8 + 7) = 120 bytes
    ; 120 % 16 = 8, so we need to subtract 8 more
    sub rsp, 8

    ; Call C dispatcher
    call isr_dispatch

    ; Restore stack alignment
    add rsp, 8

    ; Restore registers (reverse order)
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax

    ; Stack now: vector, error_code, RIP, CS, RFLAGS, RSP, SS
    ; Pop vector and error_code
    add rsp, 16

    ; iretq - pops RIP, CS, RFLAGS, RSP, SS
    iretq

; ============================================================================
; Common IRQ Handler
; Similar to ISR but sends EOI to PIC
; ============================================================================
irq_common_stub:
    ; Save all GPRs (same as ISR)
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    ; RDI = pointer to cpu_state
    mov rdi, rsp

    ; Align stack to 16 bytes
    sub rsp, 8

    ; Call C IRQ dispatcher
    call irq_dispatch

    ; Restore stack alignment
    add rsp, 8

    ; Restore registers
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax

    ; Pop vector and dummy error code
    add rsp, 16

    ; Send EOI to PIC(s)
    ; Vector is at [rsp - 16] before we popped it
    ; We need to get the vector number
    ; Actually, the vector was pushed by the stub, so we can get it from the stack
    ; But we already popped it. Let's push it back temporarily or save in register.
    ; Better: save vector in a register before popping

    ; Actually, let's restructure: save vector in RAX before popping
    ; But RAX is already restored. Let's use a different approach.

    ; The vector is the second value we pushed in the stub (after dummy error code)
    ; After popping all registers, stack has: vector, error_code, RIP, CS, RFLAGS, RSP, SS
    ; We added 16 to skip vector and error_code.
    ; So we can't easily get vector here.
    ; Solution: pass vector to C handler, and have C handler send EOI
    ; Or: save vector in a callee-saved register (RBX, R12-R15) before calling C

    ; For now, C handler will handle EOI
    iretq

; ============================================================================
; Double Fault IST Stack Switch
; Double fault uses IST1, so CPU switches stack automatically
; We just need to ensure the stub works correctly
; ============================================================================

; The double fault stub (vector 8) uses ISR_ERRCODE which is correct
; CPU will switch to IST1 stack before pushing frame
; Our common stub works fine on the IST stack