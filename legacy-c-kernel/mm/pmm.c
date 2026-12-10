/*
 * OrbitOS Physical Memory Manager (PMM) Implementation
 * Bitmap allocator from multiboot memory map
 */

#include "pmm.h"
#include "serial.h"
#include "kernel.h"
#include "string.h"
#include "multiboot.h"

// ============================================================================
// Global State
// ============================================================================

struct pmm_state g_pmm = {0};

// ============================================================================
// Bitmap Operations
// ============================================================================

static inline void bitmap_set(u64* bitmap, u64 bit) {
    bitmap[bit / 64] |= (1ULL << (bit % 64));
}

static inline void bitmap_clear(u64* bitmap, u64 bit) {
    bitmap[bit / 64] &= ~(1ULL << (bit % 64));
}

static inline int bitmap_test(u64* bitmap, u64 bit) {
    return (bitmap[bit / 64] & (1ULL << (bit % 64))) != 0;
}

// Find first zero bit starting from 'start', up to 'limit' (exclusive)
// Returns index or -1 if not found
static i64 bitmap_find_free(u64* bitmap, u64 start, u64 limit) {
    u64 start_word = start / 64;
    u64 limit_word = (limit + 63) / 64;

    for (u64 word_idx = start_word; word_idx < limit_word; word_idx++) {
        u64 word = bitmap[word_idx];
        if (word != ~0ULL) {
            // This word has at least one free bit
            for (int bit = 0; bit < 64; bit++) {
                u64 bit_idx = word_idx * 64 + bit;
                if (bit_idx >= limit) return -1;
                if (bit_idx < start) continue;
                if ((word & (1ULL << bit)) == 0) {
                    return (i64)bit_idx;
                }
            }
        }
    }
    return -1;
}

// Find first sequence of 'count' zero bits starting from 'start'
// Returns index or -1 if not found
static i64 bitmap_find_free_range(u64* bitmap, u64 start, u64 limit, u64 count) {
    if (count == 0) return -1;
    if (count == 1) return bitmap_find_free(bitmap, start, limit);

    u64 end_limit = limit - count + 1;
    for (u64 i = start; i < end_limit; i++) {
        if (!bitmap_test(bitmap, i)) {
            // Found potential start, check if range is free
            int free = 1;
            for (u64 j = 1; j < count; j++) {
                if (bitmap_test(bitmap, i + j)) {
                    free = 0;
                    i += j;  // Skip ahead
                    break;
                }
            }
            if (free) return (i64)i;
        }
    }
    return -1;
}

// ============================================================================
// PMM Initialization
// ============================================================================

