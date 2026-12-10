; OrbitOS Boot Assembly
; Multiboot2 header + 32-bit Protected Mode -> 64-bit Long Mode transition
; NASM syntax (Intel)

bits 32

section .multiboot

; ============================================================================
; Multiboot2 Header
; Must be 8-byte aligned within first 32 KiB of kernel image
; ============================================================================

align 8

multiboot_header_start:
    ; Magic number (Multiboot2)
    dd 0xE85250D6              ; magic
    dd 0                       ; architecture: 0 = i386 (protected mode entry)
    dd multiboot_header_end - multiboot_header_start  ; header length
    dd 0x100000000 - (0xE85250D6 + 0 + (multiboot_header_end - multiboot_header_start))  ; checksum

; --- Tag: Framebuffer Request (type 0x05, flags=0 for linear) ---
; Multiboot2 Tag type 5: framebuffer
; struct {
;     uint32_t type;      // 5
;     uint32_t flags;     // 0 = linear graphics
;     uint32_t size;      // total tag size (24 bytes)
;     uint32_t width;     // pixels
;     uint32_t height;    // pixels
;     uint32_t depth;     // bits per pixel
; }
align 8
    dd 5                       ; type: MULTIBOOT_TAG_TYPE_FRAMEBUFFER = 5
    dd 0                       ; flags = 0 (linear graphics)
    dd 24                      ; size (12 header + 12 data = 24 bytes)
framebuffer_tag_start:
    dd 1280                    ; width
    dd 720                     ; height
    dd 32                      ; depth (bits per pixel)
framebuffer_tag_end:

; --- Tag: Memory Map Request ---
align 8
    dd 6                       ; type: MULTIBOOT_TAG_TYPE_MEMORY_MAP = 6
    dd 0                       ; flags
    dd 16                      ; size (8 header + 8 data)
    dd 64                      ; entries size (must be 64 for x86-64 memmap)

; --- Tag: Boot Loader Name Request ---
align 8
    dd 7                       ; type: MULTIBOOT_TAG_TYPE_BOOT_LOADER_NAME = 7
    dd 0                       ; flags
    dd 8                       ; size

; --- Tag: Command Line Request ---
align 8
    dd 8                       ; type: MULTIBOOT_TAG_TYPE_CMDLINE = 8
    dd 0                       ; flags
    dd 8                       ; size

; --- Tag: End ---
align 8
    dd 0                       ; type: MULTIBOOT_TAG_TYPE_END = 0
    dd 0                       ; flags
    dd 8                       ; size

multiboot_header_end:

; ============================================================================
; 32-bit Entry Point (_start)
; Called by GRUB in 32-bit protected mode with:
;   EAX = 0x36D76289 (Multiboot2 magic)
;   EBX = pointer to Multiboot2 info structure (physical address)
; ============================================================================

