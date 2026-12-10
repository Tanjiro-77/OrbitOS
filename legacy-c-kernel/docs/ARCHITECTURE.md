# OrbitOS Architecture Specification

## Memory Map (x86_64 Long Mode)

```
+---------------------------+ 0xFFFF_FFFF_FFFF_FFFF (Canonical high half)
|                           |
|   Kernel Virtual Space    | 0xFFFF_8000_0000_0000 - 0xFFFF_FFFF_FFFF_FFFF
|   (Higher Half Direct Map)| 
|                           |
+---------------------------+ 0xFFFF_8000_0000_0000
|                           |
|        Unmapped           |
|                           |
+---------------------------+ 0x0000_7FFF_FFFF_FFFF
|                           |
|   User Space (Future)     | 0x0000_0000_0000_0000 - 0x0000_7FFF_FFFF_FFFF
|                           |
+---------------------------+ 0x0000_0000_0000_0000

Physical Memory Identity Map (First 4 GiB via 2 MiB huge pages):
+---------------------------+ 0x0000_0001_0000_0000 (4 GiB)
|                           |
|   Extended Memory         |
|   (Available for heap,    |
|    framebuffer, etc.)     |
|                           |
+---------------------------+ 0x0000_0000_0010_0000 (1 MiB)
|                           |
|   BIOS/Video/ISA Region   | 0x000A_0000 - 0x000F_FFFF
|   (VGA text, framebuffer) |
+---------------------------+ 0x0000_0000_0010_0000 (1 MiB)
|                           |
|   Low Memory (Identity)   | 0x0000_0000_0000_0000 - 0x0000_0000_000F_FFFF
|   Kernel, page tables,    |
|   multiboot info, stack   |
+---------------------------+ 0x0000_0000_0000_0000
```

## Multiboot2 Handoff

### Required Bootloader Configuration (GRUB2)
- Multiboot2 header at 8-byte alignment within first 32 KiB of kernel binary
- Request tags: Framebuffer (1280x720x32), Memory map, Boot loader name, Command line
- Bootloader loads kernel at 1 MiB physical (0x100000) by default
- Framebuffer often located near 3.9 GiB (0xF0000000 - 0xFC000000) in QEMU

### Multiboot2 Info Structure Parsing
```c
struct multiboot_tag {
    uint32_t type;
    uint32_t size;
};

struct multiboot_tag_framebuffer {
    uint32_t type;          // 8
    uint32_t size;
    uint64_t framebuffer_addr;
    uint32_t framebuffer_pitch;
    uint32_t framebuffer_width;
    uint32_t framebuffer_height;
    uint8_t  framebuffer_bpp;
    uint8_t  framebuffer_type;  // 0=indexed, 1=RGB, 2=EGA text
    uint16_t reserved;
    // RGB only:
    uint8_t  framebuffer_red_field_position;
    uint8_t  framebuffer_red_mask_size;
    uint8_t  framebuffer_green_field_position;
    uint8_t  framebuffer_green_mask_size;
    uint8_t  framebuffer_blue_field_position;
    uint8_t  framebuffer_blue_mask_size;
};
```

### Kernel Entry Point Signature
```c
// Called from assembly with:
//   RDI = Multiboot2 info pointer (zero-extended from 32-bit)
//   RSI = Magic value (0x36D76289)
void kernel_main(uint64_t mboot_ptr, uint64_t magic);
```

## Subsystem Boundaries

