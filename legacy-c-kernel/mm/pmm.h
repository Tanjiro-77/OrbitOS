/*
 * OrbitOS Physical Memory Manager (PMM)
 * Bitmap allocator from multiboot memory map
 */

#ifndef PMM_H
#define PMM_H

#include <stdint.h>
#include "kernel.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Constants
// ============================================================================

#define PAGE_SIZE       4096
#define PAGE_SHIFT      12

// Memory types from multiboot
#define MEM_TYPE_AVAILABLE      1  // Usable RAM
#define MEM_TYPE_RESERVED       2  // Reserved, don't use
#define MEM_TYPE_ACPI_RECLAIM   3  // ACPI reclaimable
#define MEM_TYPE_ACPI_NVS       4  // ACPI NVS
#define MEM_TYPE_BAD            5  // Bad memory

// ============================================================================
// PMM State
// ============================================================================

// Bitmap-based allocator: 1 bit per page
// Each u64 in bitmap tracks 64 pages (256 KiB)
struct pmm_state {
    u64* bitmap;           // Bitmap array
    u64 bitmap_pages;      // Number of u64 entries in bitmap
    u64 total_pages;       // Total physical pages
    u64 free_pages;        // Free pages count
    u64 used_pages;        // Used pages count
    u64 max_addr;          // Highest physical address
    u64 kernel_end;        // End of kernel (physical)
    int initialized;
};

extern struct pmm_state g_pmm;

// ============================================================================
// Functions
// ============================================================================

// Initialize PMM from multiboot memory map
void pmm_init(u64 mmap_count, struct multiboot_mmap_entry_raw* entries, u64 kernel_phys_end);

// Allocate a single physical page (4 KiB), returns physical address or 0 on failure
u64 pmm_alloc_page(void);

// Allocate multiple contiguous physical pages, returns base physical address or 0
u64 pmm_alloc_pages(u64 count);

// Free a single physical page
void pmm_free_page(u64 phys_addr);

// Free multiple contiguous physical pages
void pmm_free_pages(u64 phys_addr, u64 count);

// Reserve a region of physical memory (mark as used)
void pmm_reserve_region(u64 phys_addr, u64 size);

// Get memory statistics
u64 pmm_get_total_memory(void);    // In bytes
u64 pmm_get_free_memory(void);     // In bytes
u64 pmm_get_used_memory(void);     // In bytes

// Debug: print memory map
void pmm_print_map(void);

// Check if a physical address is valid/available
int pmm_is_free(u64 phys_addr);

#ifdef __cplusplus
}
#endif

#endif // PMM_H