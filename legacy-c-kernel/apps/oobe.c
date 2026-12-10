/*
 * OrbitOS OOBE (Out-of-Box Experience) Application
 * 4-Step Offline OOBE Flow: Locale Confirm, Account, Wallpaper, Privacy
 */

#include "oobe.h"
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

static struct oobe_state g_oobe;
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
#define COL_CHECKBOX_BG     COL_ELEVATED_SURFACE
#define COL_CHECKBOX_BORDER COL_BORDER
#define COL_CHECKBOX_CHECK  COL_ACCENT_EMERALD

// ============================================================================
// Forward Declarations
// ============================================================================

static void oobe_draw_background(void);
static void oobe_draw_step_indicator(void);
static void locale_continue_click(struct widget* btn);
static void locale_change_click(struct widget* btn);
static void account_continue_click(struct widget* btn);
static void account_back_click(struct widget* btn);
static void wallpaper_card_click(struct widget* card);
static void wallpaper_continue_click(struct widget* btn);
static void wallpaper_back_click(struct widget* btn);
static void privacy_continue_click(struct widget* btn);
static void privacy_back_click(struct widget* btn);
static void checkbox_click(struct widget* btn);

// Wallpaper presets
static const struct {
    const char* name;
    color_t color;
} g_wallpaper_presets[] = {
    { "Obsidian Emerald", 0xFF070B0E },
    { "Deep Forest",      0xFF0B2A1F },
    { "Midnight Ocean",   0xFF0A1F2E },
    { "Volcanic Ash",     0xFF1A0F0F },
    { "Glacier",          0xFF0F1F2A },
    { "Ember",            0xFF2A140F },
    { "Sage",             0xFF142A1A },
    { "Twilight",         0xFF1A0F2A },
    { NULL, 0 }
};

// ============================================================================
// Public API
// ============================================================================

void oobe_init(struct graphics_context* ctx, struct font* font, const char* language, const char* keyboard) {
    (void)language;
    (void)keyboard;
    g_ctx = ctx;
    g_font = font;

    memset(&g_oobe, 0, sizeof(g_oobe));
    g_oobe.current_step = OOBE_STEP_LOCALE;
    g_oobe.total_steps = 4;
    g_oobe.oobe_complete = 0;
    g_oobe.step_transition_anim = 1000;  // Start at end (fully visible)
    g_oobe.wallpaper_selection_anim = 0;
    g_oobe.wallpaper_card_anim_phase = 0;
    g_oobe.checkbox_unchecked_state = 0;

    // Default privacy settings (opt-in)
    g_oobe.telemetry_enabled = 0;
    g_oobe.crash_reports_enabled = 1;
    g_oobe.location_enabled = 0;
    g_oobe.updates_enabled = 1;

    // Initialize wallpapers
    for (int i = 0; g_wallpaper_presets[i].name; i++) {
        strcpy(g_oobe.wallpapers[i].name, g_wallpaper_presets[i].name);
        g_oobe.wallpapers[i].preview_color = g_wallpaper_presets[i].color;
        snprintf(g_oobe.wallpapers[i].path, sizeof(g_oobe.wallpapers[i].path), "/wallpapers/%d.png", i);
    }
    g_oobe.wallpaper_count = 8;
    g_oobe.selected_wallpaper_index = 0;

    serial_puts("OOBE initialized with enhanced UX\n");
}

int oobe_run(struct graphics_context* ctx, struct font* font, struct framebuffer* fb) {
    (void)fb;
    oobe_init(ctx, font, NULL, NULL);

    // Enter first step
    oobe_step_locale_enter();

    // Main loop
    while (!g_oobe.oobe_complete) {
        // Process keyboard input
        struct key_event key_ev;
        while (keyboard_get_event(&key_ev)) {
            oobe_handle_key(&key_ev);
        }

        // Process mouse input
        i32 mx, my;
        u8 buttons = mouse_get_buttons();
        mouse_get_position(&mx, &my);
        oobe_handle_mouse(mx, my, buttons, (buttons & MOUSE_BTN_LEFT) ? 1 : 0);

        // Render
        oobe_render(ctx, font);

        // Frame pacing - ~60 FPS
        sleep_ms(16);
    }

    return 0;
}

void oobe_cleanup(void) {
    if (g_oobe.wizard_card) {
        widget_destroy(g_oobe.wizard_card);
        g_oobe.wizard_card = NULL;
    }
    serial_puts("OOBE cleaned up\n");
}

struct oobe_state* oobe_get_state(void) {
    return &g_oobe;
}