```
┌─────────────────────────────────────────────────────────────┐
│                      APPLICATIONS                            │
│  OrbitTerm │ OrbitFiles │ OrbitSettings │ OOBE │ Installer  │
├─────────────────────────────────────────────────────────────┤
│                        GUI SHELL                             │
│  Window Manager │ Compositor │ Dock │ Status Pills │ Ctrl Ctr│
├─────────────────────────────────────────────────────────────┤
│                       GUI PRIMITIVES                         │
│  Widgets │ Layout │ Typography │ Animation │ Input Handling  │
├─────────────────────────────────────────────────────────────┤
│                    2D GRAPHICS ENGINE                        │
│  Backbuffer │ Blitting │ Alpha Blend │ Gradients │ Shapes    │
├─────────────────────────────────────────────────────────────┤
│                   FRAMEBUFFER DRIVER                         │
│  Mode Set │ Double Buffer │ Pitch/BPP Handling │ VRAM Copy  │
├─────────────────────────────────────────────────────────────┤
│                     KERNEL CORE                              │
│  Paging │ Heap │ Interrupts │ Timer │ Serial │ Multiboot    │
├─────────────────────────────────────────────────────────────┤
│                    HARDWARE ABSTRACTION                      │
│  PS/2 Keyboard │ PS/2 Mouse │ PIC/APIC │ CMOS/RTC │ PCI     │
└─────────────────────────────────────────────────────────────┘
```

## Module Directory Structure

```
OrbitOS/
├── boot/                    # Bootloader & early assembly
│   ├── boot.S              # Multiboot2 header + 32→64 bit transition
│   ├── grub.cfg            # GRUB2 configuration
│   └── linker.ld           # Kernel linker script
├── kernel/                  # Kernel core
│   ├── kernel.c            # C entry point
│   ├── kernel.h            # Kernel public API
│   ├── serial.c/h          # COM1 serial driver
│   ├── multiboot.c/h       # Multiboot2 tag parser
│   ├── string.c/h          # Freestanding string/memory utils
│   └── panic.c/h           # Kernel panic handler
├── mm/                      # Memory management
│   ├── paging.c/h          # Page table management
│   ├── heap.c/h            # Kernel heap allocator (M2)
│   └── pmm.c/h             # Physical memory manager (M2)
├── drivers/                 # Hardware drivers
│   ├── framebuffer.c/h     # Double-buffered framebuffer
│   ├── ps2_keyboard.c/h    # PS/2 keyboard (M2)
│   ├── ps2_mouse.c/h       # PS/2 mouse (M2)
│   ├── timer.c/h           # PIT/HPET timer (M2)
│   └── interrupt.c/h       # IDT/PIC/APIC (M2)
├── gui/                     # Graphics & GUI system
│   ├── graphics.c/h        # 2D rendering engine
│   ├── font.c/h            # Typography system
│   ├── widgets.c/h         # UI widgets
│   ├── compositor.c/h      # Window compositor (M2)
│   └── shell.c/h           # Desktop shell (M3)
├── apps/                    # Built-in applications
│   ├── orbitterm/          # Terminal app (M4)
│   ├── orbitfiles/         # File manager (M4)
│   ├── orbitsettings/      # Settings app (M4)
│   └── oobe/               # First-time setup (M3)
├── fs/                      # Filesystem (M3+)
│   ├── vfs.c/h             # Virtual filesystem
│   └── tarfs.c/h           # Initial ramdisk FS
├── assets/
│   └── wallpapers/         # Spotlight wallpapers
├── docs/                    # Specifications
│   ├── ARCHITECTURE.md
│   ├── IDENTITY.md
│   ├── TOKENS.md
│   ├── INSTALLER_SPEC.md
│   └── APPS_SPEC.md
└── Makefile                 # Build system
```

## Milestone Plan

### Milestone 1: Boot Splash & Graphics Foundation (CURRENT)
**Goal**: Boot to graphical OrbitOS splash with animated loading ring

**Deliverables**:
- [ ] Multiboot2 header (boot/boot.S)
- [ ] 32-bit protected mode → 64-bit long mode transition
- [ ] GDT setup (NULL, Kernel Code, Kernel Data, User Code, User Data, TSS)
- [ ] Identity page tables (first 4 GiB, 2 MiB huge pages)
- [ ] 16-byte aligned kernel stack
- [ ] COM1 serial driver (kernel/serial.c)
- [ ] Freestanding string/memory utils (kernel/string.c)
- [ ] Multiboot2 tag parser (kernel/multiboot.c)
- [ ] Framebuffer driver with double buffering (drivers/framebuffer.c)
- [ ] 2D graphics engine (gui/graphics.c):
  - Solid fills
  - Radial gradients
  - Alpha blending (premultiplied)
  - Anti-aliased rounded rectangles
  - Smooth circular arc (loading ring)
  - Scalable typography (wordmark)
