set -e                  # exit on error
set -o pipefail         # wait for pipeline errors to finish before exiting
set -u                  # treat unset variables as errors

print_ok "Patch plymouth"

# Copy generated logos (these should be placed in the theme directory)
# The logos will be generated from the source OrbitOS_logo.png
if [ -f ./generated/orbitos_logo_128.png ]; then
    cp ./generated/orbitos_logo_128.png /usr/share/plymouth/themes/spinner/bgrt-fallback.png
    cp ./generated/orbitos_text_white.png /usr/share/plymouth/ubuntu-logo.png 2>/dev/null || \
    cp ./generated/orbitos_logo_128.png /usr/share/plymouth/themes/spinner/watermark.png
else
    # Fallback to direct logo if generated version doesn't exist
    cp ./logo/orbitos_text.png /usr/share/plymouth/ubuntu-logo.png 2>/dev/null || \
    cp ./logo/orbitos_logo_128.png /usr/share/plymouth/themes/spinner/bgrt-fallback.png
fi

#update-initramfs -u # We don't have to update initramfs here, because we did it in the end of this script
judge "Patch plymouth and update initramfs"

# hold theme spinner to be upgraded
print_ok "Marking plymouth-theme-spinner as held..."
apt-mark hold plymouth-theme-spinner
judge "Mark plymouth-theme-spinner as held"

print_ok "Marking plymouth-theme-spinner as not upgradeable..."
cat << EOF > /etc/apt/preferences.d/no-upgrade-plymouth-theme-spinner
Package: plymouth-theme-spinner
Pin: release o=Ubuntu
Pin-Priority: -1
EOF
judge "Create PIN file for plymouth-theme-spinner"