/*
 * OrbitOS Installer Application
 * 3-Step Offline Installer Wizard: Welcome, Disk, Progress
 */

#include "installer.h"
#include "widgets.h"
#include "graphics.h"
#include "framebuffer.h"
#include "keyboard.h"
#include "mouse.h"
#include "string.h"
#include "serial.h"
#include "timer.h"

// ============================================================================
// Static State
// ============================================================================

static struct installer_state g_installer;
static struct graphics_context* g_ctx;
static struct font* g_font;

// ============================================================================
// Color Constants (from widgets.h and kernel.h)
// ============================================================================

#define COL_BG              COL_OBSIDIAN_BG
#define COL_CARD            COL_WINDOW_SURFACE
#define COL_CARD_BORDER     COL_BORDER
#define COL_TEXT            COL_TEXT_PRIMARY
#define COL_TEXT_SEC        COL_TEXT_SECONDARY
// COL_TEXT_MUTED          - from widgets.h
// COL_ACCENT_EMERALD      - from widgets.h
// COL_ACCENT_HOVER        - from widgets.h
// COL_ACCENT_PRESSED      - from widgets.h
#define COL_PROGRESS_BG     0xFF0D141A
#define COL_PROGRESS_FG     COL_ACCENT_EMERALD
// COL_SUCCESS             - from widgets.h
// COL_WARNING             - from widgets.h
#define COL_ERROR           COL_DANGER

// ============================================================================
// Forward Declarations
// ============================================================================

static void installer_draw_background(void);
static void installer_draw_step_indicator(void);
static void welcome_continue_click(struct widget* btn);
static void disk_continue_click(struct widget* btn);
static void disk_back_click(struct widget* btn);
static void refresh_drives_click(struct widget* btn);
static void new_partition_click(struct widget* btn);
static void format_click(struct widget* btn);
static void progress_restart_click(struct widget* btn);
static void progress_back_click(struct widget* btn);
static void drive_card_click(struct widget* card);
static void simulate_installation_step(void);

// Language and keyboard layout data
static const char* g_languages[] = {
    "English (US)",
    "English (UK)",
    "Spanish",
    "French",
    "German",
    "Italian",
    "Portuguese",
    "Russian",
    "Chinese (Simplified)",
    "Japanese",
    "Korean",
    NULL
};

static const char* g_keyboards[] = {
    "US",
    "UK",
    "Spanish",
    "French",
    "German",
    "Italian",
    "Portuguese",
    "Russian",
    "Chinese (Pinyin)",
    "Japanese (Kana)",
    "Korean (2-Set)",
    NULL
};

// ============================================================================
// Public API
// ============================================================================

void installer_init(struct graphics_context* ctx, struct font* font) {
    g_ctx = ctx;
    g_font = font;

    memset(&g_installer, 0, sizeof(g_installer));
    g_installer.current_step = INSTALL_STEP_WELCOME;
    g_installer.total_steps = 3;
    g_installer.installation_complete = 0;
    g_installer.should_reboot = 0;

    // Default selections
    strcpy(g_installer.selected_language, "English (US)");
    strcpy(g_installer.selected_keyboard, "US");

    serial_puts("Installer initialized\n");
}

int installer_run(struct graphics_context* ctx, struct font* font, struct framebuffer* fb) {
    (void)fb;
    installer_init(ctx, font);

    // Enter first step
    installer_step_welcome_enter();

    // Main loop
    while (!g_installer.installation_complete) {
        // Process keyboard input
        struct key_event key_ev;
        while (keyboard_get_event(&key_ev)) {
            installer_handle_key(&key_ev);
        }

        // Process mouse input
        i32 mx, my;
        u8 buttons = mouse_get_buttons();
        mouse_get_position(&mx, &my);
        installer_handle_mouse(mx, my, buttons, (buttons & MOUSE_BTN_LEFT) ? 1 : 0);

        // Render
        installer_render(ctx, font);

        // Frame pacing - ~60 FPS
        sleep_ms(16);

        // Check if we need to simulate installation progress
        if (g_installer.current_step == INSTALL_STEP_PROGRESS &&
            g_installer.current_progress_step < INSTALL_PROGRESS_COUNT) {
            simulate_installation_step();
        }
    }

    return g_installer.should_reboot ? 1 : 0;
}