- [ ] Kernel entry (kernel/kernel.c):
  - Parse multiboot info
  - Log diagnostics to COM1
  - Render Obsidian background + Deep Emerald radial glow
  - Center "OrbitOS" wordmark in Primary Text
  - Animate Emerald loading ring
- [ ] Build system (Makefile, boot/grub.cfg, boot/linker.ld)

**Verification**: QEMU boots, shows serial logs, displays splash with animated ring, no triple-fault

---

### Milestone 2: Interrupts, Timer, Input & Heap
**Goal**: Preemptive multitasking foundation + input handling

**Deliverables**:
- [ ] IDT setup with exception handlers (divide, debug, NMI, breakpoint, overflow, bound, invalid opcode, device not available, double fault, invalid TSS, segment not present, stack segment, general protection, page fault, x87 FPU, alignment check, machine check, SIMD)
- [ ] PIC remapping (0x20/0x28) + spurious interrupt handling
- [ ] PIT timer (1000 Hz) with tick counter
- [ ] PS/2 keyboard driver (scancode set 2, key press/release, modifiers)
- [ ] PS/2 mouse driver (intellimouse, relative movement, buttons)
- [ ] Kernel heap allocator (bump allocator → buddy/block allocator)
- [ ] Physical memory manager (bitmap from multiboot memmap)
- [ ] Kernel panic screen with register dump

**Verification**: Timer ticks logged, keyboard/mouse input echoed to serial, heap alloc/free works

---

### Milestone 3: Window Compositor & Desktop Shell
**Goal**: Floating dock, status pills, wallpaper engine, control center

**Deliverables**:
- [ ] Window compositor (backbuffer per window, z-order, damage tracking)
- [ ] Window manager (create, destroy, move, resize, focus, minimize)
- [ ] Desktop shell:
  - Floating bottom dock (running apps, launchers)
  - Top-right status pills (clock, status icons, control center trigger)
  - Wallpaper engine (load from assets/wallpapers/, radial gradient fallback, auto-rotate)
- [ ] Control Center popover (320px glass):
  - 2×2 quick toggles (Network, DND, Auto-Rotate, Glass)
  - Volume/Brightness sliders
  - Current wallpaper bar + Next button
  - Footer: Settings, Lock, Restart, Shutdown
- [ ] OOBE flow (4 screens, persisted to config)

**Verification**: Shell renders, dock responds to mouse, control center opens, wallpaper rotates

---

### Milestone 4: Core Applications
**Goal**: OrbitTerm, OrbitFiles, OrbitSettings, Installer

**Deliverables**:
- [ ] OrbitTerm:
  - Multi-tab support
  - Built-in commands (orbitfetch, ls, cd, cat, mkdir, rm, clear, reboot, shutdown, wallpaper, theme)
  - PTY/process management (future: user processes)
- [ ] OrbitFiles:
  - Browser tabs
  - Sidebar (Home, Drives, Documents, Wallpapers)
  - Grid/List view, search
  - Preview pane (image/text + Set as Wallpaper)
- [ ] OrbitSettings:
  - Persistent sidebar navigation
  - Personalization, Display, System & About, Storage & Privacy
  - Live CPU/RAM bars
- [ ] Installer (ISO mode):
  - Welcome/Locale
  - Disk/Partition Manager
  - Progress with 5-step checklist
- [ ] ISO build target (grub-mkrescue + xorriso)

**Verification**: All apps launch, function, persist settings, installer creates bootable ISO

---

## Compiler & Linker Flags (Freestanding x86_64)

