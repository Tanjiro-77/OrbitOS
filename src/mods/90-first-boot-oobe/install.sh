#!/bin/bash
# First-Boot OOBE (Out-of-Box Experience) for OrbitOS
# This module installs a first-boot wizard that runs on the first login

set -e
set -o pipefail
set -u

print_ok "Installing OrbitOS First-Boot OOBE..."

# Install required packages
apt install $INTERACTIVE --no-install-recommends \
    python3-gi python3-gi-cairo gir1.2-gtk-4.0 gir1.2-gdk-4.0 \
    gir1.2-adw-1 libadwaita-1-dev \
    network-manager-gnome \
    policykit-1 \
    xdg-utils \
    gnome-control-center \
    gsettings-desktop-schemas \
    dconf-cli

judge "Install OOBE dependencies"

# Copy OOBE logo to expected location
if [ -f ./orbitos-logo-text.png ]; then
    cp ./orbitos-logo-text.png /usr/share/pixmaps/orbitos-logo-text.png
elif [ -f /usr/share/pixmaps/ubuntu-logo-text.png ]; then
    cp /usr/share/pixmaps/ubuntu-logo-text.png /usr/share/pixmaps/orbitos-logo-text.png
fi
judge "Copy OOBE logo"

# Create the OOBE Python application
mkdir -p /usr/lib/orbitos-oobe

cat << 'PYEOF' > /usr/lib/orbitos-oobe/oobe.py
#!/usr/bin/env python3
"""
OrbitOS First-Boot OOBE (Out-of-Box Experience)
A modern GTK4/libadwaita setup wizard for first boot
"""

import gi
gi.require_version('Gtk', '4.0')
gi.require_version('Adw', '1')
gi.require_version('Gdk', '4.0')
from gi.repository import Gtk, Adw, Gdk, Gio, GLib

import os
import subprocess
import json
import shutil
from pathlib import Path