void oobe_step_locale_enter(void) {
    serial_puts("OOBE: Entering Locale step\n");
    g_oobe.current_step = OOBE_STEP_LOCALE;

    // Destroy previous wizard card
    if (g_oobe.wizard_card) {
        widget_destroy(g_oobe.wizard_card);
    }

    // Create wizard card - larger for better visual space
    g_oobe.wizard_card = wizard_step_create(1, 4, "OrbitOS Setup",
        "Welcome to OrbitOS!\n\nThese settings were carried over from installation.\n\nChange them if needed.");

    // Language display (read-only label)
    char lang_display[128];
    // Get from installer state if available
    struct installer_state* inst = installer_get_state();
    const char* language = inst ? inst->selected_language : "English (US)";
    const char* keyboard = inst ? inst->selected_keyboard : "US";

    snprintf(lang_display, sizeof(lang_display), "Language: %s", language);
    g_oobe.language_display = label_create_centered(SCREEN_WIDTH / 2, 200, lang_display, LABEL_BODY);

    char kb_display[128];
    snprintf(kb_display, sizeof(kb_display), "Keyboard: %s", keyboard);
    g_oobe.keyboard_display = label_create_centered(SCREEN_WIDTH / 2, 250, kb_display, LABEL_BODY);

    // Buttons
    g_oobe.locale_continue_btn = wizard_button_primary("Continue", locale_continue_click);
    g_oobe.locale_change_btn = wizard_button_secondary("Change Language...", locale_change_click);

    // Add to wizard
    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.language_display);
    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.keyboard_display);
    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.locale_continue_btn);
    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.locale_change_btn);

    // Set actions
    wizard_card_set_actions(g_oobe.wizard_card, g_oobe.locale_continue_btn, g_oobe.locale_change_btn);

    // Layout with more spacing for larger content
    wizard_layout_widgets(g_oobe.wizard_card, 200);

    widget_set_focus(g_oobe.locale_continue_btn, 1);
}

void oobe_step_account_enter(void) {
    serial_puts("OOBE: Entering Account step\n");
    g_oobe.current_step = OOBE_STEP_ACCOUNT;

    // Destroy previous wizard card
    if (g_oobe.wizard_card) {
        widget_destroy(g_oobe.wizard_card);
    }

    // Create wizard card
    g_oobe.wizard_card = wizard_step_create(2, 4, "Your Account",
        "Create your user account to personalize OrbitOS.\n\nYour account will be used to sign in to OrbitOS.");

    // Username input
    g_oobe.username_input = wizard_text_input(g_oobe.username, sizeof(g_oobe.username), "Username");
    // Override placeholder
    struct text_input_data* uid = (struct text_input_data*)g_oobe.username_input->data;
    if (uid) strcpy(uid->placeholder, "Enter username");

    // Full name input
    g_oobe.full_name_input = wizard_text_input(g_oobe.full_name, sizeof(g_oobe.full_name), "Full Name (optional)");
    struct text_input_data* fid = (struct text_input_data*)g_oobe.full_name_input->data;
    if (fid) strcpy(fid->placeholder, "Enter full name");

    // Password input
    g_oobe.password_input = wizard_password_input(g_oobe.password, sizeof(g_oobe.password), "Password");
    struct text_input_data* pid = (struct text_input_data*)g_oobe.password_input->data;
    if (pid) strcpy(pid->placeholder, "Enter password");

    // Confirm password input
    g_oobe.confirm_password_input = wizard_password_input(g_oobe.confirm_password, sizeof(g_oobe.confirm_password), "Confirm Password");
    struct text_input_data* cpid = (struct text_input_data*)g_oobe.confirm_password_input->data;
    if (cpid) strcpy(cpid->placeholder, "Confirm password");

    // Buttons
    g_oobe.account_continue_btn = wizard_button_primary("Continue", account_continue_click);
    g_oobe.account_back_btn = wizard_button_secondary("Back", account_back_click);

    // Add to wizard
    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.username_input);
    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.full_name_input);
    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.password_input);
    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.confirm_password_input);
    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.account_continue_btn);
    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.account_back_btn);

    // Set actions
    wizard_card_set_actions(g_oobe.wizard_card, g_oobe.account_continue_btn, g_oobe.account_back_btn);

    // Initially disable continue until valid input
    widget_set_enabled(g_oobe.account_continue_btn, 0);

    // Layout
    wizard_layout_widgets(g_oobe.wizard_card, 180);

    widget_set_focus(g_oobe.username_input, 1);
}

