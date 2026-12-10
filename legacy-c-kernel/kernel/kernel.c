/*
 * OrbitOS Kernel Entry Point
 * Milestone 3: Full-Screen Installer Wizard and 4-Step Offline OOBE Flow
 */

#include "kernel.h"
#include "serial.h"
#include "multiboot.h"
#include "framebuffer.h"
#include "graphics.h"
#include "panic.h"
#include "string.h"
#include <stdarg.h>
#include "interrupt.h"
#include "timer.h"
#include "keyboard.h"
#include "mouse.h"
#include "pmm.h"
#include "heap.h"
#include "window.h"
#include "compositor.h"
#include "installer.h"
#include "oobe.h"
#include "shell.h"
#include "orbitterm.h"
#include "vfs.h"
#include "wallpaper.h"

// ============================================================================
// Global State
// ============================================================================

static struct framebuffer g_fb;
static struct graphics_context g_gfx;
static struct multiboot_parsed g_mboot;
static struct font* g_font = NULL;

// M3 App state
static enum {
    APP_INSTALLER = 0,
    APP_OOBE = 1,
    APP_COMPLETE = 2,
} g_app_state = APP_INSTALLER;

// ============================================================================
// Color Constants
// ============================================================================

#define COL_OBSIDIAN_BG       0xFF070B0E
#define COL_DEEP_EMERALD_GLOW 0xFF0B1F1A
#define COL_TEXT_PRIMARY      0xFFF4F7FB
#define COL_ACCENT_EMERALD    0xFF10B981

// ============================================================================
// Rendering Functions
// ============================================================================

static void render_boot_splash(void) {
    struct framebuffer* fb = &g_fb;
    struct graphics_context* ctx = &g_gfx;

    // 1. Clear to Obsidian background
    graphics_clear(ctx, COL_OBSIDIAN_BG);

    // 2. Draw Deep Emerald radial glow at center
    i32 cx = fb->width / 2;
    i32 cy = fb->height / 2;
    u32 glow_radius = (fb->width < fb->height ? fb->width : fb->height) / 2;
    struct rect full_screen = {0, 0, fb->width, fb->height};
    graphics_fill_radial_gradient(ctx, full_screen, cx, cy, glow_radius,
                                   COL_DEEP_EMERALD_GLOW, COL_OBSIDIAN_BG);

    // 3. Draw "OrbitOS" wordmark centered
    const char* wordmark = "OrbitOS";
    u32 font_size = 72;

    u32 text_width = font_measure_text(g_font, font_size, wordmark);
    i32 text_x = cx - (i32)(text_width / 2);
    i32 text_y = cy - (i32)((font_size * 6) / 10);

    graphics_draw_text(ctx, g_font, font_size, text_x, text_y, wordmark, COL_TEXT_PRIMARY);

    // 4. Draw animated loading ring beneath wordmark
    i32 ring_y = cy + (i32)((font_size * 4) / 10);
    u32 ring_radius = 48;
    u32 ring_thickness = 6;

    graphics_draw_progress_ring(ctx, cx, ring_y, ring_radius, ring_thickness,
                                 250, COL_ACCENT_EMERALD);

    // 5. Draw subtitle
    const char* subtitle = "Milestone 3: Installer Wizard & OOBE";
    u32 sub_font_size = 18;
    u32 sub_width = font_measure_text(g_font, sub_font_size, subtitle);
    i32 sub_x = cx - (i32)(sub_width / 2);
    i32 sub_y = ring_y + (i32)ring_radius + 30;
    graphics_draw_text(ctx, g_font, sub_font_size, sub_x, sub_y, subtitle, 0xFF6C7086);

    // 6. Draw instruction
    const char* hint = "Press ENTER to continue...";
    u32 hint_size = 14;
    u32 hint_width = font_measure_text(g_font, hint_size, hint);
    i32 hint_x = cx - (i32)(hint_width / 2);
    i32 hint_y = (i32)fb->height - 60;
    graphics_draw_text(ctx, g_font, hint_size, hint_x, hint_y, hint, 0xFF6C7086);

    // 7. Present to screen
    framebuffer_present_full(fb);
}