void installer_cleanup(void) {
    if (g_installer.wizard_card) {
        widget_destroy(g_installer.wizard_card);
        g_installer.wizard_card = NULL;
    }
    serial_puts("Installer cleaned up\n");
}

struct installer_state* installer_get_state(void) {
    return &g_installer;
}

void installer_step_welcome_enter(void) {
    serial_puts("Installer: Entering Welcome step\n");
    g_installer.current_step = INSTALL_STEP_WELCOME;

    // Destroy previous wizard card
    if (g_installer.wizard_card) {
        widget_destroy(g_installer.wizard_card);
    }

    // Create wizard card
    g_installer.wizard_card = wizard_step_create(1, 3, "Welcome to OrbitOS",
        "Select your language and keyboard layout to continue");

    // Language dropdown
    g_installer.language_dropdown = wizard_dropdown();
    dropdown_add_item(g_installer.language_dropdown, "Language", NULL);
    for (int i = 0; g_languages[i]; i++) {
        dropdown_add_item(g_installer.language_dropdown, g_languages[i], (void*)g_languages[i]);
    }
    dropdown_set_selected(g_installer.language_dropdown, 0);

    // Keyboard dropdown
    g_installer.keyboard_dropdown = wizard_dropdown();
    dropdown_add_item(g_installer.keyboard_dropdown, "Keyboard Layout", NULL);
    for (int i = 0; g_keyboards[i]; i++) {
        dropdown_add_item(g_installer.keyboard_dropdown, g_keyboards[i], (void*)g_keyboards[i]);
    }
    dropdown_set_selected(g_installer.keyboard_dropdown, 0);

    // Continue button
    g_installer.welcome_continue_btn = wizard_button_primary("Continue", welcome_continue_click);

    // Add widgets to wizard
    wizard_card_add_widget(g_installer.wizard_card, g_installer.language_dropdown);
    wizard_card_add_widget(g_installer.wizard_card, g_installer.keyboard_dropdown);
    wizard_card_add_widget(g_installer.wizard_card, g_installer.welcome_continue_btn);

    // Set actions
    wizard_card_set_actions(g_installer.wizard_card, g_installer.welcome_continue_btn, NULL);

    // Layout
    wizard_layout_widgets(g_installer.wizard_card, 180);

    // Focus first dropdown
    widget_set_focus(g_installer.language_dropdown, 1);
}

void installer_step_disk_enter(void) {
    serial_puts("Installer: Entering Disk step\n");
    g_installer.current_step = INSTALL_STEP_DISK;
    g_installer.selected_drive_index = -1;

    // Scan drives
    installer_scan_drives();

    // Destroy previous wizard card
    if (g_installer.wizard_card) {
        widget_destroy(g_installer.wizard_card);
    }

    // Create wizard card
    g_installer.wizard_card = wizard_step_create(2, 3, "Installation Destination",
        "Select the drive where OrbitOS will be installed");

    // Create drive cards
    int card_width = 520;
    int card_height = 100;
    int start_x = (SCREEN_WIDTH - card_width) / 2;
    int start_y = 180;
    int spacing = 16;

    for (int i = 0; i < g_installer.drive_count; i++) {
        struct drive_info* drive = &g_installer.drives[i];

        // Format capacity strings
        char capacity_str[64];
        u64 gb = drive->capacity_bytes / (1024ull * 1024 * 1024);
        u64 used_gb = drive->used_bytes / (1024ull * 1024 * 1024);
        snprintf(capacity_str, sizeof(capacity_str), "%llu GB / %llu GB", used_gb, gb);

        char subtitle[128];
        snprintf(subtitle, sizeof(subtitle), "%s (%s)", drive->label, drive->filesystem);

        g_installer.drive_cards[i] = card_create(
            start_x, start_y + i * (card_height + spacing),
            (u32)card_width, (u32)card_height,
            drive->name, subtitle, capacity_str, COL_ACCENT_EMERALD
        );
        struct card_data* cd = (struct card_data*)g_installer.drive_cards[i]->data;
        if (cd) {
            cd->tag = i;
            cd->on_click = drive_card_click;
        }
    }

    // Add drive cards to wizard
    for (int i = 0; i < g_installer.drive_count; i++) {
        wizard_card_add_widget(g_installer.wizard_card, g_installer.drive_cards[i]);
    }

    // Toolbar buttons
    g_installer.new_partition_btn = wizard_button_secondary("New Partition", new_partition_click);
    g_installer.format_btn = wizard_button_secondary("Format", format_click);
    g_installer.refresh_btn = wizard_button_secondary("Refresh", refresh_drives_click);
    g_installer.disk_continue_btn = wizard_button_primary("Continue", disk_continue_click);
    g_installer.disk_back_btn = wizard_button_secondary("Back", disk_back_click);

    // Initially disable continue until drive selected
    widget_set_enabled(g_installer.disk_continue_btn, 0);

    // Add toolbar to wizard
    wizard_card_add_widget(g_installer.wizard_card, g_installer.new_partition_btn);
    wizard_card_add_widget(g_installer.wizard_card, g_installer.format_btn);
    wizard_card_add_widget(g_installer.wizard_card, g_installer.refresh_btn);
    wizard_card_add_widget(g_installer.wizard_card, g_installer.disk_back_btn);
    wizard_card_add_widget(g_installer.wizard_card, g_installer.disk_continue_btn);

    // Set actions
    wizard_card_set_actions(g_installer.wizard_card, g_installer.disk_continue_btn, g_installer.disk_back_btn);

    // Layout
    wizard_layout_widgets(g_installer.wizard_card, 180);

    // Focus first drive card
    if (g_installer.drive_count > 0) {
        widget_set_focus(g_installer.drive_cards[0], 1);
    }
}

