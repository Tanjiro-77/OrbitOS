/*
 * OrbitOS Multiboot2 Tag Parser Implementation
 */

#include "multiboot.h"
#include "serial.h"
#include "string.h"
#include "kernel.h"

// ============================================================================
// Tag Iteration Helper
// ============================================================================

static struct multiboot_tag* next_tag(struct multiboot_tag* tag) {
    // Tags are aligned to 8 bytes
    uptr addr = (uptr)tag;
    addr += (tag->size + 7) & ~7;
    return (struct multiboot_tag*)addr;
}

// ============================================================================
// Parse Module Tag (for kernel end address)
// ============================================================================

static void parse_module_tag(struct multiboot_tag_module* tag, struct multiboot_parsed* out) {
    // Track the highest module end address to find kernel end
    u64 mod_end = tag->mod_start + (tag->mod_end - tag->mod_start);
    if (mod_end > out->kernel_phys_end) {
        out->kernel_phys_end = mod_end;
    }
}

// ============================================================================
// Find Tag
// ============================================================================

struct multiboot_tag* multiboot_find_tag(u64 mboot_ptr, u32 type) {
    struct multiboot_info* info = (struct multiboot_info*)mboot_ptr;
    struct multiboot_tag* tag = info->tags;

    while (tag->type != MULTIBOOT_TAG_TYPE_END) {
        if (tag->type == type) {
            return tag;
        }
        tag = next_tag(tag);
    }
    return NULL;
}

// ============================================================================
// Parse Framebuffer Tag
// ============================================================================

static void parse_framebuffer_tag(struct multiboot_tag_framebuffer* tag, struct framebuffer_info* out) {
    out->address = (void*)(uptr)tag->framebuffer_addr;
    out->width = tag->framebuffer_width;
    out->height = tag->framebuffer_height;
    out->pitch = tag->framebuffer_pitch;
    out->bpp = tag->framebuffer_bpp;
    out->type = tag->framebuffer_type;
    out->red_pos = tag->framebuffer_red_field_position;
    out->red_size = tag->framebuffer_red_mask_size;
    out->green_pos = tag->framebuffer_green_field_position;
    out->green_size = tag->framebuffer_green_mask_size;
    out->blue_pos = tag->framebuffer_blue_field_position;
    out->blue_size = tag->framebuffer_blue_mask_size;
    out->reserved_pos = 0;
    out->reserved_size = 0;
}

// ============================================================================
// Parse Memory Map Tag
// ============================================================================

static void parse_mmap_tag(struct multiboot_tag_memory_map* tag, struct multiboot_parsed* out) {
    out->mmap_entries = tag->entries;
    out->mmap_count = (tag->size - sizeof(struct multiboot_tag_memory_map)) / tag->entry_size;
    out->mmap_total_size = tag->size;
}

// ============================================================================
// Parse String Tag
// ============================================================================

static const char* parse_string_tag(struct multiboot_tag_string* tag) {
    return tag->string;
}

// ============================================================================
// Parse Load Base Address Tag
// ============================================================================

static void parse_load_base_addr_tag(struct multiboot_tag* tag, struct multiboot_parsed* out) {
    // Tag structure: type(4) + size(4) + addr(8)
    u64* addr = (u64*)((u8*)tag + 8);
    out->load_base_addr = *addr;
}

// ============================================================================
// Main Parse Function
// ============================================================================

