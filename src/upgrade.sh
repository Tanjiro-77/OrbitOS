#!/bin/bash
set -e
set -o pipefail
set -u
export DEBIAN_FRONTEND=noninteractive

CURRENT_VERSION=$(grep DISTRIB_RELEASE /etc/lsb-release | cut -d "=" -f 2)

# Ensure the current OS is OrbitOS
if ! grep -q "DISTRIB_ID=OrbitOS" /etc/lsb-release; then
    echo "Error: This script can only be run on OrbitOS."
    exit 1
fi

echo "Current version: ${CURRENT_VERSION}"

# Already on 2.0.0, nothing to do
if [ "$CURRENT_VERSION" = "2.0.0" ]; then
    echo "Already on 2.0.0. Nothing to do."
    exit 0
fi

# Any 1.4.x: download and run the 2.0 upgrade script
echo "Upgrading from ${CURRENT_VERSION} to 2.0.0..."

UPGRADE_SCRIPT="/var/tmp/upgrade_14_to_20.sh"
wget -O "$UPGRADE_SCRIPT" "https://raw.githubusercontent.com/Tanjiro-77/OrbitOS/main/upgrade_14_to_20.sh"
chmod +x "$UPGRADE_SCRIPT"
ORBITOS_AUTO_UPGRADE=Y bash "$UPGRADE_SCRIPT"
rm -f "$UPGRADE_SCRIPT"

