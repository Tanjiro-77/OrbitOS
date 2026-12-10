/*
 * OrbitOS OOBE (Out-of-Box Experience) Application
 * 4-Step Offline OOBE Flow: Locale Confirm, Account, Wallpaper, Privacy
 */

#ifndef OOBE_H
#define OOBE_H

#include <stdint.h>
#include "kernel.h"
#include "graphics.h"
#include "widgets.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// OOBE State
// ============================================================================

typedef enum {
    OOBE_STEP_LOCALE = 0,      // Confirm locale/keyboard from installer
    OOBE_STEP_ACCOUNT,         // Create user account
    OOBE_STEP_WALLPAPER,       // Select wallpaper
    OOBE_STEP_PRIVACY,         // Privacy settings
    OOBE_STEP_COMPLETE,
} oobe_step_t;

#define MAX_WALLPAPERS 8

struct wallpaper_info {
    char name[64];
    char path[128];
    color_t preview_color;  // For now, color swatch instead of actual image
};

struct oobe_state {
    oobe_step_t current_step;
    int total_steps;

    // Animation state
    u32 step_transition_anim;     // 0-1000 for step transitions
    int animating_step_change;

    // Step 1: Locale Confirm
    struct widget* locale_confirm_label;
    struct widget* language_display;
    struct widget* keyboard_display;
    struct widget* locale_continue_btn;
    struct widget* locale_change_btn;

    // Step 2: Account
    struct widget* username_input;
    struct widget* password_input;
    struct widget* confirm_password_input;
    struct widget* full_name_input;
    struct widget* account_continue_btn;
    struct widget* account_back_btn;
    char username[64];
    char password[64];
    char confirm_password[64];
    char full_name[64];

    // Step 3: Wallpaper - Larger cards with selection animation
    struct wallpaper_info wallpapers[MAX_WALLPAPERS];
    int wallpaper_count;
    int selected_wallpaper_index;
    struct widget* wallpaper_cards[MAX_WALLPAPERS];
    struct widget* wallpaper_continue_btn;
    struct widget* wallpaper_back_btn;
    u32 wallpaper_selection_anim;   // Animation for card selection
    u32 wallpaper_card_anim_phase; // Staggered animation for each card

    // Step 4: Privacy
    struct widget* telemetry_checkbox;
    struct widget* crash_reports_checkbox;
    struct widget* location_checkbox;
    struct widget* updates_checkbox;
    struct widget* privacy_continue_btn;
    struct widget* privacy_back_btn;
    int telemetry_enabled;
    int crash_reports_enabled;
    int location_enabled;
    int updates_enabled;
    int checkbox_unchecked_state;   // Visual state for unchecked

    // Wizard card container
    struct widget* wizard_card;

    // Completion
    int oobe_complete;
};

// ============================================================================
// Functions
// ============================================================================

// Initialize OOBE
void oobe_init(struct graphics_context* ctx, struct font* font, const char* language, const char* keyboard);

// Main OOBE loop (returns when complete)
int oobe_run(struct graphics_context* ctx, struct font* font, struct framebuffer* fb);

// Cleanup
void oobe_cleanup(void);

// Get OOBE state
struct oobe_state* oobe_get_state(void);

// Step handlers
void oobe_step_locale_enter(void);
void oobe_step_account_enter(void);
void oobe_step_wallpaper_enter(void);
void oobe_step_privacy_enter(void);

// Input handling
void oobe_handle_key(struct key_event* ev);
void oobe_handle_mouse(i32 mx, i32 my, u8 buttons, u8 pressed);

// Rendering
void oobe_render(struct graphics_context* ctx, struct font* font);

// Account creation
int oobe_create_account(const char* username, const char* password, const char* full_name);

#ifdef __cplusplus
}
#endif

#endif // OOBE_H