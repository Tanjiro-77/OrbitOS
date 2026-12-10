set -e                  # exit on error
set -o pipefail         # exit on pipeline error
set -u                  # treat unset variable as error

print_ok "Adding new command to this OS: do_orbitos_upgrade..."
cp ./do-orbitos-autorepair.sh /usr/local/bin/do-orbitos-autorepair
chmod +x /usr/local/bin/do-orbitos-autorepair
judge "Add new command do-orbitos-autorepair"