void installer_step_progress_enter(void) {
    serial_puts("Installer: Entering Progress step\n");
    g_installer.current_step = INSTALL_STEP_PROGRESS;
    g_installer.current_progress_step = INSTALL_PROGRESS_PARTITION;
    g_installer.overall_progress = 0;

    // Destroy previous wizard card
    if (g_installer.wizard_card) {
        widget_destroy(g_installer.wizard_card);
    }

    // Create wizard card
    g_installer.wizard_card = wizard_step_create(3, 3, "Installing OrbitOS",
        "Please wait while OrbitOS is installed to your selected drive");

    // Progress ring - centered
    g_installer.progress_ring = progress_ring_create(
        SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2 - 20,
        80, 8, COL_ACCENT_EMERALD
    );
    progress_ring_set_label(g_installer.progress_ring, "Preparing...");

    // Checklist items
    const char* checklist_labels[] = {
        "Creating partition table",
        "Formatting partition",
        "Copying system files",
        "Installing bootloader",
        "Finalizing installation"
    };

    int list_start_y = SCREEN_HEIGHT / 2 + 80;
    for (int i = 0; i < INSTALL_PROGRESS_COUNT; i++) {
        g_installer.checklist_items[i] = checklist_item_create(
            (SCREEN_WIDTH - 480) / 2, list_start_y + i * 40,
            480, i + 1, checklist_labels[i]
        );
        wizard_card_add_widget(g_installer.wizard_card, g_installer.checklist_items[i]);
    }

    // Add progress ring to wizard
    wizard_card_add_widget(g_installer.wizard_card, g_installer.progress_ring);

    // Buttons (initially hidden)
    g_installer.restart_btn = wizard_button_primary("Restart Now", progress_restart_click);
    g_installer.progress_back_btn = wizard_button_secondary("Back", progress_back_click);
    widget_set_visible(g_installer.restart_btn, 0);
    widget_set_visible(g_installer.progress_back_btn, 0);

    wizard_card_add_widget(g_installer.wizard_card, g_installer.restart_btn);
    wizard_card_add_widget(g_installer.wizard_card, g_installer.progress_back_btn);

    // Layout
    wizard_layout_widgets(g_installer.wizard_card, 180);
}

