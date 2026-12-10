/*
 * OrbitOS Kernel Linker Script
 * x86_64 Multiboot2 kernel with higher-half identity mapping
 */

ENTRY(_start)

SECTIONS
{
    /* Multiboot2 header MUST be within first 32 KiB of the FILE */
    /* Place it at the very beginning of the ELF */
    .multiboot ALIGN(8) :
    {
        *(.multiboot)
    }

    /* Kernel loaded at 1 MiB (0x100000) by GRUB Multiboot2 */
    . = 1M;

    /* Read-only text section */
    .text ALIGN(4K) :
    {
        *(.text.*)
        *(.text)
        *(.rodata*)
    }

    /* Read-only data */
    .rodata ALIGN(4K) :
    {
        *(.rodata*)
    }

    /* Read-write data */
    .data ALIGN(4K) :
    {
        *(.data*)
    }

    /* BSS (zero-initialized) */
    .bss ALIGN(4K) :
    {
        _bss_start = .;
        *(.bss*)
        *(COMMON)
        _bss_end = .;
    }

    /* Kernel stack (16-byte aligned, 64 KiB) */
    . = ALIGN(16);
    _stack_bottom = .;
    . += 64K;
    _stack_top = .;

    /* Page tables (identity map first 4 GiB with 2 MiB huge pages) */
    /* PML4: 1 page (4 KiB) */
    . = ALIGN(4K);
    _pml4 = .;
    . += 4K;

    /* PDPT: 1 page (4 KiB) - covers 512 GiB, we only need first entry */
    . = ALIGN(4K);
    _pdpt = .;
    . += 4K;

    /* PD: 512 pages (2 MiB each = 1 GiB per PDPT entry, we need 4 PD pages for 4 GiB) */
    . = ALIGN(4K);
    _pd = .;
    . += 4K * 4;  /* 4 PD pages = 4 * 512 * 2MiB = 4 GiB */

    /* End of kernel image */
    _kernel_end = .;

    /* Discard sections */
    /DISCARD/ :
    {
        *(.eh_frame)
        *(.comment)
        *(.note*)
    }
}