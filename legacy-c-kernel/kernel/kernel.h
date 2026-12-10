/*
 * OrbitOS Kernel Public Header
 * Freestanding x86_64 kernel types and declarations
 */

#ifndef KERNEL_H
#define KERNEL_H

#include <stdint.h>
#include <stddef.h>

// ============================================================================
// Standard type aliases (freestanding)
// ============================================================================
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   i8;
typedef int16_t  i16;
typedef int32_t  i32;
typedef int64_t  i64;
typedef uintptr_t uptr;
typedef size_t   usize;

// ============================================================================
// Multiboot2 Info Structures
// ============================================================================

struct multiboot_tag {
    u32 type;
    u32 size;
};

struct multiboot_info {
    u32 total_size;
    u32 reserved;
    struct multiboot_tag tags[];
};

struct multiboot_tag_framebuffer {
    u32 type;               // 8
    u32 size;
    u64 framebuffer_addr;
    u32 framebuffer_pitch;
    u32 framebuffer_width;
    u32 framebuffer_height;
    u8  framebuffer_bpp;
    u8  framebuffer_type;   // 0=indexed, 1=RGB, 2=EGA text
    u16 reserved;
    // RGB only:
    u8  framebuffer_red_field_position;
    u8  framebuffer_red_mask_size;
    u8  framebuffer_green_field_position;
    u8  framebuffer_green_mask_size;
    u8  framebuffer_blue_field_position;
    u8  framebuffer_blue_mask_size;
};

struct multiboot_mmap_entry_raw {
    u64 base_addr;
    u64 length;
    u32 type;               // 1=available, 2=reserved, 3=ACPI reclaim, 4=ACPI NVS, 5=bad
    u32 reserved;
} __attribute__((packed));

struct multiboot_tag_memory_map {
    u32 type;               // 6
    u32 size;
    u32 entry_size;
    u32 entry_version;
    struct multiboot_mmap_entry_raw entries[];
};

struct multiboot_tag_string {
    u32 type;
    u32 size;
    char string[];
};

// ============================================================================
// Framebuffer Info (parsed from multiboot)
// ============================================================================

struct framebuffer_info {
    void*   address;        // Physical address of framebuffer
    u32     width;
    u32     height;
    u32     pitch;          // Bytes per scanline
    u8      bpp;            // Bits per pixel
    u8      type;           // 1 = RGB
    u8      red_pos;
    u8      red_size;
    u8      green_pos;
    u8      green_size;
    u8      blue_pos;
    u8      blue_size;
    u8      reserved_pos;
    u8      reserved_size;
};

// ============================================================================
// Color Format (32-bit ARGB premultiplied alpha)
// ============================================================================

typedef u32 color_t;

// Color construction macros
#define COLOR_ARGB(a, r, g, b) (((u32)(a) << 24) | ((u32)(r) << 16) | ((u32)(g) << 8) | (u32)(b))
#define COLOR_RGB(r, g, b)     (0xFF000000 | ((u32)(r) << 16) | ((u32)(g) << 8) | (u32)(b))

// Color component extraction
#define COLOR_A(c) (((c) >> 24) & 0xFF)
#define COLOR_R(c) (((c) >> 16) & 0xFF)
#define COLOR_G(c) (((c) >> 8)  & 0xFF)
#define COLOR_B(c) ((c) & 0xFF)

// ============================================================================
// Rectangle and Point
// ============================================================================

struct rect {
    i32 x, y;
    u32 w, h;
};

struct point {
    i32 x, y;
};

// ============================================================================
// Kernel Entry Point
// ============================================================================

// Called from boot.S after long mode transition
// mboot_ptr: physical address of multiboot2 info structure
// magic: multiboot2 magic value (0x36D76289)
void kernel_main(u64 mboot_ptr, u64 magic);

// ============================================================================
// Panic Handler
// ============================================================================

__attribute__((noreturn)) void kernel_panic(const char* fmt, ...);

#endif // KERNEL_H