void installer_handle_key(struct key_event* ev) {
    if (!ev->pressed) return;

    // F2 hotkey: jump to desktop (skip installer/OOBE)
    if (ev->scancode == KEY_F2) {
        g_installer.installation_complete = 1;
        g_installer.should_reboot = 0;
        return;
    }

    // Global shortcuts
    if (ev->scancode == KEY_ESC) { // ESC
        if (g_installer.current_step == INSTALL_STEP_WELCOME) {
            // Exit installer
            g_installer.installation_complete = 1;
        } else if (g_installer.current_step == INSTALL_STEP_DISK) {
            installer_step_welcome_enter();
        } else if (g_installer.current_step == INSTALL_STEP_PROGRESS) {
            // Can't go back during installation
        }
        return;
    }

    // Tab navigation
    if (ev->scancode == KEY_TAB) { // Tab
        // Find next focusable widget
        struct widget* next = NULL;
        struct widget* first = NULL;

        // Simple tab traversal through wizard children
        struct wizard_card_data* wcd = (struct wizard_card_data*)g_installer.wizard_card->data;
        if (wcd) {
            for (int i = 0; i < wcd->widget_count; i++) {
                if (wcd->widgets[i] && wcd->widgets[i]->enabled && wcd->widgets[i]->visible) {
                    if (!first) first = wcd->widgets[i];
                    if (wcd->widgets[i]->focused) {
                        // Next one
                        for (int j = i + 1; j < wcd->widget_count; j++) {
                            if (wcd->widgets[j] && wcd->widgets[j]->enabled && wcd->widgets[j]->visible) {
                                next = wcd->widgets[j];
                                break;
                            }
                        }
                        break;
                    }
                }
            }
        }

        if (next) {
            widget_set_focus(next, 1);
        } else if (first) {
            widget_set_focus(first, 1);
        }
        return;
    }

    // Let focused widget handle key
    if (g_installer.wizard_card) {
        struct wizard_card_data* wcd = (struct wizard_card_data*)g_installer.wizard_card->data;
        if (wcd) {
            for (int i = 0; i < wcd->widget_count; i++) {
                if (wcd->widgets[i] && wcd->widgets[i]->focused) {
                    widget_handle_key(wcd->widgets[i], ev);
                    break;
                }
            }
        }
    }
}

void installer_handle_mouse(i32 mx, i32 my, u8 buttons, u8 pressed) {
    if (!g_installer.wizard_card) return;

    // Update hover states
    struct wizard_card_data* wcd = (struct wizard_card_data*)g_installer.wizard_card->data;
    if (wcd) {
        for (int i = 0; i < wcd->widget_count; i++) {
            if (wcd->widgets[i] && wcd->widgets[i]->enabled && wcd->widgets[i]->visible) {
                widget_update_hover(wcd->widgets[i], mx, my);
                widget_handle_mouse(wcd->widgets[i], mx, my, buttons, pressed);
            }
        }
    }
}

void installer_render(struct graphics_context* ctx, struct font* font) {
    // Draw background
    installer_draw_background();

    // Draw step indicator
    installer_draw_step_indicator();

    // Draw wizard card
    if (g_installer.wizard_card) {
        widget_draw(g_installer.wizard_card, ctx, font);
    }

    // Present
    framebuffer_present(ctx->fb);
}

// ============================================================================
// Rendering Helpers
// ============================================================================

static void installer_draw_background(void) {
    // Fill with obsidian background
    graphics_fill_rect(g_ctx, (struct rect){0, 0, SCREEN_WIDTH, SCREEN_HEIGHT}, COL_BG);

    // Draw subtle grid pattern (OrbitOS signature) - using fill_rect for single pixel lines
    for (int x = 0; x < SCREEN_WIDTH; x += 64) {
        graphics_fill_rect(g_ctx, (struct rect){x, 0, 1, SCREEN_HEIGHT}, 0xFF0A0E12);
    }
    for (int y = 0; y < SCREEN_HEIGHT; y += 64) {
        graphics_fill_rect(g_ctx, (struct rect){0, y, SCREEN_WIDTH, 1}, 0xFF0A0E12);
    }

    // Draw subtle radial gradient at center
    graphics_fill_radial_gradient(g_ctx,
        (struct rect){0, 0, SCREEN_WIDTH, SCREEN_HEIGHT},
        SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2,
        400,
        COL_DEEP_EMERALD_GLOW, COL_BG);
}