class OOBEApplication(Adw.Application):
    def __init__(self):
        super().__init__(application_id='com.orbitos.OOBE', flags=Gio.ApplicationFlags.FLAGS_NONE)
        self.connect('activate', self.on_activate)

        # State
        self.current_page = 0
        self.pages = []
        self.user_data = {
            'language': 'en_US',
            'keyboard': 'us',
            'timezone': 'America/Los_Angeles',
            'username': '',
            'fullname': '',
            'password': '',
            'password_confirm': '',
            'require_password': True,
            'auto_login': False,
            'privacy_telemetry': False,
            'privacy_location': False,
            'theme': 'system',  # light, dark, system
            'wallpaper': 'default',
        }

    def on_activate(self, app):
        # Check if already completed
        if self.is_oobe_completed():
            return

        self.create_pages()
        self.build_window()
        self.window.present()

    def is_oobe_completed(self):
        """Check if OOBE has already been completed"""
        marker_file = Path.home() / '.config' / 'orbitos-oobe-done'
        system_marker = Path('/etc/orbitos-oobe-done')
        return marker_file.exists() or system_marker.exists()

    def mark_oobe_completed(self):
        """Mark OOBE as completed"""
        marker_file = Path.home() / '.config' / 'orbitos-oobe-done'
        marker_file.parent.mkdir(parents=True, exist_ok=True)
        marker_file.touch()
        # Also create system-wide marker
        try:
            Path('/etc/orbitos-oobe-done').touch()
        except PermissionError:
            pass

    def create_pages(self):
        """Create all wizard pages"""
        self.pages = [
            self.create_welcome_page(),
            self.create_language_page(),
            self.create_keyboard_page(),
            self.create_network_page(),
            self.create_user_page(),
            self.create_privacy_page(),
            self.create_desktop_page(),
            self.create_ready_page(),
        ]

    def build_window(self):
        """Build the main window"""
        self.window = Adw.ApplicationWindow(application=self)
        self.window.set_title("Welcome to OrbitOS")
        self.window.set_default_size(900, 600)
        self.window.set_resizable(False)

        # Main layout
        main_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        self.window.set_content(main_box)

        # Header bar area
        header_box = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=12)
        header_box.add_css_class('oobe-header')
        header_box.set_margin_top(24)
        header_box.set_margin_bottom(24)
        header_box.set_margin_start(48)
        header_box.set_margin_end(48)

        # Logo
        logo = Gtk.Image.new_from_file('/usr/share/pixmaps/orbitos-logo-text.png')
        logo.set_pixel_size(48)
        header_box.append(logo)

        # Title
        title_label = Gtk.Label(label="Welcome to OrbitOS")
        title_label.add_css_class('oobe-title')
        title_label.set_halign(Gtk.Align.START)
        header_box.append(title_label)

        main_box.append(header_box)

        # Progress indicator
        self.progress_stack = Adw.ViewStack()
        self.progress_stack.set_vexpand(True)
        self.progress_stack.set_hexpand(True)

        for i, page in enumerate(self.pages):
            self.progress_stack.add_named(page, f'page{i}')

        main_box.append(self.progress_stack)

        # Navigation bar
        nav_box = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=12)
        nav_box.add_css_class('oobe-nav')
        nav_box.set_margin_top(16)
        nav_box.set_margin_bottom(24)
        nav_box.set_margin_start(48)
        nav_box.set_margin_end(48)

        # Back button
        self.back_button = Gtk.Button(label="Back")
        self.back_button.add_css_class('oobe-nav-button')
        self.back_button.connect('clicked', self.on_back_clicked)
        self.back_button.set_sensitive(False)
        nav_box.append(self.back_button)

        nav_box.append(Gtk.Box(hexpand=True))  # Spacer

        # Page indicator
        self.page_indicator = Gtk.Label()
        self.page_indicator.add_css_class('oobe-page-indicator')
        nav_box.append(self.page_indicator)

        nav_box.append(Gtk.Box(hexpand=True))  # Spacer

        # Next/Continue button
        self.next_button = Gtk.Button(label="Continue")
        self.next_button.add_css_class('suggested-action')
        self.next_button.add_css_class('oobe-nav-button')
        self.next_button.connect('clicked', self.on_next_clicked)
        nav_box.append(self.next_button)

        main_box.append(nav_box)

        # Apply CSS
        self.apply_css()

        # Show first page
        self.show_page(0)

    def apply_css(self):
        """Apply custom CSS styling"""
        css = """
        .oobe-header {
            border-bottom: 1px solid @borders;
        }
        .oobe-title {
            font-size: 28px;
            font-weight: 600;
            color: @fg;
        }
        .oobe-nav {
            border-top: 1px solid @borders;
        }
        .oobe-nav-button {
            min-width: 100px;
            min-height: 40px;
            font-size: 14px;
            font-weight: 500;
        }
        .oobe-page-indicator {
            font-size: 13px;
            color: @secondary-text;
        }
        .oobe-page {
            padding: 24px 48px;
        }
        .oobe-page-title {
            font-size: 24px;
            font-weight: 600;
            margin-bottom: 8px;
        }
        .oobe-page-subtitle {
            font-size: 15px;
            color: @secondary-text;
            margin-bottom: 32px;
        }
        .oobe-section {
            margin-bottom: 24px;
        }
        .oobe-section-title {
            font-size: 16px;
            font-weight: 600;
            margin-bottom: 12px;
        }
        .oobe-input-row {
            margin-bottom: 16px;
        }
        .oobe-input-label {
            font-size: 14px;
            font-weight: 500;
            margin-bottom: 6px;
        }
        .oobe-entry {
            min-height: 44px;
            font-size: 15px;
        }
        .oobe-combo {
            min-height: 44px;
            font-size: 15px;
        }
        .oobe-checkbox {
            margin-top: 8px;
            margin-bottom: 8px;
        }
        .oobe-radio-group {
            margin-top: 12px;
        }
        .oobe-radio-label {
            font-size: 14px;
            margin-bottom: 8px;
        }
        .oobe-wallpaper-grid {
            margin-top: 12px;
        }
        .oobe-wallpaper-item {
            border: 2px solid transparent;
            border-radius: 12px;
            overflow: hidden;
            transition: border-color 0.2s;
        }
        .oobe-wallpaper-item:selected {
            border-color: @accent;
        }
        .oobe-wallpaper-image {
            width: 160px;
            height: 90px;
        }
        .oobe-ready-list {
            margin-top: 24px;
        }
        .oobe-ready-item {
            font-size: 14px;
            margin-bottom: 12px;
        }
        .oobe-ready-item:before {
            content: "✓ ";
            color: @success;
            font-weight: bold;
        }
        """
        css_provider = Gtk.CssProvider()
        css_provider.load_from_data(css.encode())
        Gtk.StyleContext.add_provider_for_display(
            Gdk.Display.get_default(),
            css_provider,
            Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION
        )

    def create_welcome_page(self):
        """Create welcome page"""
        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        box.add_css_class('oobe-page')
        box.set_valign(Gtk.Align.CENTER)
        box.set_halign(Gtk.Align.CENTER)
        box.set_vexpand(True)

        # Large logo
        logo = Gtk.Image.new_from_file('/usr/share/pixmaps/orbitos-logo-text.png')
        logo.set_pixel_size(128)
        box.append(logo)

        # Title
        title = Gtk.Label(label="Welcome to OrbitOS")
        title.add_css_class('oobe-page-title')
        title.set_margin_top(32)
        box.append(title)

        # Subtitle
        subtitle = Gtk.Label(
            label="Let's set up your new OrbitOS system in just a few steps."
        )
        subtitle.add_css_class('oobe-page-subtitle')
        box.append(subtitle)

        # Feature highlights
        features_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=16)
        features_box.set_margin_top(48)
        features_box.set_halign(Gtk.Align.CENTER)

        features = [
            ("Modern Desktop", "GNOME 47 with OrbitOS customizations"),
            ("Privacy First", "You control your data and telemetry"),
            ("Ready to Work", "Pre-installed apps for productivity"),
            ("Beautiful Design", "Fluent-inspired theme and icons"),
        ]

        for feat_title, feat_desc in features:
            feat_box = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=16)
            feat_box.set_size_request(500, -1)

            icon = Gtk.Image.new_from_icon_name('starred-symbolic')
            icon.set_pixel_size(24)
            icon.add_css_class('accent')
            feat_box.append(icon)

            text_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=4)
            text_box.set_vexpand(True)

            title_label = Gtk.Label(label=feat_title)
            title_label.add_css_class('title-4')
            title_label.set_halign(Gtk.Align.START)
            text_box.append(title_label)

            desc_label = Gtk.Label(label=feat_desc)
            desc_label.add_css_class('dim-label')
            desc_label.set_halign(Gtk.Align.START)
            text_box.append(desc_label)

            feat_box.append(text_box)
            features_box.append(feat_box)

        box.append(features_box)

        return box

    def create_language_page(self):
        """Create language selection page"""
        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        box.add_css_class('oobe-page')
        box.set_valign(Gtk.Align.CENTER)
        box.set_halign(Gtk.Align.CENTER)
        box.set_vexpand(True)

        title = Gtk.Label(label="Select Your Language")
        title.add_css_class('oobe-page-title')
        box.append(title)

        subtitle = Gtk.Label(
            label="This will be the system language used for the interface."
        )
        subtitle.add_css_class('oobe-page-subtitle')
        box.append(subtitle)

        # Language list
        scrolled = Gtk.ScrolledWindow()
        scrolled.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC)
        scrolled.set_size_request(500, 300)
        scrolled.set_vexpand(True)
        box.append(scrolled)

        self.language_list = Gtk.ListBox()
        self.language_list.set_selection_mode(Gtk.SelectionMode.SINGLE)
        scrolled.set_child(self.language_list)

        languages = [
            ('en_US', 'English (US)'),
            ('en_GB', 'English (UK)'),
            ('zh_CN', '简体中文'),
            ('zh_TW', '繁體中文'),
            ('zh_HK', '繁體中文 (香港)'),
            ('ja_JP', '日本語'),
            ('ko_KR', '한국어'),
            ('de_DE', 'Deutsch'),
            ('fr_FR', 'Français'),
            ('es_ES', 'Español'),
            ('it_IT', 'Italiano'),
            ('pt_BR', 'Português (Brasil)'),
            ('pt_PT', 'Português (Portugal)'),
            ('ru_RU', 'Русский'),
            ('ar_SA', 'العربية'),
            ('nl_NL', 'Nederlands'),
            ('pl_PL', 'Polski'),
            ('tr_TR', 'Türkçe'),
            ('vi_VN', 'Tiếng Việt'),
            ('th_TH', 'ไทย'),
            ('sv_SE', 'Svenska'),
            ('ro_RO', 'Română'),
        ]

        for code, name in languages:
            row = Adw.ActionRow(title=name)
            row.set_activatable(True)
            row.set_selectable(True)
            row.language_code = code
            self.language_list.append(row)

        self.language_list.connect('row-selected', self.on_language_selected)

        # Select default
        for row in self.language_list:
            if hasattr(row, 'language_code') and row.language_code == 'en_US':
                self.language_list.select_row(row)
                break

        return box

    def on_language_selected(self, listbox, row):
        if row:
            self.user_data['language'] = row.language_code

    def create_keyboard_page(self):
        """Create keyboard layout page"""
        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        box.add_css_class('oobe-page')
        box.set_valign(Gtk.Align.CENTER)
        box.set_halign(Gtk.Align.CENTER)
        box.set_vexpand(True)

        title = Gtk.Label(label="Keyboard Layout")
        title.add_css_class('oobe-page-title')
        box.append(title)

        subtitle = Gtk.Label(
            label="Choose your keyboard layout. You can add more later in Settings."
        )
        subtitle.add_css_class('oobe-page-subtitle')
        box.append(subtitle)

        # Keyboard combo
        self.keyboard_combo = Adw.ComboRow(title="Keyboard Layout")
        self.keyboard_combo.set_halign(Gtk.Align.CENTER)
        self.keyboard_combo.set_size_request(400, -1)
        box.append(self.keyboard_combo)

        # Populate with common layouts
        model = Gtk.StringList()
        layouts = [
            ('us', 'English (US)'),
            ('us_intl', 'English (US, International)'),
            ('gb', 'English (UK)'),
            ('de', 'German'),
            ('fr', 'French'),
            ('es', 'Spanish'),
            ('it', 'Italian'),
            ('jp', 'Japanese'),
            ('kr', 'Korean'),
            ('cn', 'Chinese (Pinyin)'),
            ('ru', 'Russian'),
            ('ar', 'Arabic'),
            ('tr', 'Turkish'),
        ]
        for code, name in layouts:
            model.append(f"{name} ({code})")
        self.keyboard_combo.set_model(model)
        self.keyboard_combo.set_selected(0)
        self.keyboard_combo.connect('notify::selected', self.on_keyboard_changed)

        # Test input area
        test_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
        test_box.set_margin_top(32)
        test_box.set_halign(Gtk.Align.CENTER)

        test_label = Gtk.Label(label="Test your keyboard:")
        test_label.add_css_class('oobe-section-title')
        test_box.append(test_label)

        self.keyboard_test_entry = Gtk.Entry()
        self.keyboard_test_entry.set_placeholder_text("Type here to test...")
        self.keyboard_test_entry.set_size_request(400, 44)
        self.keyboard_test_entry.add_css_class('oobe-entry')
        test_box.append(self.keyboard_test_entry)

        box.append(test_box)

        return box

    def on_keyboard_changed(self, combo, _):
        selected = combo.get_selected_item()
        if selected:
            text = selected.get_string()
            code = text.split('(')[-1].rstrip(')')
            self.user_data['keyboard'] = code

    def create_network_page(self):
        """Create network/WiFi page"""
        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        box.add_css_class('oobe-page')
        box.set_valign(Gtk.Align.CENTER)
        box.set_halign(Gtk.Align.CENTER)
        box.set_vexpand(True)

        title = Gtk.Label(label="Network Connection")
        title.add_css_class('oobe-page-title')
        box.append(title)

        subtitle = Gtk.Label(
            label="Connect to Wi-Fi or use wired connection. You can skip this step."
        )
        subtitle.add_css_class('oobe-page-subtitle')
        box.append(subtitle)

        # Network manager widget area
        network_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=16)
        network_box.set_halign(Gtk.Align.CENTER)
        network_box.set_size_request(500, 300)
        box.append(network_box)

        # Check for NetworkManager
        try:
            result = subprocess.run(['nmcli', '-t', '-f', 'DEVICE,TYPE,STATE', 'device'],
                                  capture_output=True, text=True, timeout=5)
            devices = result.stdout.strip().split('\n')

            has_wifi = False
            has_ethernet = False

            for device in devices:
                parts = device.split(':')
                if len(parts) >= 3:
                    if parts[1] == 'wifi':
                        has_wifi = True
                    elif parts[1] == 'ethernet':
                        has_ethernet = True

            if has_ethernet:
                eth_row = Adw.ActionRow(
                    title="Wired Connection",
                    subtitle="Ethernet cable detected"
                )
                eth_row.add_prefix(Gtk.Image.new_from_icon_name('network-wired-symbolic'))
                network_box.append(eth_row)

            if has_wifi:
                wifi_row = Adw.ActionRow(
                    title="Wi-Fi Networks",
                    subtitle="Click to select a network"
                )
                wifi_row.add_prefix(Gtk.Image.new_from_icon_name('network-wireless-symbolic'))
                wifi_row.set_activatable(True)
                wifi_row.connect('activated', self.on_wifi_clicked)
                network_box.append(wifi_row)

            if not has_wifi and not has_ethernet:
                no_net = Gtk.Label(label="No network devices detected")
                no_net.add_css_class('dim-label')
                network_box.append(no_net)

        except Exception as e:
            error_label = Gtk.Label(label=f"Network detection failed: {e}")
            error_label.add_css_class('dim-label')
            network_box.append(error_label)

        # Skip button
        skip_button = Gtk.Button(label="Skip for Now")
        skip_button.add_css_class('oobe-nav-button')
        skip_button.connect('clicked', lambda _: self.show_page(self.current_page + 1))
        skip_button.set_halign(Gtk.Align.CENTER)
        skip_button.set_margin_top(24)
        box.append(skip_button)

        return box

    def on_wifi_clicked(self, row):
        """Open Wi-Fi settings dialog"""
        # Launch nm-connection-editor or gnome-control-center wifi
        subprocess.Popen(['gnome-control-center', 'wifi'])

    def create_user_page(self):
        """Create user account page"""
        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        box.add_css_class('oobe-page')
        box.set_valign(Gtk.Align.CENTER)
        box.set_halign(Gtk.Align.CENTER)
        box.set_vexpand(True)

        title = Gtk.Label(label="Create Your Account")
        title.add_css_class('oobe-page-title')
        box.append(title)

        subtitle = Gtk.Label(
            label="This will be your main user account with administrator privileges."
        )
        subtitle.add_css_class('oobe-page-subtitle')
        box.append(subtitle)

        # Form
        form_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=16)
        form_box.set_halign(Gtk.Align.CENTER)
        form_box.set_size_request(450, -1)
        box.append(form_box)

        # Full name
        name_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=6)
        name_label = Gtk.Label(label="Full Name")
        name_label.add_css_class('oobe-input-label')
        name_label.set_halign(Gtk.Align.START)
        name_box.append(name_label)

        self.fullname_entry = Gtk.Entry()
        self.fullname_entry.set_placeholder_text("Your Name")
        self.fullname_entry.add_css_class('oobe-entry')
        name_box.append(self.fullname_entry)
        form_box.append(name_box)

        # Username
        user_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=6)
        user_label = Gtk.Label(label="Username")
        user_label.add_css_class('oobe-input-label')
        user_label.set_halign(Gtk.Align.START)
        user_box.append(user_label)

        self.username_entry = Gtk.Entry()
        self.username_entry.set_placeholder_text("username")
        self.username_entry.add_css_class('oobe-entry')
        self.username_entry.connect('changed', self.on_username_changed)
        user_box.append(self.username_entry)
        form_box.append(user_box)

        # Password
        pass_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=6)
        pass_label = Gtk.Label(label="Password")
        pass_label.add_css_class('oobe-input-label')
        pass_label.set_halign(Gtk.Align.START)
        pass_box.append(pass_label)

        self.password_entry = Gtk.Entry()
        self.password_entry.set_placeholder_text("Enter password")
        self.password_entry.set_visibility(False)
        self.password_entry.add_css_class('oobe-entry')
        pass_box.append(self.password_entry)
        form_box.append(pass_box)

        # Confirm password
        confirm_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=6)
        confirm_label = Gtk.Label(label="Confirm Password")
        confirm_label.add_css_class('oobe-input-label')
        confirm_label.set_halign(Gtk.Align.START)
        confirm_box.append(confirm_label)

        self.confirm_entry = Gtk.Entry()
        self.confirm_entry.set_placeholder_text("Confirm password")
        self.confirm_entry.set_visibility(False)
        self.confirm_entry.add_css_class('oobe-entry')
        confirm_box.append(self.confirm_entry)
        form_box.append(confirm_box)

        # Options
        options_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12)
        options_box.set_margin_top(16)

        self.require_pass_check = Gtk.CheckButton(label="Require password to log in")
        self.require_pass_check.set_active(True)
        self.require_pass_check.connect('toggled', self.on_require_pass_toggled)
        options_box.append(self.require_pass_check)

        self.auto_login_check = Gtk.CheckButton(label="Log in automatically (no password prompt)")
        self.auto_login_check.set_active(False)
        self.auto_login_check.set_sensitive(False)
        self.auto_login_check.connect('toggled', self.on_auto_login_toggled)
        options_box.append(self.auto_login_check)

        form_box.append(options_box)

        # Validation message
        self.user_error_label = Gtk.Label()
        self.user_error_label.add_css_class('error')
        self.user_error_label.set_visible(False)
        form_box.append(self.user_error_label)

        return box

    def on_username_changed(self, entry):
        text = entry.get_text().lower().replace(' ', '_')
        # Filter to valid username chars
        import re
        text = re.sub(r'[^a-z0-9_-]', '', text)
        entry.set_text(text)
        self.user_data['username'] = text

    def on_require_pass_toggled(self, check):
        self.user_data['require_password'] = check.get_active()
        self.auto_login_check.set_sensitive(not check.get_active())
        if check.get_active():
            self.auto_login_check.set_active(False)

    def on_auto_login_toggled(self, check):
        self.user_data['auto_login'] = check.get_active()

    def create_privacy_page(self):
        """Create privacy settings page"""
        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        box.add_css_class('oobe-page')
        box.set_valign(Gtk.Align.CENTER)
        box.set_halign(Gtk.Align.CENTER)
        box.set_vexpand(True)

        title = Gtk.Label(label="Privacy & Data")
        title.add_css_class('oobe-page-title')
        box.append(title)

        subtitle = Gtk.Label(
            label="Choose what data to share. You can change these later in Settings."
        )
        subtitle.add_css_class('oobe-page-subtitle')
        box.append(subtitle)

        # Privacy options
        privacy_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=20)
        privacy_box.set_halign(Gtk.Align.CENTER)
        privacy_box.set_size_request(500, -1)
        privacy_box.set_margin_top(16)
        box.append(privacy_box)

        # Telemetry
        telemetry_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
        telemetry_row = Adw.ActionRow(
            title="Send Anonymous Usage Statistics",
            subtitle="Help improve OrbitOS by sending anonymous system usage data"
        )
        telemetry_row.add_suffix(Gtk.Switch(active=False))
        telemetry_row.get_suffix_widget().connect('notify::active', self.on_telemetry_toggled)
        telemetry_box.append(telemetry_row)
        privacy_box.append(telemetry_box)

        # Location
        location_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
        location_row = Adw.ActionRow(
            title="Enable Location Services",
            subtitle="Allow apps to access your location for weather, maps, etc."
        )
        location_row.add_suffix(Gtk.Switch(active=False))
        location_row.get_suffix_widget().connect('notify::active', self.on_location_toggled)
        location_box.append(location_row)
        privacy_box.append(location_box)

        # Problem reporting
        problem_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
        problem_row = Adw.ActionRow(
            title="Automatic Problem Reporting",
            subtitle="Send crash reports to help fix bugs"
        )
        problem_row.add_suffix(Gtk.Switch(active=True))
        privacy_box.append(problem_box)

        # Link to privacy policy
        link_box = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
        link_box.set_halign(Gtk.Align.CENTER)
        link_box.set_margin_top(24)

        privacy_link = Gtk.LinkButton(
            uri="https://github.com/Tanjiro-77/OrbitOS/wiki/Privacy-Policy",
            label="Read our Privacy Policy"
        )
        link_box.append(privacy_link)
        privacy_box.append(link_box)

        return box

    def on_telemetry_toggled(self, switch, _):
        self.user_data['privacy_telemetry'] = switch.get_active()

    def on_location_toggled(self, switch, _):
        self.user_data['privacy_location'] = switch.get_active()

    def create_desktop_page(self):
        """Create desktop personalization page"""
        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        box.add_css_class('oobe-page')
        box.set_valign(Gtk.Align.CENTER)
        box.set_halign(Gtk.Align.CENTER)
        box.set_vexpand(True)

        title = Gtk.Label(label="Personalize Your Desktop")
        title.add_css_class('oobe-page-title')
        box.append(title)

        subtitle = Gtk.Label(
            label="Choose your preferred theme and wallpaper."
        )
        subtitle.add_css_class('oobe-page-subtitle')
        box.append(subtitle)

        content_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=24)
        content_box.set_halign(Gtk.Align.CENTER)
        content_box.set_size_request(600, -1)
        content_box.set_margin_top(16)
        content_box.set_vexpand(True)
        box.append(content_box)

        # Theme selection
        theme_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12)

        theme_title = Gtk.Label(label="Color Theme")
        theme_title.add_css_class('oobe-section-title')
        theme_title.set_halign(Gtk.Align.START)
        theme_box.append(theme_title)

        theme_radios = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=24)
        theme_radios.set_halign(Gtk.Align.CENTER)

        self.theme_buttons = {}
        for theme_id, theme_name in [('light', 'Light'), ('dark', 'Dark'), ('system', 'System Default')]:
            btn = Gtk.CheckButton(label=theme_name)
            btn.set_group(self.theme_buttons.get('light'))
            btn.theme_id = theme_id
            btn.connect('toggled', self.on_theme_changed)
            if theme_id == 'system':
                btn.set_active(True)
            theme_radios.append(btn)
            self.theme_buttons[theme_id] = btn

        theme_box.append(theme_radios)
        content_box.append(theme_box)

        # Wallpaper selection
        wallpaper_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12)

        wp_title = Gtk.Label(label="Wallpaper")
        wp_title.add_css_class('oobe-section-title')
        wp_title.set_halign(Gtk.Align.START)
        wallpaper_box.append(wp_title)

        # Wallpaper grid
        wp_scrolled = Gtk.ScrolledWindow()
        wp_scrolled.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC)
        wp_scrolled.set_size_request(-1, 200)
        wallpaper_box.append(wp_scrolled)

        self.wallpaper_flow = Gtk.FlowBox()
        self.wallpaper_flow.set_selection_mode(Gtk.SelectionMode.SINGLE)
        self.wallpaper_flow.set_max_children_per_line(4)
        self.wallpaper_flow.set_min_children_per_line(2)
        self.wallpaper_flow.set_column_spacing(16)
        self.wallpaper_flow.set_row_spacing(16)
        wp_scrolled.set_child(self.wallpaper_flow)

        # Add default wallpapers
        wallpapers = [
            ('orbitos-default', '/usr/share/backgrounds/orbitos-default.jpg', 'OrbitOS Default'),
            ('orbitos-light', '/usr/share/backgrounds/orbitos-light.jpg', 'Light'),
            ('orbitos-dark', '/usr/share/backgrounds/orbitos-dark.jpg', 'Dark'),
            ('orbitos-abstract', '/usr/share/backgrounds/orbitos-abstract.jpg', 'Abstract'),
        ]

        for wp_id, wp_path, wp_name in wallpapers:
            item = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
            item.add_css_class('oobe-wallpaper-item')
            item.wallpaper_id = wp_id

            # Try to load image
            img = Gtk.Image()
            img.add_css_class('oobe-wallpaper-image')
            try:
                pixbuf = GdkPixbuf.Pixbuf.new_from_file_at_scale(wp_path, 160, 90, True)
                img.set_from_pixbuf(pixbuf)
            except:
                # Placeholder
                img.set_from_icon_name('image-x-generic-symbolic')
                img.set_pixel_size(64)

            item.append(img)

            name_label = Gtk.Label(label=wp_name)
            name_label.add_css_class('caption')
            item.append(name_label)

            # Click handler
            gesture = Gtk.GestureClick()
            gesture.connect('pressed', self.on_wallpaper_selected, wp_id)
            item.add_controller(gesture)

            self.wallpaper_flow.append(item)

        content_box.append(wallpaper_box)

        return box

    def on_theme_changed(self, button):
        if button.get_active():
            self.user_data['theme'] = button.theme_id

    def on_wallpaper_selected(self, gesture, n_press, x, y, wp_id):
        self.user_data['wallpaper'] = wp_id
        # Update visual selection
        for child in self.wallpaper_flow:
            if hasattr(child, 'wallpaper_id'):
                if child.wallpaper_id == wp_id:
                    child.add_css_class('selected')
                else:
                    child.remove_css_class('selected')

    def create_ready_page(self):
        """Create final ready page"""
        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        box.add_css_class('oobe-page')
        box.set_valign(Gtk.Align.CENTER)
        box.set_halign(Gtk.Align.CENTER)
        box.set_vexpand(True)

        title = Gtk.Label(label="Getting OrbitOS Ready")
        title.add_css_class('oobe-page-title')
        box.append(title)

        subtitle = Gtk.Label(
            label="Applying your settings..."
        )
        subtitle.add_css_class('oobe-page-subtitle')
        box.append(subtitle)

        # Spinner
        spinner = Gtk.Spinner()
        spinner.set_size_request(48, 48)
        spinner.start()
        spinner.set_margin_top(24)
        spinner.set_margin_bottom(24)
        box.append(spinner)

        # Progress list
        self.ready_list = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12)
        self.ready_list.add_css_class('oobe-ready-list')
        self.ready_list.set_halign(Gtk.Align.CENTER)
        self.ready_list.set_size_request(400, -1)
        box.append(self.ready_list)

        return box

    def show_page(self, index):
        """Show a specific page"""
        if index < 0 or index >= len(self.pages):
            return

        self.current_page = index
        page_name = f'page{index}'
        self.progress_stack.set_visible_child_name(page_name)

        # Update navigation
        self.back_button.set_sensitive(index > 0)
        self.page_indicator.set_text(f"Step {index + 1} of {len(self.pages)}")

        if index == len(self.pages) - 1:
            self.next_button.set_label("Finish Setup")
        else:
            self.next_button.set_label("Continue")

        # Validate current page before allowing next
        self.validate_current_page()

    def validate_current_page(self):
        """Validate current page input"""
        can_continue = True
        error_msg = ""

        if self.current_page == 1:  # Language
            can_continue = bool(self.user_data.get('language'))
        elif self.current_page == 2:  # Keyboard
            can_continue = bool(self.user_data.get('keyboard'))
        elif self.current_page == 4:  # User account
            if not self.user_data.get('username'):
                can_continue = False
                error_msg = "Please enter a username"
            elif not self.user_data.get('password') and self.user_data.get('require_password'):
                can_continue = False
                error_msg = "Please enter a password"
            elif self.user_data.get('password') != self.user_data.get('password_confirm'):
                can_continue = False
                error_msg = "Passwords do not match"
            elif len(self.user_data.get('password', '')) < 6 and self.user_data.get('require_password'):
                can_continue = False
                error_msg = "Password must be at least 6 characters"

        self.next_button.set_sensitive(can_continue)

        if hasattr(self, 'user_error_label'):
            self.user_error_label.set_text(error_msg)
            self.user_error_label.set_visible(not can_continue and self.current_page == 4)

    def on_back_clicked(self, button):
        self.show_page(self.current_page - 1)

    def on_next_clicked(self, button):
        # Save current page data
        if self.current_page == 4:  # User account
            self.user_data['fullname'] = self.fullname_entry.get_text()
            self.user_data['username'] = self.username_entry.get_text()
            self.user_data['password'] = self.password_entry.get_text()
            self.user_data['password_confirm'] = self.confirm_entry.get_text()

        if self.current_page == len(self.pages) - 1:
            self.finish_setup()
        else:
            self.show_page(self.current_page + 1)

    def finish_setup(self):
        """Apply all settings and finish"""
        self.next_button.set_sensitive(False)
        self.back_button.set_sensitive(False)
        self.next_button.set_label("Applying...")

        # Run setup tasks
        tasks = [
            ("Setting language...", self.apply_language),
            ("Setting keyboard...", self.apply_keyboard),
            ("Creating user account...", self.apply_user),
            ("Applying theme...", self.apply_theme),
            ("Setting wallpaper...", self.apply_wallpaper),
            ("Applying privacy settings...", self.apply_privacy),
            ("Configuring auto-login...", self.apply_autologin),
        ]

        def run_task(index):
            if index >= len(tasks):
                self.on_setup_complete()
                return

            label, func = tasks[index]
            # Update UI
            item = Gtk.Label(label=f"✓ {label}")
            item.add_css_class('oobe-ready-item')
            self.ready_list.append(item)

            # Run in background
            def do_task():
                try:
                    func()
                    GLib.idle_add(run_task, index + 1)
                except Exception as e:
                    print(f"Task {label} failed: {e}")
                    GLib.idle_add(run_task, index + 1)

            import threading
            threading.Thread(target=do_task, daemon=True).start()

        run_task(0)

    def apply_language(self):
        """Apply language setting"""
        lang = self.user_data['language']
        subprocess.run(['localectl', 'set-locale', f'LANG={lang}.UTF-8'], check=False)
        # Update /etc/default/locale
        with open('/etc/default/locale', 'w') as f:
            f.write(f'LANG={lang}.UTF-8\n')

    def apply_keyboard(self):
        """Apply keyboard setting"""
        kb = self.user_data['keyboard']
        subprocess.run(['localectl', 'set-keymap', kb], check=False)

    def apply_user(self):
        """Create user account"""
        username = self.user_data['username']
        fullname = self.user_data['fullname']
        password = self.user_data['password']
        require_pass = self.user_data['require_password']

        # Create user
        subprocess.run(['useradd', '-m', '-s', '/bin/bash', '-G', 'sudo,adm', '-c', fullname, username], check=False)

        if password and require_pass:
            subprocess.run(['chpasswd'], input=f'{username}:{password}', text=True, check=False)
        elif not require_pass:
            # No password - set empty password (will need sudo NOPASSWD)
            subprocess.run(['passwd', '-d', username], check=False)
            # Add to sudoers with NOPASSWD
            with open(f'/etc/sudoers.d/{username}', 'w') as f:
                f.write(f'{username} ALL=(ALL) NOPASSWD:ALL\n')

    def apply_theme(self):
        """Apply theme setting"""
        theme = self.user_data['theme']
        # Set for gsettings
        if theme == 'dark':
            subprocess.run(['gsettings', 'set', 'org.gnome.desktop.interface', 'color-scheme', "'prefer-dark'"], check=False)
        elif theme == 'light':
            subprocess.run(['gsettings', 'set', 'org.gnome.desktop.interface', 'color-scheme', "'prefer-light'"], check=False)
        else:
            subprocess.run(['gsettings', 'set', 'org.gnome.desktop.interface', 'color-scheme', "'default'"], check=False)

    def apply_wallpaper(self):
        """Apply wallpaper"""
        wp = self.user_data['wallpaper']
        wallpapers = {
            'orbitos-default': '/usr/share/backgrounds/orbitos-default.jpg',
            'orbitos-light': '/usr/share/backgrounds/orbitos-light.jpg',
            'orbitos-dark': '/usr/share/backgrounds/orbitos-dark.jpg',
            'orbitos-abstract': '/usr/share/backgrounds/orbitos-abstract.jpg',
        }
        path = wallpapers.get(wp, wallpapers['orbitos-default'])
        subprocess.run(['gsettings', 'set', 'org.gnome.desktop.background', 'picture-uri', f"file://{path}"], check=False)
        subprocess.run(['gsettings', 'set', 'org.gnome.desktop.background', 'picture-uri-dark', f"file://{path}"], check=False)

    def apply_privacy(self):
        """Apply privacy settings"""
        if self.user_data['privacy_telemetry']:
            subprocess.run(['gsettings', 'set', 'org.gnome.desktop.privacy', 'send-software-usage-stats', 'true'], check=False)
        else:
            subprocess.run(['gsettings', 'set', 'org.gnome.desktop.privacy', 'send-software-usage-stats', 'false'], check=False)

        if self.user_data['privacy_location']:
            subprocess.run(['gsettings', 'set', 'org.gnome.system.location', 'enabled', 'true'], check=False)
        else:
            subprocess.run(['gsettings', 'set', 'org.gnome.system.location', 'enabled', 'false'], check=False)

    def apply_autologin(self):
        """Configure auto-login"""
        if self.user_data['auto_login']:
            username = self.user_data['username']
            # Configure GDM auto-login
            with open('/etc/gdm3/custom.conf', 'w') as f:
                f.write(f"""[daemon]
AutomaticLoginEnable=True
AutomaticLogin={username}

[security]

[xdmcp]

[chooser]

[debug]
""")

    def on_setup_complete(self):
        """Setup complete - mark done and close"""
        self.mark_oobe_completed()

        # Show completion
        self.next_button.set_label("Start Using OrbitOS")
        self.next_button.set_sensitive(True)
        self.next_button.disconnect_by_func(self.on_next_clicked)
        self.next_button.connect('clicked', lambda _: self.quit())

        # Update page content
        for child in self.pages[-1].get_children():
            if isinstance(child, Gtk.Label) and 'Getting OrbitOS Ready' in child.get_text():
                child.set_text("Setup Complete!")
            elif isinstance(child, Gtk.Label) and 'Applying your settings' in child.get_text():
                child.set_text("Your OrbitOS system is ready to use.")

        # Stop spinner
        for child in self.pages[-1].get_children():
            if isinstance(child, Gtk.Spinner):
                child.stop()

        # Add final item
        item = Gtk.Label(label="✓ All done! Welcome to OrbitOS")
        item.add_css_class('oobe-ready-item')
        item.add_css_class('success')
        self.ready_list.append(item)