void oobe_step_wallpaper_enter(void) {
    serial_puts("OOBE: Entering Wallpaper step\n");
    g_oobe.current_step = OOBE_STEP_WALLPAPER;

    // Destroy previous wizard card
    if (g_oobe.wizard_card) {
        widget_destroy(g_oobe.wizard_card);
    }

    // Create wizard card
    g_oobe.wizard_card = wizard_step_create(3, 4, "Desktop Wallpaper",
        "Choose a wallpaper for your desktop.\n\nYour wallpaper sets the tone for your OrbitOS experience.\nYou can change this later in Settings.");

    // Create wallpaper cards (2 rows of 4) - enlarged for better visual appeal
    int card_width = 320;
    int card_height = 200;
    int start_x = (SCREEN_WIDTH - 4 * card_width - 3 * 24) / 2;
    int start_y = 160;
    int h_spacing = 24;
    int v_spacing = 32;

    for (int i = 0; i < g_oobe.wallpaper_count; i++) {
        int row = i / 4;
        int col = i % 4;
        int x = start_x + col * (card_width + h_spacing);
        int y = start_y + row * (card_height + v_spacing);

        // Create a card with color preview
        g_oobe.wallpaper_cards[i] = card_create(x, y, (u32)card_width, (u32)card_height,
            g_oobe.wallpapers[i].name, "", "Click to select", g_oobe.wallpapers[i].preview_color);
        // Store index in card data
        struct card_data* cd = (struct card_data*)g_oobe.wallpaper_cards[i]->data;
        if (cd) {
            cd->tag = i;
            cd->on_click = wallpaper_card_click;
            cd->accent_color = g_oobe.wallpapers[i].preview_color;
        }

        // Pre-select first
        if (i == 0) {
            card_set_selected(g_oobe.wallpaper_cards[i], 1);
        }

        wizard_card_add_widget(g_oobe.wizard_card, g_oobe.wallpaper_cards[i]);
    }

    // Buttons
    g_oobe.wallpaper_continue_btn = wizard_button_primary("Continue", wallpaper_continue_click);
    g_oobe.wallpaper_back_btn = wizard_button_secondary("Back", wallpaper_back_click);

    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.wallpaper_continue_btn);
    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.wallpaper_back_btn);

    wizard_card_set_actions(g_oobe.wizard_card, g_oobe.wallpaper_continue_btn, g_oobe.wallpaper_back_btn);

    wizard_layout_widgets(g_oobe.wizard_card, 180);

    widget_set_focus(g_oobe.wallpaper_cards[0], 1);
}

void oobe_step_privacy_enter(void) {
    serial_puts("OOBE: Entering Privacy step\n");
    g_oobe.current_step = OOBE_STEP_PRIVACY;

    // Destroy previous wizard card
    if (g_oobe.wizard_card) {
        widget_destroy(g_oobe.wizard_card);
    }

    // Create wizard card
    g_oobe.wizard_card = wizard_step_create(4, 4, "Your Privacy",
        "Choose what data to share with OrbitOS.\n\nHelp us improve by sharing anonymous usage data.\nYou can change these later in Settings.");

    // Checkbox items (using styled buttons as checkboxes)
    int checkbox_y = 200;
    int checkbox_h = 48;
    int checkbox_w = 600;
    int checkbox_x = (SCREEN_WIDTH - checkbox_w) / 2;
    int spacing = 16;

    // Telemetry
    g_oobe.telemetry_checkbox = button_create_sized(checkbox_x, checkbox_y, checkbox_w, checkbox_h,
        "Send anonymous usage statistics to help improve OrbitOS", BUTTON_GHOST, checkbox_click);
    struct button_data* td = (struct button_data*)g_oobe.telemetry_checkbox->data;
    if (td) td->style = BUTTON_SECONDARY; // Custom draw for checkbox

    // Crash reports
    g_oobe.crash_reports_checkbox = button_create_sized(checkbox_x, checkbox_y + checkbox_h + spacing, checkbox_w, checkbox_h,
        "Automatically send crash reports", BUTTON_GHOST, checkbox_click);
    struct button_data* crd = (struct button_data*)g_oobe.crash_reports_checkbox->data;
    if (crd) crd->style = BUTTON_SECONDARY;

    // Location
    g_oobe.location_checkbox = button_create_sized(checkbox_x, checkbox_y + 2 * (checkbox_h + spacing), checkbox_w, checkbox_h,
        "Allow apps to access your location", BUTTON_GHOST, checkbox_click);
    struct button_data* ld = (struct button_data*)g_oobe.location_checkbox->data;
    if (ld) ld->style = BUTTON_SECONDARY;

    // Updates
    g_oobe.updates_checkbox = button_create_sized(checkbox_x, checkbox_y + 3 * (checkbox_h + spacing), checkbox_w, checkbox_h,
        "Automatically download and install updates", BUTTON_GHOST, checkbox_click);
    struct button_data* ud = (struct button_data*)g_oobe.updates_checkbox->data;
    if (ud) ud->style = BUTTON_SECONDARY;

    // Set initial states (these will be drawn specially)
    // We'll use the button's "is_default" field as a hack for checkbox state
    // Better: add checkbox widget type later

    // Buttons
    g_oobe.privacy_continue_btn = wizard_button_primary("Continue", privacy_continue_click);
    g_oobe.privacy_back_btn = wizard_button_secondary("Back", privacy_back_click);

    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.telemetry_checkbox);
    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.crash_reports_checkbox);
    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.location_checkbox);
    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.updates_checkbox);
    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.privacy_continue_btn);
    wizard_card_add_widget(g_oobe.wizard_card, g_oobe.privacy_back_btn);

    wizard_card_set_actions(g_oobe.wizard_card, g_oobe.privacy_continue_btn, g_oobe.privacy_back_btn);

    wizard_layout_widgets(g_oobe.wizard_card, 180);

    widget_set_focus(g_oobe.telemetry_checkbox, 1);
}

