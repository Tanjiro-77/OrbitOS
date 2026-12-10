# OrbitOS Core Built-In Applications Specification

## 1. OrbitTerm - Multi-Tabbed Terminal

### Visual
- Translucent obsidian background (#070B0E at 90%+ opacity)
- Tab bar at top with emerald accent for active tab
- Emerald prompt character

### Built-in Commands
| Command | Description |
|---------|-------------|
| `orbitfetch` | ASCII OrbitOS wordmark + kernel version, arch (x86_64), CPU, RAM, resolution, uptime |
| `ls` | List directory contents |
| `cd` | Change directory |
| `cat` | Display file contents |
| `mkdir` | Create directory |
| `rm` | Remove file/directory |
| `clear` | Clear terminal |
| `reboot` | Reboot system |
| `shutdown` | Shutdown system |
| `wallpaper next` | Cycle to next wallpaper |
| `theme accent <color>` | Switch accent color |

---

## 2. OrbitFiles - File Manager

### Layout (Browser-Style)
- **Top Tabs**: Multiple folder tabs
- **Navigation Toolbar**: Path breadcrumb, instant search, Grid/List view toggle
- **Left Sidebar (Fixed)**: Home, Drives, Documents, Wallpapers
- **Center**: File view (grid or list)
- **Right Sidebar (Collapsible)**: Live preview pane
  - Image preview
  - Text preview
  - "Set as Wallpaper" button for images

---

## 3. OrbitSettings

### Persistent Left Sidebar Navigation
1. **Personalization**
   - Spotlight gallery
   - Auto-rotate toggle
   - Accent color picker
2. **Display**
   - Resolution picker
   - Dock size slider
   - Glass opacity slider
3. **System & About OrbitOS**
   - Wordmark header
   - Live CPU/RAM bars
   - Author/version metadata
4. **Storage & Privacy**
   - Visual drive capacity bars
   - Zero-telemetry toggles (all OFF by default)

---

## OOBE (First-Time Setup) - 4 Offline Screens

### Screen 1: Language & Keyboard Confirmation
- Confirm selections from installer

### Screen 2: Local User Account Creation
- Display name
- Username
- Password + confirm
- Device name
- **Zero cloud login prompts**

### Screen 3: Spotlight Wallpaper Picker
- Thumbnail grid from assets/wallpapers/
- Live backdrop preview
- Auto-rotate toggle (enabled by default)

### Screen 4: Zero-Telemetry Privacy Toggles
- Local crash logs: OFF
- App launch history: OFF
- Location services: OFF
- Clear "Zero Telemetry" notice