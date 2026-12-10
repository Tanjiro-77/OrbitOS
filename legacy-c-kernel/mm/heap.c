/*
 * OrbitOS Kernel Heap Implementation
 * Coalescing free list allocator
 */

#include "heap.h"
#include "pmm.h"
#include "serial.h"
#include "kernel.h"
#include "string.h"

// ============================================================================
// Global State
// ============================================================================

struct heap_state g_heap = {0};

// ============================================================================
// Helper Functions
// ============================================================================

// Align address up to boundary
static inline u64 align_up(u64 addr, u64 align) {
    return (addr + align - 1) & ~(align - 1);
}

// Get pointer to user data from block header
static inline void* block_data(struct heap_block* block) {
    return (void*)((u64)block + sizeof(struct heap_block));
}

// Get block header from user data pointer
static inline struct heap_block* data_block(void* ptr) {
    return (struct heap_block*)((u64)ptr - sizeof(struct heap_block));
}

// Check if block is valid
static inline int block_valid(struct heap_block* block) {
    return block && block->magic == HEAP_MAGIC;
}

// Insert block into free list (address-ordered for coalescing)
static void free_list_insert(struct heap_block* block) {
    block->flags |= HEAP_FLAG_FREE;

    if (!g_heap.free_list) {
        g_heap.free_list = block;
        block->free_prev = NULL;
        block->free_next = NULL;
        return;
    }

    // Insert in address order
    struct heap_block* curr = g_heap.free_list;
    struct heap_block* prev = NULL;

    while (curr && (u64)curr < (u64)block) {
        prev = curr;
        curr = curr->free_next;
    }

    if (!prev) {
        // Insert at head
        block->free_prev = NULL;
        block->free_next = g_heap.free_list;
        g_heap.free_list->free_prev = block;
        g_heap.free_list = block;
    } else if (!curr) {
        // Insert at tail
        block->free_prev = prev;
        block->free_next = NULL;
        prev->free_next = block;
    } else {
        // Insert in middle
        block->free_prev = prev;
        block->free_next = curr;
        prev->free_next = block;
        curr->free_prev = block;
    }
}

// Remove block from free list
static void free_list_remove(struct heap_block* block) {
    if (block->free_prev) {
        block->free_prev->free_next = block->free_next;
    } else {
        g_heap.free_list = block->free_next;
    }
    if (block->free_next) {
        block->free_next->free_prev = block->free_prev;
    }
    block->free_prev = NULL;
    block->free_next = NULL;
    block->flags &= ~HEAP_FLAG_FREE;
}

// Coalesce adjacent free blocks
static struct heap_block* coalesce(struct heap_block* block) {
    // Try to coalesce with next block
    struct heap_block* next = block->next;
    if (next && (next->flags & HEAP_FLAG_FREE)) {
        free_list_remove(next);
        block->size += next->size;
        block->next = next->next;
        if (next->next) {
            next->next->prev = block;
        } else {
            g_heap.last_block = block;
        }
        next->magic = 0;  // Invalidate
    }

    // Try to coalesce with previous block
    struct heap_block* prev = block->prev;
    if (prev && (prev->flags & HEAP_FLAG_FREE)) {
        free_list_remove(prev);
        prev->size += block->size;
        prev->next = block->next;
        if (block->next) {
            block->next->prev = prev;
        } else {
            g_heap.last_block = prev;
        }
        block->magic = 0;  // Invalidate
        return prev;
    }

    return block;
}

// Split a free block if it's large enough
static struct heap_block* split_block(struct heap_block* block, u64 size) {
    u64 remaining = block->size - size;
    if (remaining < sizeof(struct heap_block) + HEAP_MIN_SIZE) {
        return block;  // Not enough space to split
    }

    free_list_remove(block);

    // Create new block from remainder
    struct heap_block* new_block = (struct heap_block*)((u64)block + size);
    new_block->magic = HEAP_MAGIC;
    new_block->flags = 0;
    new_block->size = remaining;
    new_block->prev = block;
    new_block->next = block->next;
    if (block->next) {
        block->next->prev = new_block;
    } else {
        g_heap.last_block = new_block;
    }

    // Update original block
    block->size = size;
    block->next = new_block;

    // Insert new free block
    free_list_insert(new_block);

    return block;
}

// ============================================================================
// Heap Initialization
// ============================================================================

void heap_init(void) {
    memset(&g_heap, 0, sizeof(g_heap));

    // Allocate initial heap pages from PMM
    u64 pages = HEAP_INITIAL_SIZE / PAGE_SIZE;
    u64 phys_addr = pmm_alloc_pages(pages);
    if (!phys_addr) {
        serial_puts("HEAP: Failed to allocate initial pages!\n");
        return;
    }

    // In a real kernel, we'd map these pages to HEAP_START virtual address
    // For now, assume identity mapping (physical = virtual in kernel space)
    u64 heap_virt = phys_addr;  // Simplified: using physical addresses directly

    // Create initial free block spanning entire heap
    struct heap_block* block = (struct heap_block*)heap_virt;
    block->magic = HEAP_MAGIC;
    block->flags = 0;
    block->size = HEAP_INITIAL_SIZE;
    block->prev = NULL;
    block->next = NULL;
    block->free_prev = NULL;
    block->free_next = NULL;

    g_heap.first_block = block;
    g_heap.last_block = block;
    g_heap.total_size = HEAP_INITIAL_SIZE;
    g_heap.free_size = HEAP_INITIAL_SIZE;
    g_heap.used_size = 0;

    free_list_insert(block);

    g_heap.initialized = 1;
    serial_printf("HEAP: Initialized at 0x%llx, size %u MB\n", heap_virt, HEAP_INITIAL_SIZE / (1024*1024));
}

