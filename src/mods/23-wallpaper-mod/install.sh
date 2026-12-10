#!/bin/bash
# Wallpaper installation for OrbitOS
# Generates and installs OrbitOS-branded wallpapers

set -e
set -o pipefail
set -u

print_ok "Installing OrbitOS wallpapers..."

# Clean existing
rm -rf /usr/share/gnome-background-properties/*
rm -rf /usr/share/backgrounds/*

# Check if Python PIL is available for generating wallpapers
HAS_PYTHON_PIL=false
if python3 -c "import PIL" 2>/dev/null; then
    HAS_PYTHON_PIL=true
fi

WALLPAPER_DIR="/usr/share/backgrounds"
mkdir -p "$WALLPAPER_DIR"

if [ "$HAS_PYTHON_PIL" = "true" ]; then
    python3 -c "
from PIL import Image, ImageDraw, ImageFont
import os

out_dir = '/usr/share/backgrounds'
os.makedirs(out_dir, exist_ok=True)

# Color palette for OrbitOS
ORBITOS_BLUE = (0, 102, 204)
ORBITOS_BLUE_LIGHT = (0, 128, 255)
ORBITOS_BLUE_DARK = (0, 82, 163)
ORBITOS_ACCENT = (0, 200, 83)
WHITE = (255, 255, 255)
DARK_BG = (26, 29, 33)
LIGHT_BG = (248, 249, 250)

def create_gradient(width, height, color1, color2, direction='vertical'):
    img = Image.new('RGB', (width, height), color1)
    draw = ImageDraw.Draw(img)
    if direction == 'vertical':
        for y in range(height):
            ratio = y / height
            r = int(color1[0] * (1 - ratio) + color2[0] * ratio)
            g = int(color1[1] * (1 - ratio) + color2[1] * ratio)
            b = int(color1[2] * (1 - ratio) + color2[2] * ratio)
            draw.line([(0, y), (width, y)], fill=(r, g, b))
    elif direction == 'horizontal':
        for x in range(width):
            ratio = x / width
            r = int(color1[0] * (1 - ratio) + color2[0] * ratio)
            g = int(color1[1] * (1 - ratio) + color2[1] * ratio)
            b = int(color1[2] * (1 - ratio) + color2[2] * ratio)
            draw.line([(x, 0), (x, height)], fill=(r, g, b))
    elif direction == 'diagonal':
        for y in range(height):
            for x in range(width):
                ratio = (x + y) / (width + height)
                r = int(color1[0] * (1 - ratio) + color2[0] * ratio)
                g = int(color1[1] * (1 - ratio) + color2[1] * ratio)
                b = int(color1[2] * (1 - ratio) + color2[2] * ratio)
                draw.point((x, y), fill=(r, g, b))
    return img

def add_orbitos_logo(img, text='OrbitOS'):
    draw = ImageDraw.Draw(img)
    width, height = img.size
    # Try to use a nice font
    try:
        font_large = ImageFont.truetype('/usr/share/fonts/truetype/ubuntu/Ubuntu-B.ttf', 72)
        font_small = ImageFont.truetype('/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf', 28)
    except:
        font_large = ImageFont.load_default()
        font_small = ImageFont.load_default()

    # Draw logo text
    text_bbox = draw.textbbox((0, 0), text, font=font_large)
    text_width = text_bbox[2] - text_bbox[0]
    text_height = text_bbox[3] - text_bbox[1]

    x = (width - text_width) // 2
    y = (height - text_height) // 2 - 40

    # Shadow
    draw.text((x + 3, y + 3), text, font=font_large, fill=(0, 0, 0, 128))
    # Main text
    draw.text((x, y), text, font=font_large, fill=WHITE)

    # Subtitle
    subtitle = 'A Modern Linux Experience'
    sub_bbox = draw.textbbox((0, 0), subtitle, font=font_small)
    sub_width = sub_bbox[2] - sub_bbox[0]
    sx = (width - sub_width) // 2
    sy = y + text_height + 20
    draw.text((sx + 2, sy + 2), subtitle, font=font_small, fill=(0, 0, 0, 128))
    draw.text((sx, sy), subtitle, font=font_small, fill=ORBITOS_ACCENT)

    return img

def add_geometric_pattern(img, color, opacity=30):
    draw = ImageDraw.Draw(img, 'RGBA')
    width, height = img.size
    # Add subtle geometric shapes
    for i in range(0, width + height, 80):
        draw.line([(i, 0), (0, i)], fill=(*color, opacity), width=1)
        draw.line([(width - i, 0), (width, i)], fill=(*color, opacity), width=1)
    return img

# 1. OrbitOS Default (Dark theme - main wallpaper)
img = create_gradient(3840, 2160, ORBITOS_BLUE_DARK, DARK_BG, 'diagonal')
img = add_orbitos_logo(img)
img = add_geometric_pattern(img, ORBITOS_BLUE_LIGHT, 20)
img.save(os.path.join(out_dir, 'orbitos-default.jpg'), quality=95)
print('Created orbitos-default.jpg')

# 2. OrbitOS Light (Light theme)
img = create_gradient(3840, 2160, LIGHT_BG, (230, 240, 250), 'vertical')
img = add_orbitos_logo(img)
# Dark text for light bg
draw = ImageDraw.Draw(img)
width, height = img.size
try:
    font_large = ImageFont.truetype('/usr/share/fonts/truetype/ubuntu/Ubuntu-B.ttf', 72)
    font_small = ImageFont.truetype('/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf', 28)
except:
    font_large = ImageFont.load_default()
    font_small = ImageFont.load_default()
text = 'OrbitOS'
text_bbox = draw.textbbox((0, 0), text, font=font_large)
text_width = text_bbox[2] - text_bbox[0]
text_height = text_bbox[3] - text_bbox[1]
x = (width - text_width) // 2
y = (height - text_height) // 2 - 40
draw.text((x + 2, y + 2), text, font=font_large, fill=(255, 255, 255, 180))
draw.text((x, y), text, font=font_large, fill=ORBITOS_BLUE)
subtitle = 'A Modern Linux Experience'
sub_bbox = draw.textbbox((0, 0), subtitle, font=font_small)
sub_width = sub_bbox[2] - sub_bbox[0]
sx = (width - sub_width) // 2
sy = y + text_height + 20
draw.text((sx + 1, sy + 1), subtitle, font=font_small, fill=(255, 255, 255, 180))
draw.text((sx, sy), subtitle, font=font_small, fill=ORBITOS_ACCENT)
img = add_geometric_pattern(img, ORBITOS_BLUE, 15)
img.save(os.path.join(out_dir, 'orbitos-light.jpg'), quality=95)
print('Created orbitos-light.jpg')

# 3. OrbitOS Dark (Dark theme variant)
img = create_gradient(3840, 2160, DARK_BG, ORBITOS_BLUE_DARK, 'vertical')
img = add_orbitos_logo(img)
img = add_geometric_pattern(img, ORBITOS_ACCENT, 25)
img.save(os.path.join(out_dir, 'orbitos-dark.jpg'), quality=95)
print('Created orbitos-dark.jpg')

# 4. OrbitOS Abstract (Artistic)
img = create_gradient(3840, 2160, ORBITOS_BLUE, ORBITOS_ACCENT, 'diagonal')
# Add more artistic elements
draw = ImageDraw.Draw(img, 'RGBA')
width, height = img.size
# Circles
for i in range(5):
    r = 200 + i * 150
    x = width // 2
    y = height // 2
    draw.ellipse([x - r, y - r, x + r, y + r], outline=(*WHITE, 30 - i * 5), width=3)
# Lines
for i in range(0, width, 120):
    draw.line([(i, 0), (i + height, height)], fill=(*WHITE, 15), width=1)
img.save(os.path.join(out_dir, 'orbitos-abstract.jpg'), quality=95)
print('Created orbitos-abstract.jpg')

print('All OrbitOS wallpapers generated successfully!')
"
    judge "Generate OrbitOS wallpapers with Python PIL"
else
    print_warn "Python PIL not available, using fallback wallpapers"
    # Copy existing fluent wallpapers as fallbacks
    if [ -f ./Fluent-building-night.png ]; then
        cp ./Fluent-building-night.png "$WALLPAPER_DIR/orbitos-default.jpg"
        cp ./Fluent-building-light.png "$WALLPAPER_DIR/orbitos-light.jpg"
        cp ./Fluent-building-night.png "$WALLPAPER_DIR/orbitos-dark.jpg"
        cp ./Fluent-building-light.png "$WALLPAPER_DIR/orbitos-abstract.jpg"
    fi
fi

# Create gnome-background-properties XML files
cat << EOF > /usr/share/gnome-background-properties/orbitos.dark.xml
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE wallpapers SYSTEM "gnome-wp-list.dtd">
<wallpapers>
<wallpaper deleted="false">
<name>OrbitOS Default</name>
<filename>/usr/share/backgrounds/orbitos-default.jpg</filename>
<options>zoom</options>
<shade_type>solid</shade>
<pcolor>#1a1d21</pcolor>
<scolor>#1a1d21</scolor>
</wallpaper>
</wallpapers>
EOF

cat << EOF > /usr/share/gnome-background-properties/orbitos.light.xml
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE wallpapers SYSTEM "gnome-wp-list.dtd">
<wallpapers>
<wallpaper deleted="false">
<name>OrbitOS Light</name>
<filename>/usr/share/backgrounds/orbitos-light.jpg</filename>
<options>zoom</options>
<shade_type>solid</shade>
<pcolor>#f8f9fa</pcolor>
<scolor>#f8f9fa</scolor>
</wallpaper>
</wallpapers>
EOF

cat << EOF > /usr/share/gnome-background-properties/orbitos.extra.xml
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE wallpapers SYSTEM "gnome-wp-list.dtd">
<wallpapers>
<wallpaper deleted="false">
<name>OrbitOS Dark</name>
<filename>/usr/share/backgrounds/orbitos-dark.jpg</filename>
<options>zoom</options>
<shade_type>solid</shade>
<pcolor>#1a1d21</pcolor>
<scolor>#1a1d21</scolor>
</wallpaper>
<wallpaper deleted="false">
<name>OrbitOS Abstract</name>
<filename>/usr/share/backgrounds/orbitos-abstract.jpg</filename>
<options>zoom</options>
<shade_type>solid</shade>
<pcolor>#0066cc</pcolor>
<scolor>#0066cc</scolor>
</wallpaper>
</wallpapers>
EOF

judge "Create gnome-background-properties XML files"

# Set default wallpaper via dconf
print_ok "Setting default wallpaper..."
mkdir -p /etc/dconf/db/local.d
cat << EOF > /etc/dconf/db/local.d/00-wallpaper
[org/gnome/desktop/background]
picture-uri='file:///usr/share/backgrounds/orbitos-default.jpg'
picture-uri-dark='file:///usr/share/backgrounds/orbitos-dark.jpg'
picture-options='zoom'
primary-color='#1a1d21'
secondary-color='#1a1d21'
EOF

dconf update
judge "Set default wallpaper via dconf"

print_ok "OrbitOS wallpapers installed successfully!"