// ============================================================================
// M2/M3 Subsystem Initialization
// ============================================================================

static void init_subsystems(void) {
    serial_puts("\n=== Subsystem Initialization ===\n");

    // 1. Interrupts (GDT, TSS, IDT, PIC)
    serial_puts("[1/6] Initializing interrupts...\n");
    gdt_init();
    tss_init();
    gdt_reload();
    idt_init();
    idt_load();
    pic_remap();
    serial_puts("      Interrupts OK\n");

    // 2. Timer (PIT at 1000 Hz)
    serial_puts("[2/6] Initializing timer...\n");
    timer_init();
    serial_puts("      Timer OK\n");

    // 3. Keyboard (PS/2, Scancode Set 2)
    serial_puts("[3/6] Initializing keyboard...\n");
    keyboard_init();
    serial_puts("      Keyboard OK\n");

    // 4. Mouse (PS/2, IntelliMouse)
    serial_puts("[4/6] Initializing mouse...\n");
    mouse_init();
    serial_puts("      Mouse OK\n");

    // 5. Physical Memory Manager
    serial_puts("[5/6] Initializing PMM...\n");
    pmm_init(g_mboot.mmap_count, g_mboot.mmap_entries, g_mboot.kernel_phys_end);
    serial_puts("      PMM OK\n");

    // 6. Kernel Heap
    serial_puts("[6/6] Initializing kernel heap...\n");
    heap_init();
    serial_puts("      Heap OK\n");

    serial_puts("=== Subsystems Ready ===\n\n");
}

static void init_gui(void) {
    serial_puts("=== GUI Initialization ===\n");

    // Compositor (double-buffered, 60 FPS)
    serial_puts("Initializing compositor...\n");
    compositor_init(&g_fb);
    serial_puts("Compositor OK\n");

    serial_puts("=== GUI Ready ===\n\n");
}

// ============================================================================
// M3 Application Loop
// ============================================================================

static void run_installer(void) {
    serial_puts("Starting Installer...\n");
    installer_init(&g_gfx, g_font);

    // Run installer - returns 1 if should reboot after installation
    int should_reboot = installer_run(&g_gfx, g_font, &g_fb);

    installer_cleanup();

    if (should_reboot) {
        serial_puts("Installation complete - reboot requested\n");
        g_app_state = APP_COMPLETE;
    } else {
        // Installation completed without reboot request, proceed to OOBE
        serial_puts("Installation complete - proceeding to OOBE\n");
        g_app_state = APP_OOBE;
    }
}

static void run_oobe(void) {
    serial_puts("Starting OOBE...\n");

    // Get language/keyboard from installer
    struct installer_state* inst = installer_get_state();
    const char* language = inst ? inst->selected_language : "English (US)";
    const char* keyboard = inst ? inst->selected_keyboard : "US";

    oobe_init(&g_gfx, g_font, language, keyboard);
    oobe_run(&g_gfx, g_font, &g_fb);
    oobe_cleanup();

    serial_puts("OOBE complete\n");
    g_app_state = APP_COMPLETE;
}

// ============================================================================
// Kernel Main
// ============================================================================