static void installer_draw_step_indicator(void) {
    // Top step indicator
    int indicator_y = 40;
    int step_width = 120;
    int step_height = 40;
    int start_x = (SCREEN_WIDTH - 3 * step_width - 2 * 24) / 2;

    const char* step_labels[] = {"Welcome", "Disk", "Progress"};

    for (int i = 0; i < 3; i++) {
        int x = start_x + i * (step_width + 24);
        color_t bg = (i <= (int)g_installer.current_step) ? COL_ACCENT_EMERALD : COL_WINDOW_SURFACE;
        color_t border = (i == (int)g_installer.current_step) ? COL_ACCENT_HOVER : COL_BORDER;
        color_t text = (i <= (int)g_installer.current_step) ? COL_OBSIDIAN_BG : COL_TEXT_MUTED;

        // Step circle/box
        graphics_fill_rounded_rect(g_ctx, (struct rect){x, indicator_y, (u32)step_width, (u32)step_height}, 8, bg);
        graphics_draw_rounded_rect(g_ctx, (struct rect){x, indicator_y, (u32)step_width, (u32)step_height}, 8, border);

        // Step number (14px font)
        char num[4];
        snprintf(num, sizeof(num), "%d", i + 1);
        u32 num_w = font_measure_text(g_font, 14, num);
        graphics_draw_text(g_ctx, g_font, 14, x + (step_width - (i32)num_w) / 2, indicator_y + 6, num, text);

        // Step label (12px font)
        u32 label_w = font_measure_text(g_font, 12, step_labels[i]);
        graphics_draw_text(g_ctx, g_font, 12, x + (step_width - (i32)label_w) / 2, indicator_y + step_height + 6, step_labels[i], COL_TEXT_SEC);
    }

    // Connecting lines
    for (int i = 0; i < 2; i++) {
        int x1 = start_x + i * (step_width + 24) + step_width;
        int x2 = start_x + (i + 1) * (step_width + 24);
        int y = indicator_y + step_height / 2;
        color_t line_color = (i < (int)g_installer.current_step) ? COL_ACCENT_EMERALD : COL_BORDER;
        graphics_fill_rect(g_ctx, (struct rect){x1, y, (u32)(x2 - x1), 1}, line_color);
    }
}

// ============================================================================
// Button Callbacks
// ============================================================================

static void welcome_continue_click(struct widget* btn) {
    (void)btn;
    // Get selected language and keyboard
    struct dropdown_data* lang_dd = (struct dropdown_data*)g_installer.language_dropdown->data;
    struct dropdown_data* kb_dd = (struct dropdown_data*)g_installer.keyboard_dropdown->data;

    if (lang_dd && lang_dd->selected_index > 0) {
        strncpy(g_installer.selected_language, lang_dd->items[lang_dd->selected_index].label, 63);
    }
    if (kb_dd && kb_dd->selected_index > 0) {
        strncpy(g_installer.selected_keyboard, kb_dd->items[kb_dd->selected_index].label, 63);
    }

    installer_step_disk_enter();
}

static void disk_continue_click(struct widget* btn) {
    (void)btn;
    if (g_installer.selected_drive_index >= 0) {
        installer_step_progress_enter();
    }
}

static void disk_back_click(struct widget* btn) {
    (void)btn;
    installer_step_welcome_enter();
}

static void refresh_drives_click(struct widget* btn) {
    (void)btn;
    installer_scan_drives();
    installer_step_disk_enter(); // Re-enter to refresh UI
}

static void new_partition_click(struct widget* btn) {
    (void)btn;
    // Stub - would open partition editor
    serial_puts("New Partition clicked (stub)\n");
}

static void format_click(struct widget* btn) {
    (void)btn;
    // Stub - would format selected partition
    serial_puts("Format clicked (stub)\n");
}

static void drive_card_click(struct widget* card) {
    struct card_data* cd = (struct card_data*)card->data;
    if (!cd) return;

    int drive_index = cd->tag;

    // Deselect all
    for (int i = 0; i < g_installer.drive_count; i++) {
        card_set_selected(g_installer.drive_cards[i], 0);
    }

    // Select this one
    card_set_selected(card, 1);
    g_installer.selected_drive_index = drive_index;

    // Enable continue button
    widget_set_enabled(g_installer.disk_continue_btn, 1);
}

static void progress_restart_click(struct widget* btn) {
    (void)btn;
    g_installer.should_reboot = 1;
    g_installer.installation_complete = 1;
}

static void progress_back_click(struct widget* btn) {
    (void)btn;
    installer_step_disk_enter();
}

// ============================================================================
// Drive Operations (Stubs)
// ============================================================================

