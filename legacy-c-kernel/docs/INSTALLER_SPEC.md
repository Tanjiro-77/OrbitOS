# OrbitOS Installer Specification (ISO Mode)

## Boot Flow
1. Minimal OrbitOS boot splash (wordmark + loading ring)
2. Full-Screen Setup Wizard (no live desktop detour)

---

## Step 1: Welcome & Locale
- Language selector (dropdown/list)
- Keyboard layout selector with live typing test input
- Continue button (enabled when both selected)

---

## Step 2: Disk & Partition Manager
### Visual Drive Cards
Each drive displays:
- Drive label
- Capacity
- Filesystem tag
- Segmented horizontal capacity bar (used/free visualization)

### Toolbar Controls
- **New Partition**: Create new partition on selected drive
- **Format**: Format partition (red confirmation modal required)
- **Refresh**: Rescan drives

---

## Step 3: Installation Progress
### Visual
- Large centered circular emerald progress ring
- Percentage readout above ring

### Live Checklist (5 Steps)
1. Partitioning target drive
2. Formatting filesystem
3. Copying OrbitOS kernel and system files
4. Installing bootloader entries
5. Finalizing configuration

### Completion
- Restart prompt when all steps complete

---

## Technical Notes
- Runs in graphical mode using framebuffer
- No network required (offline installer)
- Targets x86_64 with GRUB2/Multiboot2