#!/bin/bash
# Logo Generation Script for OrbitOS
# Generates all required logo sizes for GRUB, Plymouth, and desktop branding

set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
SOURCE_LOGO="$SCRIPT_DIR/OrbitOS_logo.png"
OUTPUT_DIR="$SCRIPT_DIR/generated"

mkdir -p "$OUTPUT_DIR"

# Check if Python PIL/Pillow is available, or ImageMagick convert
HAS_PYTHON_PIL=false
if python3 -c "import PIL" 2>/dev/null; then
    HAS_PYTHON_PIL=true
fi

if ! command -v convert &> /dev/null && [ "$HAS_PYTHON_PIL" = "false" ]; then
    echo "Error: Neither ImageMagick 'convert' nor Python PIL is available."
    exit 1
fi

echo "Generating OrbitOS logos from source..."

if [ "$HAS_PYTHON_PIL" = "true" ]; then
    python3 -c "
from PIL import Image
import os

src = os.path.join(os.getcwd(), 'OrbitOS_logo.png')
out = os.path.join(os.getcwd(), 'generated')
os.makedirs(out, exist_ok=True)
print('Opening source logo:', src)
img = Image.open(src).convert('RGBA')

sizes = {
    'orbitos_logo_128.png': (128, 128),
    'orbitos_logo_256.png': (256, 256),
    'orbitos_logo_512.png': (512, 512),
    'orbitos_logo_64.png': (64, 64),
    'orbitos_logo_32.png': (32, 32),
    'orbitos_logo_48.png': (48, 48),
    'orbitos_logo_taskbar.png': (32, 32),
    'orbitos_login_logo.png': (256, 256),
    'orbitos_about_logo.png': (192, 192),
    'orbitos_installer_logo.png': (400, 400),
    'orbitos_text.png': (200, 60),
    'orbitos_text_white.png': (200, 60),
    'orbitos_text_smaller.png': (120, 40),
    'orbitos-logo-text.png': (300, 100),
    'orbitos-logo-text-dark.png': (300, 100),
}

for name, sz in sizes.items():
    resized = img.resize(sz, Image.Resampling.LANCZOS)
    resized.save(os.path.join(out, name))

# Save ICO
ico_sizes = [(16,16), (32,32), (48,48), (64,64), (128,128), (256,256)]
ico_imgs = [img.resize(s, Image.Resampling.LANCZOS) for s in ico_sizes]
ico_imgs[0].save(os.path.join(out, 'orbitos_logo.ico'), format='ICO', sizes=ico_sizes)
print('Python PIL logo generation completed successfully.')
"
else
    # Plymouth boot splash logos
    convert "$SOURCE_LOGO" -resize 128x128 "$OUTPUT_DIR/orbitos_logo_128.png"
    convert "$SOURCE_LOGO" -resize 256x256 "$OUTPUT_DIR/orbitos_logo_256.png"
    convert "$SOURCE_LOGO" -resize 512x512 "$OUTPUT_DIR/orbitos_logo_512.png"

    # GRUB logo sizes
    convert "$SOURCE_LOGO" -resize 64x64 "$OUTPUT_DIR/orbitos_logo_64.png"
    convert "$SOURCE_LOGO" -resize 32x32 "$OUTPUT_DIR/orbitos_logo_32.png"

    # Desktop/taskbar logo
    convert "$SOURCE_LOGO" -resize 48x48 "$OUTPUT_DIR/orbitos_logo_48.png"
    convert "$SOURCE_LOGO" -resize 32x32 "$OUTPUT_DIR/orbitos_logo_taskbar.png"

    # Login/lock screen logo
    convert "$SOURCE_LOGO" -resize 256x256 "$OUTPUT_DIR/orbitos_login_logo.png"

    # About dialog logo
    convert "$SOURCE_LOGO" -resize 192x192 "$OUTPUT_DIR/orbitos_about_logo.png"

    # Installer splash logo
    convert "$SOURCE_LOGO" -resize 400x400 "$OUTPUT_DIR/orbitos_installer_logo.png"

    # Text logo variants
    convert "$SOURCE_LOGO" -resize 200x60 "$OUTPUT_DIR/orbitos_text.png"
    convert "$SOURCE_LOGO" -resize 200x60 "$OUTPUT_DIR/orbitos_text_white.png"
    convert "$SOURCE_LOGO" -resize 120x40 "$OUTPUT_DIR/orbitos_text_smaller.png"
fi

# Copy generated logos directly into mods so no manual steps are needed!
if [ -d "$SCRIPT_DIR/../src/mods/19-plymouth-patch" ]; then
    cp "$OUTPUT_DIR/orbitos_logo_128.png" "$SCRIPT_DIR/../src/mods/19-plymouth-patch/"
    cp "$OUTPUT_DIR/orbitos_text.png" "$SCRIPT_DIR/../src/mods/19-plymouth-patch/"
    cp "$OUTPUT_DIR/orbitos_text_white.png" "$SCRIPT_DIR/../src/mods/19-plymouth-patch/"
    echo "Copied logos to 19-plymouth-patch"
fi

if [ -d "$SCRIPT_DIR/../src/mods/35-dconf-patch" ]; then
    cp "$OUTPUT_DIR/orbitos_text_smaller.png" "$SCRIPT_DIR/../src/mods/35-dconf-patch/"
    echo "Copied logos to 35-dconf-patch"
fi

if [ -d "$SCRIPT_DIR/../src/mods/36-ubuntu-logo-text" ]; then
    cp "$OUTPUT_DIR/orbitos-logo-text.png" "$SCRIPT_DIR/../src/mods/36-ubuntu-logo-text/"
    cp "$OUTPUT_DIR/orbitos-logo-text-dark.png" "$SCRIPT_DIR/../src/mods/36-ubuntu-logo-text/"
    echo "Copied logos to 36-ubuntu-logo-text"
fi

echo "Generated logos:"
ls -la "$OUTPUT_DIR/"

echo ""
echo "Logo generation and wiring complete!"