int multiboot_parse(u64 mboot_ptr, struct multiboot_parsed* out) {
    // Zero output structure
    memset(out, 0, sizeof(struct multiboot_parsed));

    struct multiboot_info* info = (struct multiboot_info*)mboot_ptr;

    // Verify total size is reasonable
    if (info->total_size < sizeof(struct multiboot_info)) {
        return -1;
    }

    struct multiboot_tag* tag = info->tags;

    while (tag->type != MULTIBOOT_TAG_TYPE_END) {
        switch (tag->type) {
            case MULTIBOOT_TAG_TYPE_FRAMEBUFFER:
                parse_framebuffer_tag((struct multiboot_tag_framebuffer*)tag, &out->framebuffer);
                break;

            case MULTIBOOT_TAG_TYPE_MMAP:
                parse_mmap_tag((struct multiboot_tag_memory_map*)tag, out);
                break;

            case MULTIBOOT_TAG_TYPE_BOOT_LOADER_NAME:
                out->bootloader_name = parse_string_tag((struct multiboot_tag_string*)tag);
                break;

            case MULTIBOOT_TAG_TYPE_CMDLINE:
                out->command_line = parse_string_tag((struct multiboot_tag_string*)tag);
                break;

            case MULTIBOOT_TAG_TYPE_LOAD_BASE_ADDR:
                parse_load_base_addr_tag(tag, out);
                break;

            case MULTIBOOT_TAG_TYPE_MODULE:
                parse_module_tag((struct multiboot_tag_module*)tag, out);
                break;
        }
        tag = next_tag(tag);
    }

    // If kernel_phys_end not set from modules, estimate from load_base_addr
    if (out->kernel_phys_end == 0) {
        out->kernel_phys_end = out->load_base_addr + 0x200000;  // ~2MB estimate
    }

    return 0;
}

// ============================================================================
// Print Parsed Info to Serial
// ============================================================================

void multiboot_print_info(const struct multiboot_parsed* info) {
    serial_puts("\n=== Multiboot2 Info ===\n");

    if (info->bootloader_name) {
        serial_printf("Bootloader: %s\n", info->bootloader_name);
    }

    if (info->command_line) {
        serial_printf("Command Line: %s\n", info->command_line);
    }

    serial_printf("Load Base Addr: 0x%llx\n", info->load_base_addr);

    // Framebuffer info
    serial_puts("\n--- Framebuffer ---\n");
    serial_printf("  Address: 0x%p\n", info->framebuffer.address);
    serial_printf("  Resolution: %ux%u\n", info->framebuffer.width, info->framebuffer.height);
    serial_printf("  Pitch: %u bytes\n", info->framebuffer.pitch);
    serial_printf("  BPP: %u\n", info->framebuffer.bpp);
    serial_printf("  Type: %u (0=indexed, 1=RGB, 2=EGA)\n", info->framebuffer.type);
    if (info->framebuffer.type == MULTIBOOT_FRAMEBUFFER_TYPE_RGB) {
        serial_printf("  Red:   pos=%u, size=%u\n", info->framebuffer.red_pos, info->framebuffer.red_size);
        serial_printf("  Green: pos=%u, size=%u\n", info->framebuffer.green_pos, info->framebuffer.green_size);
        serial_printf("  Blue:  pos=%u, size=%u\n", info->framebuffer.blue_pos, info->framebuffer.blue_size);
    }

    // Memory map
    serial_puts("\n--- Memory Map ---\n");
    serial_printf("  Entries: %u\n", info->mmap_count);
    for (u32 i = 0; i < info->mmap_count; i++) {
        struct multiboot_mmap_entry_raw* e = &info->mmap_entries[i];
        const char* type_str = "Unknown";
        switch (e->type) {
            case MULTIBOOT_MEMORY_AVAILABLE: type_str = "Available"; break;
            case MULTIBOOT_MEMORY_RESERVED: type_str = "Reserved"; break;
            case MULTIBOOT_MEMORY_ACPI_RECLAIM: type_str = "ACPI Reclaim"; break;
            case MULTIBOOT_MEMORY_ACPI_NVS: type_str = "ACPI NVS"; break;
            case MULTIBOOT_MEMORY_BAD: type_str = "Bad"; break;
        }
        serial_printf("  [%u] 0x%llx - 0x%llx (%llu KB) %s\n",
                      i, e->base_addr, e->base_addr + e->length - 1,
                      e->length / 1024, type_str);
    }

    serial_puts("========================\n\n");
}