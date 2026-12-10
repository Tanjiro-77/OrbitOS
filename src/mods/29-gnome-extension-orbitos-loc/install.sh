set -e                  # exit on error
set -o pipefail         # exit on pipeline error
set -u                  # treat unset variable as error

print_ok "Install Gnome Extension Orbitos Location Switcher"
cp ./loc@orbitos.com /usr/share/gnome-shell/extensions/loc@orbitos.com -rf
judge "Install Gnome Extension Orbitos Location Switcher"