def main():
    app = OOBEApplication()
    return app.run(sys.argv)


if __name__ == '__main__':
    import sys
    main()
PYEOF

chmod +x /usr/lib/orbitos-oobe/oobe.py
judge "Create OOBE application"

# Create systemd user service for first-boot autostart
mkdir -p /etc/systemd/user

cat << 'SVC_EOF' > /etc/systemd/user/orbitos-oobe.service
[Unit]
Description=OrbitOS First-Boot OOBE
After=graphical-session.target
ConditionPathExists=!/etc/orbitos-oobe-done
ConditionPathExists=!%h/.config/orbitos-oobe-done

[Service]
Type=simple
ExecStart=/usr/lib/orbitos-oobe/launch_oobe.sh
Environment=DISPLAY=:0
Restart=no

[Install]
WantedBy=graphical-session.target
SVC_EOF

judge "Create OOBE systemd service"

# Enable the service globally
systemctl --global enable orbitos-oobe.service 2>/dev/null || true

# Also create a desktop file for manual launch
mkdir -p /usr/share/applications
cat << 'DESKTOP_EOF' > /usr/share/applications/orbitos-oobe.desktop
[Desktop Entry]
Name=OrbitOS Setup
GenericName=First Boot Setup
Comment=Run the OrbitOS first-boot setup wizard
Exec=/usr/lib/orbitos-oobe/launch_oobe.sh
Icon=system-software-install
Terminal=false
Type=Application
Categories=System;Settings;
NoDisplay=true
X-GNOME-Autostart-Phase=Applications
DESKTOP_EOF