void installer_scan_drives(void) {
    // Simulate drive detection
    // In real implementation, this would query the block device driver
    g_installer.drive_count = 2;

    // Drive 0: NVMe SSD
    strcpy(g_installer.drives[0].name, "nvme0n1");
    strcpy(g_installer.drives[0].label, "Samsung SSD 970 EVO Plus");
    g_installer.drives[0].capacity_bytes = 512ull * 1024 * 1024 * 1024; // 512 GB
    g_installer.drives[0].used_bytes = 0;
    strcpy(g_installer.drives[0].filesystem, "raw");
    g_installer.drives[0].is_removable = 0;
    g_installer.drives[0].is_selected = 0;
    g_installer.drives[0].partition_count = 0;

    // Drive 1: SATA HDD
    strcpy(g_installer.drives[1].name, "sda");
    strcpy(g_installer.drives[1].label, "Seagate Barracuda 2TB");
    g_installer.drives[1].capacity_bytes = 2000ull * 1024 * 1024 * 1024; // 2 TB
    g_installer.drives[1].used_bytes = 500ull * 1024 * 1024 * 1024; // 500 GB used
    strcpy(g_installer.drives[1].filesystem, "ntfs");
    g_installer.drives[1].is_removable = 0;
    g_installer.drives[1].is_selected = 0;
    g_installer.drives[1].partition_count = 1;
}

int installer_create_partition(int drive_index, u64 start, u64 size) {
    (void)drive_index; (void)start; (void)size;
    serial_puts("Creating partition...\n");
    sleep_ms(500);
    return 0;
}

int installer_format_partition(int drive_index, int partition_index, const char* fs_type) {
    (void)drive_index; (void)partition_index; (void)fs_type;
    serial_puts("Formatting partition...\n");
    sleep_ms(800);
    return 0;
}

int installer_copy_files(void) {
    serial_puts("Copying system files...\n");
    sleep_ms(1500);
    return 0;
}

int installer_install_bootloader(void) {
    serial_puts("Installing bootloader...\n");
    sleep_ms(600);
    return 0;
}

int installer_finalize(void) {
    serial_puts("Finalizing installation...\n");
    sleep_ms(300);
    return 0;
}

// ============================================================================
// Installation Simulation
// ============================================================================

static void simulate_installation_step(void) {
    struct progress_ring_data* prd = (struct progress_ring_data*)g_installer.progress_ring->data;
    if (!prd) return;

    const char* step_labels[] = {
        "Creating partition table",
        "Formatting partition",
        "Copying system files",
        "Installing bootloader",
        "Finalizing installation"
    };

    int result = 0;

    switch (g_installer.current_progress_step) {
        case INSTALL_PROGRESS_PARTITION:
            result = installer_create_partition(g_installer.selected_drive_index, 0, 0);
            break;
        case INSTALL_PROGRESS_FORMAT:
            result = installer_format_partition(g_installer.selected_drive_index, 0, "ext4");
            break;
        case INSTALL_PROGRESS_COPY:
            result = installer_copy_files();
            break;
        case INSTALL_PROGRESS_BOOTLOADER:
            result = installer_install_bootloader();
            break;
        case INSTALL_PROGRESS_FINALIZE:
            result = installer_finalize();
            break;
        default:
            break;
    }

    if (result == 0) {
        checklist_item_set_status(g_installer.checklist_items[g_installer.current_progress_step], CHECKLIST_COMPLETE);
    } else {
        checklist_item_set_status(g_installer.checklist_items[g_installer.current_progress_step], CHECKLIST_FAILED);
        // Installation failed
        progress_ring_set_label(g_installer.progress_ring, "Installation Failed");
        return;
    }

    // Move to next step
    g_installer.current_progress_step++;

    if (g_installer.current_progress_step < INSTALL_PROGRESS_COUNT) {
        checklist_item_set_status(g_installer.checklist_items[g_installer.current_progress_step], CHECKLIST_IN_PROGRESS);
        progress_ring_set_label(g_installer.progress_ring, step_labels[g_installer.current_progress_step]);
    } else {
        // All done
        g_installer.overall_progress = 1000;
        progress_ring_set_progress(g_installer.progress_ring, 1000);
        progress_ring_set_label(g_installer.progress_ring, "Installation Complete!");

        // Show restart button
        widget_set_visible(g_installer.restart_btn, 1);
        widget_set_visible(g_installer.progress_back_btn, 1);
        widget_set_focus(g_installer.restart_btn, 1);
    }

    // Update progress ring
    u32 step_progress = 1000U / INSTALL_PROGRESS_COUNT;
    g_installer.overall_progress = (u32)g_installer.current_progress_step * step_progress;
    progress_ring_set_progress(g_installer.progress_ring, g_installer.overall_progress);
}