### GCC Flags
```bash
CFLAGS = -std=gnu11 -ffreestanding -fno-stack-protector \
         -fno-pic -fno-pie -mno-red-zone \
         -mno-mmx -mno-sse -mno-sse2 -mno-sse3 -mno-3dnow \
         -mgeneral-regs-only \
         -Wall -Wextra -Wpedantic -Werror \
         -Ikernel -Imm -Idrivers -Igui -Iapps
```

### NASM Flags
```bash
ASFLAGS = -f elf64 -g -F dwarf
```

### Linker Flags
```bash
LDFLAGS = -nostdlib -static -z max-page-size=0x1000 -T boot/linker.ld
```

### QEMU Flags
```bash
QEMU = qemu-system-x86_64 -m 512M -serial stdio -display gtk,gl=on \
       -no-reboot -d int,cpu_reset -D qemu.log
```

## Page Table Setup (Identity Map First 4 GiB)

```
PML4 (1 entry) → PDPT (512 entries) → PD (512 entries each) → 2 MiB Pages
                                             
PML4[0] = PDPT_phys | PRESENT | WRITABLE
PDPT[0..511] = PD_phys | PRESENT | WRITABLE
PD[0..511][0..511] = (idx * 2MiB) | PRESENT | WRITABLE | HUGE_PAGE
```

Covers 0x0000_0000_0000_0000 - 0x0000_0001_0000_0000 (4 GiB)
Framebuffer at ~3.9 GiB safely identity-mapped.

## Serial Port (COM1) Configuration
- Base I/O: 0x3F8
- Baud: 115200 (divisor = 1)
- 8N1, no flow control
- FIFO enabled (16-byte)
- Used from earliest boot for diagnostics

## Coding Standards

### C Kernel Code
- No standard library headers (no stdio.h, stdlib.h, string.h, etc.)
- Custom implementations in kernel/string.c
- All pointers 64-bit (uintptr_t)
- Explicit sized types (uint8_t, uint32_t, uint64_t, size_t)
- No variable-length arrays
- No recursion in critical paths
- Functions marked `noreturn` where appropriate

### Assembly Code
- NASM syntax (Intel)
- Explicit section declarations
- 16-byte stack alignment before C calls
- Comments for every register modification
- Multiboot2 header checksum verified

### Error Handling
- Kernel panic on unrecoverable errors (serial dump + halt)
- Assertions in debug builds
- Return error codes for recoverable operations

---

## Build Targets (Makefile)

| Target | Description |
|--------|-------------|
| `make` / `make all` | Build kernel.elf |
| `make iso` | Build OrbitOS.iso (bootable) |
| `make run` | Run in QEMU (serial stdio) |
| `make run-gdb` | Run in QEMU with GDB stub (port 1234) |
| `make clean` | Remove all build artifacts |
| `make debug` | Build with debug symbols, no optimization |

---

## Testing & Verification Checklist (Per Milestone)

### M1 Verification
- [ ] `make` compiles with zero warnings
- [ ] `make iso` produces valid ISO
- [ ] `make run` boots in QEMU
- [ ] Serial output shows: multiboot magic, framebuffer params, memory map
- [ ] Screen shows: Obsidian bg, Emerald radial glow, "OrbitOS" wordmark, animated ring
- [ ] No triple-fault, no QEMU reset loop

### M2 Verification
- [ ] Timer interrupts fire at 1000 Hz (serial log)
- [ ] Keyboard input echoes to serial
- [ ] Mouse movement/buttons logged
- [ ] Heap alloc/free stress test passes
- [ ] Page fault handler catches null deref

### M3 Verification
- [ ] Compositor renders multiple overlapping windows
- [ ] Dock shows running apps, launches apps
- [ ] Status pills show clock, open control center
- [ ] Wallpaper loads/rotates
- [ ] Control center toggles work

### M4 Verification
- [ ] OrbitTerm: tabs, commands, orbitfetch output
- [ ] OrbitFiles: navigate, search, preview, set wallpaper
- [ ] OrbitSettings: all pages functional, persist
- [ ] Installer: completes 5 steps, produces bootable disk
- [ ] `make iso` → boots on real hardware (or QEMU -cdrom)