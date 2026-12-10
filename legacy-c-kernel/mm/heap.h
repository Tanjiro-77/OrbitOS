/*
 * OrbitOS Kernel Heap
 * Coalescing free list allocator
 */

#ifndef HEAP_H
#define HEAP_H

#include <stdint.h>
#include "kernel.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Constants
// ============================================================================

#define HEAP_MAGIC        0xDEADBEEF
#define HEAP_MIN_SIZE     16          // Minimum allocation size (including header)
#define HEAP_ALIGN        16          // 16-byte alignment
#define HEAP_START        0xFFFF800000000000ULL  // Kernel heap virtual base
#define HEAP_INITIAL_SIZE (16 * 1024 * 1024)     // 16 MiB initial heap
#define HEAP_MAX_SIZE     (1 * 1024 * 1024 * 1024)  // 1 GiB max heap

// ============================================================================
// Block Header
// ============================================================================

struct heap_block {
    u32 magic;           // HEAP_MAGIC for validation
    u32 flags;           // Flags (see below)
    u64 size;            // Total block size (including header)
    struct heap_block* prev;  // Previous block in memory
    struct heap_block* next;  // Next block in memory
    // For free blocks only:
    struct heap_block* free_prev;  // Previous free block
    struct heap_block* free_next;  // Next free block
};

#define HEAP_FLAG_FREE      (1 << 0)  // Block is free
#define HEAP_FLAG_LAST      (1 << 1)  // Last block in heap

// ============================================================================
// Heap State
// ============================================================================

struct heap_state {
    struct heap_block* first_block;   // First block in heap
    struct heap_block* last_block;    // Last block in heap
    struct heap_block* free_list;     // Head of free list
    u64 total_size;                   // Total heap size
    u64 used_size;                    // Used bytes
    u64 free_size;                    // Free bytes
    u64 allocation_count;             // Number of allocations
    u64 free_count;                   // Number of frees
    int initialized;
};

extern struct heap_state g_heap;

// ============================================================================
// Functions
// ============================================================================

// Initialize kernel heap (maps pages from PMM)
void heap_init(void);

// Allocate memory from heap (returns virtual address)
void* kmalloc(u64 size);

// Allocate zeroed memory
void* kcalloc(u64 count, u64 size);

// Reallocate memory (extends/shrinks in place if possible)
void* krealloc(void* ptr, u64 new_size);

// Free memory
void kfree(void* ptr);

// Aligned allocation (alignment must be power of 2)
void* kmalloc_aligned(u64 size, u64 alignment);

// Get heap statistics
u64 heap_get_total(void);
u64 heap_get_used(void);
u64 heap_get_free(void);
u64 heap_get_alloc_count(void);

// Debug: print heap state
void heap_print_stats(void);
void heap_check_integrity(void);

// Internal: expand heap by mapping more pages
int heap_expand(u64 additional_bytes);

#ifdef __cplusplus
}
#endif

#endif // HEAP_H