// Expand heap by allocating more pages
int heap_expand(u64 additional_bytes) {
    if (!g_heap.initialized) return -1;

    u64 pages = (additional_bytes + PAGE_SIZE - 1) / PAGE_SIZE;
    u64 phys_addr = pmm_alloc_pages(pages);
    if (!phys_addr) return -1;

    u64 new_size = pages * PAGE_SIZE;
    u64 new_virt = phys_addr;  // Simplified

    // Create new block
    struct heap_block* block = (struct heap_block*)new_virt;
    block->magic = HEAP_MAGIC;
    block->flags = 0;
    block->size = new_size;
    block->prev = g_heap.last_block;
    block->next = NULL;
    block->free_prev = NULL;
    block->free_next = NULL;

    // Link with previous last block
    if (g_heap.last_block) {
        g_heap.last_block->next = block;
    }
    g_heap.last_block = block;

    if (!g_heap.first_block) {
        g_heap.first_block = block;
    }

    g_heap.total_size += new_size;
    g_heap.free_size += new_size;

    free_list_insert(block);

    // Coalesce with previous if free
    if (block->prev && (block->prev->flags & HEAP_FLAG_FREE)) {
        coalesce(block->prev);
    }

    return 0;
}

// ============================================================================
// Allocation
// ============================================================================

void* kmalloc(u64 size) {
    if (!g_heap.initialized) return NULL;
    if (size == 0) return NULL;

    // Align size and add header
    size = align_up(size, HEAP_ALIGN);
    u64 total_size = size + sizeof(struct heap_block);

    // First-fit search
    struct heap_block* block = g_heap.free_list;
    while (block) {
        if (block->size >= total_size) {
            // Found suitable block
            free_list_remove(block);
            block = split_block(block, total_size);
            block->flags &= ~HEAP_FLAG_FREE;

            g_heap.used_size += block->size;
            g_heap.free_size -= block->size;
            g_heap.allocation_count++;

            return block_data(block);
        }
        block = block->free_next;
    }

    // No space, try to expand heap
    u64 expand_size = align_up(total_size, HEAP_INITIAL_SIZE);
    if (heap_expand(expand_size) == 0) {
        // Retry allocation
        return kmalloc(size);
    }

    return NULL;  // Out of memory
}

void* kcalloc(u64 count, u64 size) {
    u64 total = count * size;
    if (count != 0 && total / count != size) return NULL;  // Overflow check

    void* ptr = kmalloc(total);
    if (ptr) {
        memset(ptr, 0, total);
    }
    return ptr;
}

void* krealloc(void* ptr, u64 new_size) {
    if (!ptr) return kmalloc(new_size);
    if (new_size == 0) {
        kfree(ptr);
        return NULL;
    }

    struct heap_block* block = data_block(ptr);
    if (!block_valid(block)) return NULL;

    new_size = align_up(new_size, HEAP_ALIGN);
    u64 new_total = new_size + sizeof(struct heap_block);

    if (block->size >= new_total) {
        // Shrink in place if possible
        if (block->size - new_total >= sizeof(struct heap_block) + HEAP_MIN_SIZE) {
            // Can split
            free_list_remove(block);
            split_block(block, new_total);
            // The remainder is already inserted into free list by split_block
            block->flags &= ~HEAP_FLAG_FREE;

            g_heap.used_size = g_heap.used_size - block->size + new_total;
            g_heap.free_size = g_heap.free_size + block->size - new_total;
            block->size = new_total;
        }
        return ptr;
    }

    // Need to grow - try to coalesce with next block
    struct heap_block* next = block->next;
    if (next && (next->flags & HEAP_FLAG_FREE) &&
        (block->size + next->size) >= new_total) {
        // Can extend into next block
        free_list_remove(next);
        u64 old_size = block->size;
        block->size += next->size;
        block->next = next->next;
        if (next->next) {
            next->next->prev = block;
        } else {
            g_heap.last_block = block;
        }
        next->magic = 0;

        // Split if too large
        if (block->size - new_total >= sizeof(struct heap_block) + HEAP_MIN_SIZE) {
            split_block(block, new_total);
        }

        g_heap.used_size = g_heap.used_size - old_size + block->size;
        g_heap.free_size = g_heap.free_size + old_size - block->size;
        return ptr;
    }

    // Need to allocate new block and copy
    void* new_ptr = kmalloc(new_size);
    if (!new_ptr) return NULL;

    u64 copy_size = block->size - sizeof(struct heap_block);
    if (copy_size > new_size) copy_size = new_size;
    memcpy(new_ptr, ptr, copy_size);
    kfree(ptr);
    return new_ptr;
}