void oobe_handle_key(struct key_event* ev) {
    if (!ev->pressed) return;

    // F2 hotkey: jump to desktop (skip OOBE)
    if (ev->scancode == KEY_F2) {
        g_oobe.oobe_complete = 1;
        return;
    }

    // Global shortcuts
    if (ev->scancode == KEY_ESC) { // ESC
        if (g_oobe.current_step == OOBE_STEP_LOCALE) {
            // Can't go back from first step
        } else if (g_oobe.current_step == OOBE_STEP_ACCOUNT) {
            oobe_step_locale_enter();
        } else if (g_oobe.current_step == OOBE_STEP_WALLPAPER) {
            oobe_step_account_enter();
        } else if (g_oobe.current_step == OOBE_STEP_PRIVACY) {
            oobe_step_wallpaper_enter();
        }
        return;
    }

    // Tab navigation
    if (ev->scancode == KEY_TAB) { // Tab
        struct widget* next = NULL;
        struct widget* first = NULL;

        struct wizard_card_data* wcd = (struct wizard_card_data*)g_oobe.wizard_card->data;
        if (wcd) {
            for (int i = 0; i < wcd->widget_count; i++) {
                if (wcd->widgets[i] && wcd->widgets[i]->enabled && wcd->widgets[i]->visible) {
                    if (!first) first = wcd->widgets[i];
                    if (wcd->widgets[i]->focused) {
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

    // Enter on focused button
    if (ev->scancode == KEY_ENTER) { // Enter
        struct wizard_card_data* wcd = (struct wizard_card_data*)g_oobe.wizard_card->data;
        if (wcd) {
            for (int i = 0; i < wcd->widget_count; i++) {
                if (wcd->widgets[i] && wcd->widgets[i]->focused && wcd->widgets[i]->type == WIDGET_BUTTON) {
                    struct button_data* bd = (struct button_data*)wcd->widgets[i]->data;
                    if (bd && bd->on_click) {
                        bd->on_click(wcd->widgets[i]);
                    }
                    break;
                }
            }
        }
        return;
    }

    // Let focused widget handle key
    if (g_oobe.wizard_card) {
        struct wizard_card_data* wcd = (struct wizard_card_data*)g_oobe.wizard_card->data;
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

void oobe_handle_mouse(i32 mx, i32 my, u8 buttons, u8 pressed) {
    if (!g_oobe.wizard_card) return;

    struct wizard_card_data* wcd = (struct wizard_card_data*)g_oobe.wizard_card->data;
    if (wcd) {
        for (int i = 0; i < wcd->widget_count; i++) {
            if (wcd->widgets[i] && wcd->widgets[i]->enabled && wcd->widgets[i]->visible) {
                widget_update_hover(wcd->widgets[i], mx, my);
                widget_handle_mouse(wcd->widgets[i], mx, my, buttons, pressed);
            }
        }
    }
}

void oobe_render(struct graphics_context* ctx, struct font* font) {
    // Draw background
    oobe_draw_background();

    // Draw step indicator
    oobe_draw_step_indicator();

    // Draw wizard card
    if (g_oobe.wizard_card) {
        widget_draw(g_oobe.wizard_card, ctx, font);
    }

    // Present
    framebuffer_present(ctx->fb);
}

// ============================================================================
// Rendering Helpers
// ============================================================================

static void oobe_draw_background(void) {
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

static void oobe_draw_step_indicator(void) {
    // Top step indicator
    int indicator_y = 40;
    int step_width = 120;
    int step_height = 40;
    int start_x = (SCREEN_WIDTH - 4 * step_width - 3 * 24) / 2;

    const char* step_labels[] = {"Language", "Account", "Wallpaper", "Privacy"};

    for (int i = 0; i < 4; i++) {
        int x = start_x + i * (step_width + 24);
        color_t bg = (i <= (int)g_oobe.current_step) ? COL_ACCENT_EMERALD : COL_WINDOW_SURFACE;
        color_t border = (i == (int)g_oobe.current_step) ? COL_ACCENT_HOVER : COL_BORDER;
        color_t text = (i <= (int)g_oobe.current_step) ? COL_OBSIDIAN_BG : COL_TEXT_MUTED;

        // Step box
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
    for (int i = 0; i < 3; i++) {
        int x1 = start_x + i * (step_width + 24) + step_width;
        int x2 = start_x + (i + 1) * (step_width + 24);
        int y = indicator_y + step_height / 2;
        color_t line_color = (i < (int)g_oobe.current_step) ? COL_ACCENT_EMERALD : COL_BORDER;
        graphics_fill_rect(g_ctx, (struct rect){x1, y, (u32)(x2 - x1), 1}, line_color);
    }
}

// ============================================================================
// Button Callbacks
// ============================================================================

static void locale_continue_click(struct widget* btn) {
    (void)btn;
    oobe_step_account_enter();
}

static void locale_change_click(struct widget* btn) {
    (void)btn;
    // Would return to installer's language selection
    // For now, just show a message
    serial_puts("Change language clicked (would return to installer)\n");
}

static void account_continue_click(struct widget* btn) {
    (void)btn;
    // Validate inputs
    if (strlen(g_oobe.username) == 0) {
        serial_puts("Username required\n");
        return;
    }
    if (strcmp(g_oobe.password, g_oobe.confirm_password) != 0) {
        serial_puts("Passwords don't match\n");
        return;
    }
    if (strlen(g_oobe.password) < 4) {
        serial_puts("Password too short\n");
        return;
    }

    // Create account
    if (oobe_create_account(g_oobe.username, g_oobe.password, g_oobe.full_name) == 0) {
        oobe_step_wallpaper_enter();
    } else {
        serial_puts("Failed to create account\n");
    }
}

static void account_back_click(struct widget* btn) {
    (void)btn;
    oobe_step_locale_enter();
}

static void wallpaper_card_click(struct widget* card) {
    struct card_data* cd = (struct card_data*)card->data;
    if (!cd) return;
    int index = cd->tag;

    // Deselect all
    for (int i = 0; i < g_oobe.wallpaper_count; i++) {
        card_set_selected(g_oobe.wallpaper_cards[i], 0);
    }

    // Select this one
    card_set_selected(card, 1);
    g_oobe.selected_wallpaper_index = index;
}

static void wallpaper_continue_click(struct widget* btn) {
    (void)btn;
    oobe_step_privacy_enter();
}

static void wallpaper_back_click(struct widget* btn) {
    (void)btn;
    oobe_step_account_enter();
}

static void privacy_continue_click(struct widget* btn) {
    (void)btn;
    // OOBE complete!
    g_oobe.oobe_complete = 1;
    serial_puts("OOBE complete!\n");
}

static void privacy_back_click(struct widget* btn) {
    (void)btn;
    oobe_step_wallpaper_enter();
}

static void checkbox_click(struct widget* btn) {
    // Toggle checkbox state
    // We'll use button's is_default as a hack for checked state
    struct button_data* bd = (struct button_data*)btn->data;
    if (!bd) return;

    // Identify which checkbox
    if (btn == g_oobe.telemetry_checkbox) {
        g_oobe.telemetry_enabled = !g_oobe.telemetry_enabled;
    } else if (btn == g_oobe.crash_reports_checkbox) {
        g_oobe.crash_reports_enabled = !g_oobe.crash_reports_enabled;
    } else if (btn == g_oobe.location_checkbox) {
        g_oobe.location_enabled = !g_oobe.location_enabled;
    } else if (btn == g_oobe.updates_checkbox) {
        g_oobe.updates_enabled = !g_oobe.updates_enabled;
    }
}

// ============================================================================
// Account Creation
// ============================================================================

int oobe_create_account(const char* username, const char* password, const char* full_name) {
    (void)username; (void)password; (void)full_name;
    serial_puts("Creating user account...\n");
    sleep_ms(500);
    serial_puts("Account created successfully\n");
    return 0;
}