void pmm_init(u64 mmap_count, struct multiboot_mmap_entry_raw* entries, u64 kernel_phys_end) {
    memset(&g_pmm, 0, sizeof(g_pmm));
    g_pmm.kernel_end = kernel_phys_end;

    if (!entries || mmap_count == 0) {
        serial_puts("PMM: No memory map entries!\n");
        return;
    }

    // First pass: find highest address and count total pages
    u64 highest_addr = 0;
    u64 total_pages = 0;

    for (u64 i = 0; i < mmap_count; i++) {
        struct multiboot_mmap_entry_raw* entry = &entries[i];
        if (entry->type == MEM_TYPE_AVAILABLE) {
            u64 region_end = entry->base_addr + entry->length;
            if (region_end > highest_addr) highest_addr = region_end;
            total_pages += entry->length / PAGE_SIZE;
        }
    }

    g_pmm.max_addr = highest_addr;
    g_pmm.total_pages = total_pages;
    g_pmm.bitmap_pages = (total_pages + 63) / 64;

    // Allocate bitmap at the end of kernel (we'll use the first available page after kernel)
    // For simplicity, place bitmap right after kernel
    u64 bitmap_phys = (kernel_phys_end + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    g_pmm.bitmap = (u64*)bitmap_phys;  // Identity mapped in kernel

    // Calculate bitmap size in pages
    u64 bitmap_size = g_pmm.bitmap_pages * sizeof(u64);
    u64 bitmap_pages = (bitmap_size + PAGE_SIZE - 1) / PAGE_SIZE;

    // Clear bitmap (all pages initially free)
    memset(g_pmm.bitmap, 0, bitmap_size);

    // Mark all pages as used initially
    for (u64 i = 0; i < g_pmm.total_pages; i++) {
        bitmap_set(g_pmm.bitmap, i);
    }
    g_pmm.used_pages = g_pmm.total_pages;
    g_pmm.free_pages = 0;

    // Second pass: mark available regions as free
    for (u64 idx = 0; idx < mmap_count; idx++) {
        struct multiboot_mmap_entry_raw* entry = &entries[idx];
        if (entry->type == MEM_TYPE_AVAILABLE) {
            u64 start_page = entry->base_addr / PAGE_SIZE;
            u64 page_count = entry->length / PAGE_SIZE;

            // Don't mark kernel region as free
            u64 kernel_end_page = kernel_phys_end / PAGE_SIZE;
            if (start_page < kernel_end_page) {
                if (start_page + page_count > kernel_end_page) {
                    page_count = start_page + page_count - kernel_end_page;
                    start_page = kernel_end_page;
                } else {
                    continue;
                }
            }

            if (start_page >= g_pmm.total_pages) {
                continue;
            }
            if (start_page + page_count > g_pmm.total_pages) {
                page_count = g_pmm.total_pages - start_page;
            }

            // Don't mark bitmap region as free
            u64 bitmap_start_page = bitmap_phys / PAGE_SIZE;
            u64 bitmap_end_page = bitmap_start_page + bitmap_pages;
            if (start_page < bitmap_end_page && start_page + page_count > bitmap_start_page) {
                // Overlaps with bitmap, split
                if (start_page < bitmap_start_page) {
                    u64 before_count = bitmap_start_page - start_page;
                    for (u64 i = 0; i < before_count; i++) {
                        bitmap_clear(g_pmm.bitmap, start_page + i);
                        g_pmm.used_pages--;
                        g_pmm.free_pages++;
                    }
                }
                if (start_page + page_count > bitmap_end_page) {
                    u64 after_start = bitmap_end_page;
                    u64 after_count = start_page + page_count - bitmap_end_page;
                    for (u64 i = 0; i < after_count; i++) {
                        bitmap_clear(g_pmm.bitmap, after_start + i);
                        g_pmm.used_pages--;
                        g_pmm.free_pages++;
                    }
                }
            } else {
                // No overlap, mark all free
                for (u64 i = 0; i < page_count; i++) {
                    bitmap_clear(g_pmm.bitmap, start_page + i);
                    g_pmm.used_pages--;
                    g_pmm.free_pages++;
                }
            }
        }
    }

    // Mark first page (NULL page) as used to catch NULL pointer derefs
    bitmap_set(g_pmm.bitmap, 0);
    g_pmm.used_pages++;
    g_pmm.free_pages--;

    g_pmm.initialized = 1;

    serial_printf("PMM: Initialized - Total: %u MB, Free: %u MB, Used: %u MB\n",
                  g_pmm.total_pages * 4 / 1024,
                  g_pmm.free_pages * 4 / 1024,
                  g_pmm.used_pages * 4 / 1024);
}

// ============================================================================
// Page Allocation
// ============================================================================

u64 pmm_alloc_page(void) {
    if (!g_pmm.initialized) return 0;
    if (g_pmm.free_pages == 0) return 0;

    i64 page = bitmap_find_free(g_pmm.bitmap, 1, g_pmm.total_pages);  // Skip page 0
    if (page < 0) return 0;

    bitmap_set(g_pmm.bitmap, page);
    g_pmm.used_pages++;
    g_pmm.free_pages--;

    return (u64)page * PAGE_SIZE;
}

u64 pmm_alloc_pages(u64 count) {
    if (!g_pmm.initialized) return 0;
    if (count == 0) return 0;
    if (g_pmm.free_pages < count) return 0;

    i64 page = bitmap_find_free_range(g_pmm.bitmap, 1, g_pmm.total_pages, count);
    if (page < 0) return 0;

    for (u64 i = 0; i < count; i++) {
        bitmap_set(g_pmm.bitmap, page + i);
    }
    g_pmm.used_pages += count;
    g_pmm.free_pages -= count;

    return (u64)page * PAGE_SIZE;
}

// ============================================================================
// Page Freeing
// ============================================================================

void pmm_free_page(u64 phys_addr) {
    if (!g_pmm.initialized) return;
    if (phys_addr == 0) return;

    u64 page = phys_addr / PAGE_SIZE;
    if (page >= g_pmm.total_pages) return;
    if (page == 0) return;  // Never free NULL page

    if (!bitmap_test(g_pmm.bitmap, page)) return;  // Already free

    bitmap_clear(g_pmm.bitmap, page);
    g_pmm.used_pages--;
    g_pmm.free_pages++;
}

void pmm_free_pages(u64 phys_addr, u64 count) {
    if (!g_pmm.initialized) return;
    if (phys_addr == 0 || count == 0) return;

    u64 page = phys_addr / PAGE_SIZE;
    if (page + count > g_pmm.total_pages) return;

    for (u64 i = 0; i < count; i++) {
        if (bitmap_test(g_pmm.bitmap, page + i)) {
            bitmap_clear(g_pmm.bitmap, page + i);
            g_pmm.used_pages--;
            g_pmm.free_pages++;
        }
    }
}

// ============================================================================
// Region Reservation
// ============================================================================

void pmm_reserve_region(u64 phys_addr, u64 size) {
    if (!g_pmm.initialized) return;
    if (size == 0) return;

    u64 start_page = phys_addr / PAGE_SIZE;
    u64 end_page = (phys_addr + size + PAGE_SIZE - 1) / PAGE_SIZE;
    if (end_page > g_pmm.total_pages) end_page = g_pmm.total_pages;

    for (u64 page = start_page; page < end_page; page++) {
        if (!bitmap_test(g_pmm.bitmap, page)) {
            bitmap_set(g_pmm.bitmap, page);
            g_pmm.used_pages++;
            g_pmm.free_pages--;
        }
    }
}

// ============================================================================
// Memory Statistics
// ============================================================================

u64 pmm_get_total_memory(void) {
    return g_pmm.total_pages * PAGE_SIZE;
}

u64 pmm_get_free_memory(void) {
    return g_pmm.free_pages * PAGE_SIZE;
}

u64 pmm_get_used_memory(void) {
    return g_pmm.used_pages * PAGE_SIZE;
}

// ============================================================================
// Debug
// ============================================================================

void pmm_print_map(void) {
    if (!g_pmm.initialized) {
        serial_puts("PMM: Not initialized\n");
        return;
    }

    serial_printf("PMM Memory Map:\n");
    serial_printf("  Total: %u MB (%u pages)\n", g_pmm.total_pages * 4 / 1024, g_pmm.total_pages);
    serial_printf("  Free:  %u MB (%u pages)\n", g_pmm.free_pages * 4 / 1024, g_pmm.free_pages);
    serial_printf("  Used:  %u MB (%u pages)\n", g_pmm.used_pages * 4 / 1024, g_pmm.used_pages);
    serial_printf("  Max Addr: 0x%llx\n", g_pmm.max_addr);
    serial_printf("  Kernel End: 0x%llx\n", g_pmm.kernel_end);
}

int pmm_is_free(u64 phys_addr) {
    if (!g_pmm.initialized) return 0;
    u64 page = phys_addr / PAGE_SIZE;
    if (page >= g_pmm.total_pages) return 0;
    return !bitmap_test(g_pmm.bitmap, page);
}