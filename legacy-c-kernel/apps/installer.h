/*
 * OrbitOS Installer Application
 * 3-Step Offline Installer Wizard: Welcome, Disk, Progress
 */

#ifndef INSTALLER_H
#define INSTALLER_H

#include <stdint.h>
#include "kernel.h"
#include "graphics.h"
#include "widgets.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Installer State
// ============================================================================

typedef enum {
    INSTALL_STEP_WELCOME = 0,
    INSTALL_STEP_DISK,
    INSTALL_STEP_PROGRESS,
    INSTALL_STEP_COMPLETE,
} install_step_t;

typedef enum {
    INSTALL_PROGRESS_PARTITION = 0,
    INSTALL_PROGRESS_FORMAT,
    INSTALL_PROGRESS_COPY,
    INSTALL_PROGRESS_BOOTLOADER,
    INSTALL_PROGRESS_FINALIZE,
    INSTALL_PROGRESS_COUNT,
} install_progress_step_t;

// Drive information
struct drive_info {
    char name[32];          // e.g., "sda", "nvme0n1"
    char label[64];         // e.g., "Samsung SSD 970"
    u64 capacity_bytes;     // Total capacity
    u64 used_bytes;         // Used space
    char filesystem[16];    // e.g., "ext4", "ntfs", "raw"
    int is_removable;
    int is_selected;
    int partition_count;
};

#define MAX_DRIVES 8

struct installer_state {
    install_step_t current_step;
    int total_steps;

    // Step 1: Welcome
    struct widget* language_dropdown;
    struct widget* keyboard_dropdown;
    struct widget* welcome_continue_btn;
    char selected_language[64];
    char selected_keyboard[64];

    // Step 2: Disk
    struct drive_info drives[MAX_DRIVES];
    int drive_count;
    int selected_drive_index;
    struct widget* drive_cards[MAX_DRIVES];
    struct widget* new_partition_btn;
    struct widget* format_btn;
    struct widget* refresh_btn;
    struct widget* disk_continue_btn;
    struct widget* disk_back_btn;

    // Step 3: Progress
    struct widget* progress_ring;
    struct widget* checklist_items[INSTALL_PROGRESS_COUNT];
    install_progress_step_t current_progress_step;
    u32 overall_progress;
    struct widget* restart_btn;
    struct widget* progress_back_btn;

    // Wizard card container
    struct widget* wizard_card;

    // Completion
    int installation_complete;
    int should_reboot;
};

// ============================================================================
// Functions
// ============================================================================

// Initialize installer
void installer_init(struct graphics_context* ctx, struct font* font);

// Main installer loop (returns when complete or cancelled)
int installer_run(struct graphics_context* ctx, struct font* font, struct framebuffer* fb);

// Cleanup
void installer_cleanup(void);

// Get installer state
struct installer_state* installer_get_state(void);

// Step handlers
void installer_step_welcome_enter(void);
void installer_step_disk_enter(void);
void installer_step_progress_enter(void);

// Input handling
void installer_handle_key(struct key_event* ev);
void installer_handle_mouse(i32 mx, i32 my, u8 buttons, u8 pressed);

// Rendering
void installer_render(struct graphics_context* ctx, struct font* font);

// Drive operations (stubs for now - would interface with block driver)
void installer_scan_drives(void);
int installer_create_partition(int drive_index, u64 start, u64 size);
int installer_format_partition(int drive_index, int partition_index, const char* fs_type);
int installer_copy_files(void);
int installer_install_bootloader(void);
int installer_finalize(void);

#ifdef __cplusplus
}
#endif

#endif // INSTALLER_H