section .text
global _start
_start:
    ; ------------------------------------------------------------------------
    ; Verify Multiboot2 magic
    ; ------------------------------------------------------------------------
    cmp eax, 0x36D76289
    jne .multiboot_magic_fail

    ; Save Multiboot2 info pointer (EBX) - will be passed to kernel_main
    mov [multiboot_info_ptr], ebx

    ; ------------------------------------------------------------------------
    ; Disable interrupts early
    ; ------------------------------------------------------------------------
    cli

    ; ------------------------------------------------------------------------
    ; Setup temporary stack (we're at 1MiB, use area below for stack)
    ; ------------------------------------------------------------------------
    mov esp, 0x100000          ; 1 MiB stack top (grows down)

    ; ------------------------------------------------------------------------
    ; Verify CPU supports long mode (CPUID 0x80000001:EDX[29])
    ; ------------------------------------------------------------------------
    mov eax, 0x80000000
    cpuid
    cmp eax, 0x80000001
    jb .no_long_mode

    mov eax, 0x80000001
    cpuid
    test edx, (1 << 29)        ; LM bit
    jz .no_long_mode

    ; ------------------------------------------------------------------------
    ; Verify CPU supports 1GiB pages (optional, for future use)
    ; CPUID 0x80000001:EDX[26] = Page1GB
    ; ------------------------------------------------------------------------
    test edx, (1 << 26)
    ; Not required, just note availability

    ; ------------------------------------------------------------------------
    ; Setup Identity Page Tables (First 4 GiB with 2 MiB huge pages)
    ; PML4 -> PDPT -> PD (512 entries each, 2 MiB pages)
    ; ------------------------------------------------------------------------

    ; Zero page table memory (PML4 + PDPT + 4 PD pages = 6 pages = 24 KiB)
    mov edi, _pml4
    mov ecx, 6 * 1024 / 4      ; 6 pages * 4 KiB / 4 bytes per dword
    xor eax, eax
    rep stosd

    ; PML4[0] = PDPT | PRESENT | WRITABLE
    mov eax, _pdpt
    or eax, 0x3                ; PRESENT | WRITABLE
    mov [_pml4], eax

    ; PDPT[0..3] = PD[0..3] | PRESENT | WRITABLE
    ; Each PD covers 1 GiB (512 * 2 MiB), so 4 PDs cover 4 GiB
    mov ecx, 4
    mov edi, _pdpt
    mov esi, _pd
.pdpt_loop:
    mov eax, esi
    or eax, 0x3                ; PRESENT | WRITABLE
    mov [edi], eax
    add esi, 4096              ; Next PD page (4 KiB)
    add edi, 8                 ; Next PDPT entry
    loop .pdpt_loop

    ; PD entries: 2 MiB pages covering 0..4 GiB
    ; Each PD has 512 entries, 4 PDs = 2048 entries = 4 GiB
    mov ecx, 2048              ; Total 2 MiB pages in 4 GiB
    mov edi, _pd
    mov eax, 0x83              ; PRESENT | WRITABLE | HUGE_PAGE (2 MiB)
.pd_loop:
    mov [edi], eax
    add eax, 0x200000          ; +2 MiB per entry
    add edi, 8
    loop .pd_loop

    ; ------------------------------------------------------------------------
    ; Load PML4 into CR3
    ; ------------------------------------------------------------------------
    mov eax, _pml4
    mov cr3, eax

    ; ------------------------------------------------------------------------
    ; Enable PAE (CR4.PAE = bit 5)
    ; ------------------------------------------------------------------------
    mov eax, cr4
    or eax, (1 << 5)
    mov cr4, eax

    ; ------------------------------------------------------------------------
    ; Enable Long Mode (EFER.LME = bit 8)
    ; ------------------------------------------------------------------------
    mov ecx, 0xC0000080        ; EFER MSR
    rdmsr
    or eax, (1 << 8)           ; LME
    wrmsr

    ; ------------------------------------------------------------------------
    ; Enable Paging (CR0.PG = bit 31)
    ; ------------------------------------------------------------------------
    mov eax, cr0
    or eax, (1 << 31)
    mov cr0, eax

    ; ------------------------------------------------------------------------
    ; At this point we're in 64-bit mode with identity-mapped first 4 GiB
    ; Far jump to 64-bit code segment
    ; ------------------------------------------------------------------------
    lgdt [gdt64.pointer]
    jmp (gdt64.code - gdt64):long_mode_start

; ============================================================================
; Error handlers (32-bit)
; ============================================================================
.multiboot_magic_fail:
    ; Print 'M' to serial (COM1) and halt
    mov dx, 0x3F8
    mov al, 'M'
    out dx, al
    jmp $

.no_long_mode:
    mov dx, 0x3F8
    mov al, 'L'
    out dx, al
    jmp $

; ============================================================================
; GDT for 64-bit mode
; ============================================================================
align 8
gdt64:
    .null:
        dq 0x0000000000000000

    .code:                      ; 64-bit code segment
        dq 0x00AF9A000000FFFF  ; Present, Ring 0, Code, Execute/Read, L=1, D/B=0, G=1

    .data:                      ; 64-bit data segment (L=0, D/B=0, G=1 for 64-bit mode)
        dq 0x00AF92000000FFFF  ; Present, Ring 0, Data, Read/Write

    .user_code:                 ; User mode code (future)
        dq 0x00AFFB000000FFFF  ; Present, Ring 3, Code, Execute/Read, 64-bit

    .user_data:                 ; User mode data (future)
        dq 0x00AFF3000000FFFF  ; Present, Ring 3, Data, Read/Write

    .tss:                       ; TSS (future)
        dq 0x0000000000000000
        dq 0x0000000000000000

    .pointer:
        dw $ - gdt64 - 1       ; Limit
        dq gdt64               ; Base

; ============================================================================
; 64-bit Entry Point
; ============================================================================
bits 64

section .text

long_mode_start:
    ; ------------------------------------------------------------------------
    ; Setup 64-bit data segments
    ; ------------------------------------------------------------------------
    mov ax, gdt64.data - gdt64
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    ; ------------------------------------------------------------------------
    ; Setup 16-byte aligned kernel stack
    ; ------------------------------------------------------------------------
    mov rsp, _stack_top

    ; ------------------------------------------------------------------------
    ; Zero BSS section
    ; ------------------------------------------------------------------------
    extern _bss_start, _bss_end
    mov rdi, _bss_start
    mov rcx, _bss_end
    sub rcx, rdi
    shr rcx, 3                 ; Count in 64-bit words
    xor rax, rax
    rep stosq

    ; ------------------------------------------------------------------------
    ; Call kernel_main(multiboot_info_ptr, magic)
    ; RDI = multiboot info pointer (zero-extended from 32-bit)
    ; RSI = magic value
    ; ------------------------------------------------------------------------
    mov rdi, [rel multiboot_info_ptr]
    mov rsi, 0x36D76289
    extern kernel_main
    call kernel_main

    ; ------------------------------------------------------------------------
    ; kernel_main should never return. If it does, halt.
    ; ------------------------------------------------------------------------
.halt:
    hlt
    jmp .halt

; ============================================================================
; Data
; ============================================================================
section .data
align 8
multiboot_info_ptr: dq 0

; BSS symbols (defined in linker script)
extern _bss_start, _bss_end
extern _pml4, _pdpt, _pd, _stack_top