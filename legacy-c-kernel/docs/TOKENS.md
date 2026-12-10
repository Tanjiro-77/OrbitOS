# OrbitOS Design Tokens

## Color Palette (32-bit ARGB - Alpha Premultiplied)

```c
// Base colors (0xAARRGGBB format for premultiplied alpha)
#define COLOR_OBSIDIAN_BG           0xFF070B0E  // Base background
#define COLOR_DEEP_EMERALD_GLOW     0xFF0B1F1A  // Radial glow center
#define COLOR_GLASS_SURFACE         0xD60D141A  // 84% opacity (0xD6 = 214/255)
#define COLOR_WINDOW_SURFACE        0xE6101820  // 90% opacity (0xE6 = 230/255)
#define COLOR_ELEVATED_SURFACE      0xF016222C  // 94% opacity (0xF0 = 240/255)
#define COLOR_BORDER                0xFF233442  // 1px borders
#define COLOR_ACCENT_EMERALD        0xFF10B981  // Primary accent
#define COLOR_ACCENT_HOVER          0xFF34D399  // Hover state
#define COLOR_ACCENT_PRESSED        0xFF059669  // Pressed state
#define COLOR_TEXT_PRIMARY          0xFFF4F7FB  // Primary text
#define COLOR_TEXT_SECONDARY        0xFF94A3B8  // Secondary text
#define COLOR_DANGER                0xFFEF4444  // Danger/destructive
```

## Layout Metrics

```c
// Screen
#define SCREEN_WIDTH                1280
#define SCREEN_HEIGHT               720

// Dock
#define DOCK_HEIGHT                 56
#define DOCK_BOTTOM_MARGIN          14
#define DOCK_CORNER_RADIUS          18
#define DOCK_ICON_SIZE              36
#define DOCK_ICON_GAP               12

// Status Pills
#define STATUS_PILL_HEIGHT          36
#define STATUS_PILL_TOP_MARGIN      12
#define STATUS_PILL_RIGHT_MARGIN    14
#define STATUS_PILL_CORNER_RADIUS   18
#define STATUS_PILL_H_PADDING       14

// Window
#define WINDOW_TITLEBAR_HEIGHT      38
#define WINDOW_CORNER_RADIUS        14
#define WINDOW_BORDER_WIDTH         1
#define WINDOW_CONTROL_DOT_SIZE     12

// Control Center
#define CONTROL_CENTER_WIDTH        320
```