judge "Create OOBE desktop entry"

# Create autostart directory for first boot only
mkdir -p /etc/xdg/autostart
cat << 'AUTO_EOF' > /etc/xdg/autostart/orbitos-oobe-autostart.desktop
[Desktop Entry]
Type=Application
Name=OrbitOS First Boot Setup
Exec=/usr/lib/orbitos-oobe/launch_oobe.sh
Hidden=false
NoDisplay=true
X-GNOME-Autostart-Phase=Applications
OnlyShowIn=GNOME;Unity;
AutostartCondition=GSettings org.gnome.desktop.interface oobe-completed false
AUTO_EOF

judge "Create OOBE autostart entry"

# Create the marker file check script
cat << 'CHECK_EOF' > /usr/lib/orbitos-oobe/check-oobe.sh
#!/bin/bash
# Check if OOBE should run
if [ -f /etc/orbitos-oobe-done ]; then
    exit 1
fi
# Check user marker file if HOME is set and contains a config dir
if [ -n "${HOME:-}" ] && [ -f "$HOME/.config/orbitos-oobe-done" ]; then
    exit 1
fi
exit 0
CHECK_EOF

chmod +x /usr/lib/orbitos-oobe/check-oobe.sh
judge "Create OOBE check script"

# Detect Live USB environment at runtime (for OOBE launcher)
# Check if we're running in a Live session by examining /proc/cmdline
cat << 'LAUNCHER_EOF' > /usr/lib/orbitos-oobe/launch_oobe.sh
#!/bin/bash
# OOBE Runtime Launcher with Live USB detection
# This script is called by the systemd service/desktop entry

