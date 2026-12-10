set -e                  # exit on error
set -o pipefail         # exit on pipeline error
set -u                  # treat unset variable as error

print_ok "Install Gnome Extension Orbitos Switcher"
cp ./switcher@orbitos /usr/share/gnome-shell/extensions/switcher@orbitos -rf
judge "Install Gnome Extension Orbitos Switcher"