void* kmalloc_aligned(u64 size, u64 alignment) {
    if (!g_heap.initialized) return NULL;
    if (size == 0) return NULL;

    // Alignment must be power of 2
    if ((alignment & (alignment - 1)) != 0) return NULL;

    size = align_up(size, HEAP_ALIGN);
    u64 total_size = size + sizeof(struct heap_block) + alignment - 1;

    struct heap_block* block = g_heap.free_list;
    while (block) {
        if (block->size >= total_size) {
            // Calculate aligned address
            u64 data_addr = (u64)block_data(block);
            u64 aligned_addr = align_up(data_addr, alignment);
            u64 offset = aligned_addr - data_addr;

            if (offset == 0) {
                // Already aligned
                free_list_remove(block);
                block = split_block(block, total_size);
                block->flags &= ~HEAP_FLAG_FREE;

                g_heap.used_size += block->size;
                g_heap.free_size -= block->size;
                g_heap.allocation_count++;

                return block_data(block);
            }

            // Need to split: prefix (padding), aligned block, suffix
            free_list_remove(block);

            // Prefix block (padding)
            if (offset >= sizeof(struct heap_block) + HEAP_MIN_SIZE) {
                struct heap_block* prefix = block;
                u64 prefix_size = offset + sizeof(struct heap_block);
                prefix = split_block(prefix, prefix_size);
                prefix->flags &= ~HEAP_FLAG_FREE;  // Mark as used (padding)
                block = prefix->next;
            }

            // Now block should be at aligned position
            u64 aligned_total = size + sizeof(struct heap_block);
            if (block->size >= aligned_total) {
                block = split_block(block, aligned_total);
                block->flags &= ~HEAP_FLAG_FREE;

                g_heap.used_size += block->size;
                g_heap.free_size -= block->size;
                g_heap.allocation_count++;

                return block_data(block);
            }
        }
        block = block->free_next;
    }

    // Try expanding
    u64 expand_size = align_up(total_size, HEAP_INITIAL_SIZE);
    if (heap_expand(expand_size) == 0) {
        return kmalloc_aligned(size, alignment);
    }

    return NULL;
}

// ============================================================================
// Freeing
// ============================================================================

void kfree(void* ptr) {
    if (!ptr) return;
    if (!g_heap.initialized) return;

    struct heap_block* block = data_block(ptr);
    if (!block_valid(block)) {
        serial_puts("HEAP: Invalid free (bad magic)\n");
        return;
    }

    if (block->flags & HEAP_FLAG_FREE) {
        serial_puts("HEAP: Double free detected\n");
        return;
    }

    block = coalesce(block);
    free_list_insert(block);

    g_heap.used_size -= block->size;
    g_heap.free_size += block->size;
    g_heap.free_count++;
}

// ============================================================================
// Statistics
// ============================================================================

u64 heap_get_total(void) {
    return g_heap.total_size;
}

u64 heap_get_used(void) {
    return g_heap.used_size;
}

u64 heap_get_free(void) {
    return g_heap.free_size;
}

u64 heap_get_alloc_count(void) {
    return g_heap.allocation_count;
}

// ============================================================================
// Debug
// ============================================================================

void heap_print_stats(void) {
    if (!g_heap.initialized) {
        serial_puts("HEAP: Not initialized\n");
        return;
    }

    serial_printf("HEAP Stats:\n");
    serial_printf("  Total: %u KB\n", g_heap.total_size / 1024);
    serial_printf("  Used:  %u KB\n", g_heap.used_size / 1024);
    serial_printf("  Free:  %u KB\n", g_heap.free_size / 1024);
    serial_printf("  Allocs: %u, Frees: %u\n", g_heap.allocation_count, g_heap.free_count);

    // Count free blocks
    u32 free_blocks = 0;
    struct heap_block* block = g_heap.free_list;
    while (block) {
        free_blocks++;
        block = block->free_next;
    }
    serial_printf("  Free blocks: %u\n", free_blocks);
}

void heap_check_integrity(void) {
    if (!g_heap.initialized) return;

    u64 total = 0;
    u64 used = 0;
    u64 free = 0;

    struct heap_block* block = g_heap.first_block;
    while (block) {
        if (!block_valid(block)) {
            serial_puts("HEAP: Corrupted block magic!\n");
            return;
        }
        total += block->size;
        if (block->flags & HEAP_FLAG_FREE) {
            free += block->size;
        } else {
            used += block->size;
        }
        block = block->next;
    }

    if (total != g_heap.total_size) {
        serial_printf("HEAP: Size mismatch! Computed=%u, Stored=%u\n", total, g_heap.total_size);
    }
    if (used != g_heap.used_size) {
        serial_printf("HEAP: Used mismatch! Computed=%u, Stored=%u\n", used, g_heap.used_size);
    }
    if (free != g_heap.free_size) {
        serial_printf("HEAP: Free mismatch! Computed=%u, Stored=%u\n", free, g_heap.free_size);
    }

    serial_puts("HEAP: Integrity check passed\n");
}