# Detect Live USB environment
# Check for casper boot parameter (Ubiquity/Ubuntu Live sessions)
if grep -q "boot=casper" /proc/cmdline 2>/dev/null || \
   [ -d /run/live/medium ] || \
   [ -d /rofs ] || \
   [ -d /cdrom/casper ]; then
    echo "[OrbitOS OOBE] Live USB environment detected - skipping OOBE"
    exit 0
fi

# Not a Live session - run the OOBE
exec /usr/lib/orbitos-oobe/oobe.py "$@"
LAUNCHER_EOF
chmod +x /usr/lib/orbitos-oobe/launch_oobe.sh
judge "Create OOBE runtime launcher with Live USB guard"

# Create marker files to prevent OOBE from running in Live session during install
print_ok "Checking for Live USB environment during install..."
if grep -q "boot=casper" /proc/cmdline 2>/dev/null || \
   [ -d /run/live/medium ] || \
   [ -d /rofs ] || \
   [ -d /cdrom/casper ]; then
    print_ok "Live USB environment detected - skipping OOBE"
    # Create marker files to prevent OOBE from running in Live session
    touch /etc/orbitos-oobe-done
    # Also create marker in user home if HOME is set
    if [ -n "${HOME:-}" ] && [ -d "$HOME" ]; then
        mkdir -p "$HOME/.config"
        touch "$HOME/.config/orbitos-oobe-done"
    fi
    print_ok "OOBE marker files created for Live USB session"
    judge "Live USB detection (skip OOBE)"
fi

print_ok "OrbitOS First-Boot OOBE installed successfully!"