void kernel_main(u64 mboot_ptr, u64 magic) {
    // ------------------------------------------------------------------------
    // 1. Initialize Serial (first thing - for diagnostics)
    // ------------------------------------------------------------------------
    serial_init();
    serial_puts("\n\n");
    serial_puts("========================================\n");
    serial_puts("       OrbitOS Kernel Starting\n");
    serial_puts("       Milestone 3: Installer Wizard & OOBE Flow\n");
    serial_puts("       Author: Arnav Khari\n");
    serial_puts("========================================\n");
    serial_printf("Multiboot Magic: 0x%llx\n", magic);
    serial_printf("Multiboot Info:  0x%llx\n", mboot_ptr);

    // ------------------------------------------------------------------------
    // 2. Parse Multiboot2 Info
    // ------------------------------------------------------------------------
    if (multiboot_parse(mboot_ptr, &g_mboot) != 0) {
        kernel_panic("Failed to parse multiboot info");
    }
    multiboot_print_info(&g_mboot);

    // ------------------------------------------------------------------------
    // 3. Initialize Framebuffer
    // ------------------------------------------------------------------------
    if (framebuffer_init(&g_fb, &g_mboot.framebuffer) != 0) {
        kernel_panic("Framebuffer initialization failed");
    }

    if (framebuffer_alloc_backbuffer(&g_fb) != 0) {
        kernel_panic("Backbuffer allocation failed");
    }

    // ------------------------------------------------------------------------
    // 4. Initialize Graphics
    // ------------------------------------------------------------------------
    graphics_init(&g_gfx, &g_fb);
    g_font = font_load_builtin();
    if (!g_font) {
        kernel_panic("Font loading failed");
    }

    serial_puts("Graphics initialized\n");
    serial_printf("  Resolution: %ux%u\n", g_fb.width, g_fb.height);
    serial_printf("  Backbuffer: 0x%p\n", g_fb.backbuffer);

    // ------------------------------------------------------------------------
    // 5. Initialize Subsystems
    // ------------------------------------------------------------------------
    init_subsystems();
    init_gui();

    // ------------------------------------------------------------------------
    // 6. Render Initial Boot Splash (brief)
    // ------------------------------------------------------------------------
    render_boot_splash();
    serial_puts("Boot splash rendered\n");
    sleep_ms(500); // Brief show of boot splash

    // ------------------------------------------------------------------------
    // 7. Main Application Loop
    // ------------------------------------------------------------------------
    serial_puts("Entering M3 application loop...\n");

    while (1) {
        switch (g_app_state) {
            case APP_INSTALLER:
                run_installer();
                break;
            case APP_OOBE:
                run_oobe();
                break;
            case APP_COMPLETE:
                serial_puts("OrbitOS setup complete!\n");
                serial_puts("Starting Floating Desktop Shell...\n");

                // Initialize VFS and wallpapers
                vfs_init();
                wallpaper_init((int)g_fb.width, (int)g_fb.height);

                // Initialize shell
                shell_init((int)g_fb.width, (int)g_fb.height);

                // Launch OrbitTerm for testing (F2 hotkey in shell also opens it)
                terminal_init();

                // Main desktop loop
                serial_puts("Entering M4 desktop loop...\n");
                u32 dt_ms = 16; // ~60 FPS
                u64 last_ticks = timer_get_ticks();

                // Create graphics context for compositor back buffer
                struct graphics_context shell_ctx;
                graphics_init(&shell_ctx, g_compositor.back_fb);

                while (1) {
                    // Calculate delta time in ms
                    u64 now = timer_get_ticks();
                    u64 elapsed = now - last_ticks;
                    dt_ms = (elapsed > 100) ? 100 : (u32)elapsed;
                    last_ticks = now;

                    // Update shell (handles input, animations)
                    shell_update(dt_ms);

                    // Update terminal if running
                    if (g_terminal.running) {
                        terminal_update(dt_ms);
                    }

                    // Mark compositor dirty for full redraw
                    compositor_mark_all_dirty();

                    // Render frame to compositor back buffer
                    graphics_clear(&shell_ctx, COL_OBSIDIAN_BG);

                    // Draw wallpaper
                    wallpaper_draw(&shell_ctx);

                    // Render shell UI (dock, top bar, etc.)
                    shell_render(&shell_ctx);

                    // Note: Terminal window is rendered via compositor (window system)
                    // The terminal_render() draws to its own window framebuffer

                    // Compositor renders all windows and presents
                    compositor_render();

                    // HLT until next interrupt
                    asm volatile("hlt");
                }
                break;
        }
    }

    // Never reached
    __builtin_unreachable();
}