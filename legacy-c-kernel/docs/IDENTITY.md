# OrbitOS Identity & Visual Design System

## OS Identity
- **OS Name**: OrbitOS
- **Author**: Arnav Khari

## Logo Rule
Clean stylized "OrbitOS" wordmark ONLY. Never draw a separate mascot, planet icon, or third-party OS symbol.

## Boot Screen Tagline
NONE. Boot splash displays only the centered OrbitOS wordmark and a smooth loading ring.

## Color Tokens (32-bit ARGB/BGRA linear framebuffer)

| Token | Hex | Usage |
|-------|-----|-------|
| Base Obsidian Background | #070B0E | Primary background |
| Subtle Deep Emerald Radial Glow | #0B1F1A | Radial center glow overlay |
| Translucent Glass Surface | #0D141A (84% opacity) | Dock, Status Pills, Popovers |
| Application Window Surface | #101820 (90% opacity) | Application windows |
| Elevated Card / Hover / Active Tab | #16222C (94% opacity) | Elevated surfaces |
| Subtle 1px Border | #233442 | Borders |
| Active / Focused Border & Primary Accent | #10B981 | Primary accent (Emerald Green) |
| Accent Hover | #34D399 | Hover state |
| Accent Pressed | #059669 | Pressed state |
| Primary Text | #F4F7FB | Primary text |
| Secondary Text | #94A3B8 | Secondary text |
| Danger / Close / Destructive | #EF4444 | Danger actions |

## Layout Metrics (1280x720 default, scales to 1920x1080)

### Floating Bottom Dock
- Centered at bottom
- Height: 56px
- Bottom margin: 14px
- Corner radius: 18px
- Icon size: 36x36px
- Gap: 12px
- Active emerald pill indicator under running apps

### Top-Right Floating Status Pills
- Detached translucent cluster
- Height: 36px
- Top margin: 12px
- Right margin: 14px
- Corner radius: 18px
- Horizontal padding: 14px
- Displays: clock/date, status icons, Control Center trigger

### Application Windows
- Title bar: 38px
- Corner radius: 14px
- 1px outer border
- Right-aligned 12px circular window control dots

### Wallpaper Engine
- Rotating HD Landscape / Spotlight wallpapers from assets/wallpapers/
- Automatic Obsidian-to-Deep-Emerald radial gradient fallback when no wallpaper loaded