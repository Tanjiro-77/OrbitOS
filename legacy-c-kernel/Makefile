# OrbitOS Build System
# Freestanding x86_64 kernel with GRUB2 Multiboot2

# Toolchain (assumes cross-compiler or native Linux x86_64 toolchain)
CC      := x86_64-linux-gnu-gcc
LD      := x86_64-linux-gnu-ld
AS      := nasm
OBJCOPY := x86_64-linux-gnu-objcopy
GRUB_MKRESCUE := grub-mkrescue
XORRISO := xorriso

# Directories
BUILD_DIR     := build
BOOT_DIR      := boot
KERNEL_DIR    := kernel
ARCH_DIR      := arch
MM_DIR        := mm
DRIVERS_DIR   := drivers
GUI_DIR       := gui
APPS_DIR      := apps
FS_DIR        := fs

# Source files
BOOT_SRCS     := $(BOOT_DIR)/boot.S
ARCH_SRCS     := $(ARCH_DIR)/interrupt.c
KERNEL_SRCS   := $(KERNEL_DIR)/kernel.c \
                 $(KERNEL_DIR)/serial.c \
                 $(KERNEL_DIR)/multiboot.c \
                 $(KERNEL_DIR)/string.c \
                 $(KERNEL_DIR)/panic.c
MM_SRCS       := $(MM_DIR)/pmm.c \
                 $(MM_DIR)/heap.c
DRIVER_SRCS   := $(DRIVERS_DIR)/framebuffer.c \
                 $(DRIVERS_DIR)/timer.c \
                 $(DRIVERS_DIR)/keyboard.c \
                 $(DRIVERS_DIR)/mouse.c
GUI_SRCS      := $(GUI_DIR)/graphics.c \
                 $(GUI_DIR)/window.c \
                 $(GUI_DIR)/compositor.c \
                 $(GUI_DIR)/widgets.c \
                 $(GUI_DIR)/wallpaper.c \
                 $(GUI_DIR)/shell.c
APPS_SRCS     := $(APPS_DIR)/installer.c \
                 $(APPS_DIR)/oobe.c \
                 $(APPS_DIR)/orbitterm.c \
                 $(APPS_DIR)/orbitfiles.c \
                 $(APPS_DIR)/orbitsettings.c
FS_SRCS       := $(FS_DIR)/vfs.c

ALL_C_SRCS    := $(KERNEL_SRCS) $(ARCH_SRCS) $(MM_SRCS) $(DRIVER_SRCS) $(GUI_SRCS) $(APPS_SRCS) $(FS_SRCS)
ALL_ASM_SRCS  := $(BOOT_SRCS) $(ARCH_DIR)/isr_stubs.S

# Object files
C_OBJS        := $(patsubst %.c,$(BUILD_DIR)/%.o,$(ALL_C_SRCS))
ASM_OBJS      := $(patsubst %.S,$(BUILD_DIR)/%.o,$(ALL_ASM_SRCS))
ALL_OBJS      := $(C_OBJS) $(ASM_OBJS)

# Output files
KERNEL_ELF    := $(BUILD_DIR)/kernel.elf
KERNEL_BIN    := $(BUILD_DIR)/kernel.bin
ISO_FILE      := $(BUILD_DIR)/OrbitOS.iso

# Compiler flags - Freestanding x86_64
CFLAGS  := -std=gnu11 -ffreestanding -fno-stack-protector \
           -fno-pic -fno-pie -mno-red-zone \
           -mno-mmx -mno-sse -mno-sse2 -mno-sse3 -mno-3dnow \
           -mgeneral-regs-only \
           -Wall -Wextra -Wpedantic -Werror \
           -I$(KERNEL_DIR) -I$(ARCH_DIR) -I$(MM_DIR) -I$(DRIVERS_DIR) -I$(GUI_DIR) -I$(APPS_DIR) -I$(FS_DIR) \
           -O2 -g

# Debug build flags
DEBUG_CFLAGS := -std=gnu11 -ffreestanding -fno-stack-protector \
                -fno-pic -fno-pie -mno-red-zone \
                -mno-mmx -mno-sse -mno-sse2 -mno-sse3 -mno-3dnow \
                -mgeneral-regs-only \
                -Wall -Wextra -Wpedantic -Werror \
                -I$(KERNEL_DIR) -I$(ARCH_DIR) -I$(MM_DIR) -I$(DRIVERS_DIR) -I$(GUI_DIR) -I$(APPS_DIR) -I$(FS_DIR) \
                -O0 -g3 -DDEBUG

# Assembler flags
ASFLAGS := -f elf64 -g -F dwarf

# Linker flags
LDFLAGS := -nostdlib -static -z max-page-size=0x1000 -T $(BOOT_DIR)/linker.ld

# QEMU flags
QEMU       := qemu-system-x86_64
QEMU_FLAGS := -m 512M -serial stdio -display gtk,gl=off -no-reboot
QEMU_DEBUG := -m 512M -serial stdio -display gtk,gl=off -no-reboot -s -S

# Default target
.PHONY: all
all: $(KERNEL_ELF)

# Create build directories
$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: %.S
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) $< -o $@

# Link kernel
$(KERNEL_ELF): $(ALL_OBJS)
	$(LD) $(LDFLAGS) -o $@ $^
	@echo "Kernel built: $@"
	@$(OBJCOPY) --only-keep-debug $@ $(BUILD_DIR)/kernel.sym 2>/dev/null || true

# Build ISO
.PHONY: iso
iso: $(ISO_FILE)

$(ISO_FILE): $(KERNEL_ELF) $(BOOT_DIR)/grub.cfg
	@mkdir -p $(BUILD_DIR)/iso/boot/grub
	cp $(KERNEL_ELF) $(BUILD_DIR)/iso/boot/kernel.elf
	cp $(BOOT_DIR)/grub.cfg $(BUILD_DIR)/iso/boot/grub/grub.cfg
	$(GRUB_MKRESCUE) -o $@ $(BUILD_DIR)/iso 2>/dev/null
	@echo "ISO created: $@"

# Run in QEMU
.PHONY: run
run: $(KERNEL_ELF)
	$(QEMU) $(QEMU_FLAGS) -kernel $(KERNEL_ELF)

.PHONY: run-iso
run-iso: $(ISO_FILE)
	$(QEMU) $(QEMU_FLAGS) -cdrom $(ISO_FILE)

# Run with GDB
.PHONY: run-gdb
run-gdb: $(KERNEL_ELF)
	$(QEMU) $(QEMU_DEBUG) -kernel $(KERNEL_ELF)

# Debug build
.PHONY: debug
debug: CFLAGS := $(DEBUG_CFLAGS)
debug: $(KERNEL_ELF)

# Clean
.PHONY: clean
clean:
	rm -rf $(BUILD_DIR)
	@echo "Clean complete"

# Show help
.PHONY: help
help:
	@echo "OrbitOS Build Targets:"
	@echo "  make / make all     - Build kernel.elf"
	@echo "  make iso            - Build bootable OrbitOS.iso"
	@echo "  make run            - Run kernel in QEMU (serial stdio)"
	@echo "  make run-iso        - Run ISO in QEMU"
	@echo "  make run-gdb        - Run with GDB stub on port 1234"
	@echo "  make debug          - Build with debug symbols (O0)"
	@echo "  make clean          - Remove all build artifacts"
	@echo "  make help           - Show this help"