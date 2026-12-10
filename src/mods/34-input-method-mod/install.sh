set -e                  # exit on error
set -o pipefail         # exit on pipeline error
set -u                  # treat unset variable as error

# Based on variable: INPUT_METHOD_INSTALL and CONFIG_IBUS_RIME
# If $INPUT_METHOD_INSTALL is not empty, install the packages
if [ -n "$INPUT_METHOD_INSTALL" ]; then
    print_ok "Installing input method packages: $INPUT_METHOD_INSTALL"
    apt install $INTERACTIVE --no-install-recommends \
        $INPUT_METHOD_INSTALL
    judge "Install input method packages"
else
    print_ok "No input method packages to install"
fi

# If config ibus rime:
if [ "$CONFIG_IBUS_RIME" == "true" ]; then
    print_ok "Installing im-config..."
    apt install $INTERACTIVE \
        im-config \
        librime-plugin-lua \
        --no-install-recommends
    judge "Install im-config"

    print_ok "Setting up ibus..."
    im-config -n ibus
    judge "Set up ibus"

    print_ok "Installing Rime schema..."
    # Try upstream AnduinRime first, then OrbitOS mirror
    rime_sources=(
        "https://gitlab.aiursoft.com/anduin/anduinos-rime/-/archive/master/anduinos-rime-master.zip"
        "https://github.com/Tanjiro-77/OrbitOS/raw/main/rime/orbitos-rime-master.zip"
    )
    rime_installed=false

    for zip_url in "${rime_sources[@]}"; do
        if wget -q --spider "$zip_url" 2>/dev/null; then
            print_ok "Downloading Rime schema from: $zip_url"
            wget -q "$zip_url" -O orbitos-rime.zip && unzip -q -O UTF-8 orbitos-rime.zip && rm orbitos-rime.zip
            mkdir -p /etc/skel/.config/ibus/rime
            if [ -d "./orbitos-rime-master/assets/" ]; then
                rsync -Aavx --update --delete ./orbitos-rime-master/assets/ /etc/skel/.config/ibus/rime/
            fi
            rm -rf ./orbitos-rime-master/
            rime_installed=true
            judge "Install Rime schema"
            break
        fi
    done

    if [ "$rime_installed" = false ]; then
        print_ok "Rime schema not available - installing ibus-rime only"
        # Create empty rime directory for skeleton
        mkdir -p /etc/skel/.config/ibus/rime
    fi
else
    print_ok "No ibus-rime to install"
fi

print_ok "Patching language-selector to install input method packages"
# Remove all lines in /usr/share/language-selector/data/pkg_depends that starts with 'im:'
sed -i '/^im:/d' /usr/share/language-selector/data/pkg_depends
# Add the the lines to /usr/share/language-selector/data/pkg_depends based on ./pkg_depends_patch
cat ./pkg_depends_patch >> /usr/share/language-selector/data/pkg_depends
judge "Patch language-selector to install input method packages"