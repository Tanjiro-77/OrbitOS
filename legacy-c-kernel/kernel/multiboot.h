/*
 * OrbitOS Multiboot2 Tag Parser
 * Parses multiboot2 info structure passed by GRUB
 */

#ifndef MULTIBOOT_H
#define MULTIBOOT_H

#include <stdint.h>
#include "kernel.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Multiboot2 Tag Types
// ============================================================================

#define MULTIBOOT_TAG_TYPE_END              0
#define MULTIBOOT_TAG_TYPE_CMDLINE          1
#define MULTIBOOT_TAG_TYPE_BOOT_LOADER_NAME 2
#define MULTIBOOT_TAG_TYPE_MODULE           3
#define MULTIBOOT_TAG_TYPE_BASIC_MEMINFO    4
#define MULTIBOOT_TAG_TYPE_BOOTDEV          5
#define MULTIBOOT_TAG_TYPE_MMAP             6
#define MULTIBOOT_TAG_TYPE_VBE              7
#define MULTIBOOT_TAG_TYPE_FRAMEBUFFER      8
#define MULTIBOOT_TAG_TYPE_ELF_SECTIONS     9
#define MULTIBOOT_TAG_TYPE_APM              10
#define MULTIBOOT_TAG_TYPE_EFI32            11
#define MULTIBOOT_TAG_TYPE_EFI64            12
#define MULTIBOOT_TAG_TYPE_SMBIOS           13
#define MULTIBOOT_TAG_TYPE_ACPI_OLD         14
#define MULTIBOOT_TAG_TYPE_ACPI_NEW         15
#define MULTIBOOT_TAG_TYPE_NETWORK          16
#define MULTIBOOT_TAG_TYPE_EFI_MMAP         17
#define MULTIBOOT_TAG_TYPE_EFI_BS           18
#define MULTIBOOT_TAG_TYPE_EFI32_IH         19
#define MULTIBOOT_TAG_TYPE_EFI64_IH         20
#define MULTIBOOT_TAG_TYPE_LOAD_BASE_ADDR   21

// Module tag structure
struct multiboot_tag_module {
    u32 type;
    u32 size;
    u64 mod_start;
    u64 mod_end;
    char cmdline[];
};

// Memory map entry types
#define MULTIBOOT_MEMORY_AVAILABLE          1
#define MULTIBOOT_MEMORY_RESERVED           2
#define MULTIBOOT_MEMORY_ACPI_RECLAIM       3
#define MULTIBOOT_MEMORY_ACPI_NVS           4
#define MULTIBOOT_MEMORY_BAD                5

// Framebuffer types
#define MULTIBOOT_FRAMEBUFFER_TYPE_INDEXED  0
#define MULTIBOOT_FRAMEBUFFER_TYPE_RGB      1
#define MULTIBOOT_FRAMEBUFFER_TYPE_EGA_TEXT 2

// ============================================================================
// Parsed Multiboot Info
// ============================================================================

struct multiboot_parsed {
    const char* bootloader_name;
    const char* command_line;
    struct framebuffer_info framebuffer;
    struct multiboot_mmap_entry_raw* mmap_entries;
    u32 mmap_count;
    u64 mmap_total_size;
    u64 load_base_addr;
    u64 kernel_phys_end;  // End of kernel physical memory
};

// ============================================================================
// Functions
// ============================================================================

// Parse multiboot2 info structure at physical address ptr
// Returns 0 on success, -1 on error
int multiboot_parse(u64 mboot_ptr, struct multiboot_parsed* out);

// Find a specific tag in the multiboot info
struct multiboot_tag* multiboot_find_tag(u64 mboot_ptr, u32 type);

// Print parsed info to serial
void multiboot_print_info(const struct multiboot_parsed* info);

#ifdef __cplusplus
}
#endif

#endif // MULTIBOOT_H