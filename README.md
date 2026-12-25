# Atomic OS 1.0 Aurora

A futuristic, bare-metal **64-bit x86_64 desktop operating system** built from scratch in C and x86_64 Assembly — **no Linux kernel, no Windows** — powered by the custom **Atom Kernel (`0.9.4-x86_64`)**.

![Atomic OS 1.0 Aurora](docs/screenshot.png)

## Features

- **Custom 64-bit Atom Kernel** (`kernel/` & `boot/`):
  - Multiboot2 bootstrap transitioning to **64-bit Long Mode** with 4 GiB identity-mapped 2 MiB huge pages
  - Linear `1280×720×32` framebuffer graphics pipeline
  - 64-bit GDT, 256-entry IDT, remapped 8259 PIC (IRQ 0–15), CPU exception dispatcher, and `int 0x80` syscall gate
  - Multiboot2 memory map parser + coalescing 32 MiB kernel heap (`akmalloc` / `akfree`)
  - Hardware drivers: PIT 100 Hz timer, CMOS RTC real-time clock, PS/2 keyboard (IRQ1), PS/2 mouse (IRQ12), CPUID brand reader, ACPI/QEMU shutdown & reboot
  - Atom Kernel task registry & scheduler table
  - **AtomVFS** hierarchical in-memory filesystem (`/Documents`, `/Downloads`, `/Pictures`, `/Music`, `/Videos`, `/Projects`, `/System`)
- **Cosmic Glass Desktop Shell** (`ui/`):
  - Double-buffered 32-bit ARGB compositor with alpha blending, anti-aliased rounded rectangles, cyan-to-orange gradient borders, and baked TrueType anti-aliased fonts
  - Boot splash screen with glowing orbital Atom emblem
  - Floating glassmorphic dock with system tray and live CMOS RTC clock
  - Start Menu with live app search and working `Lock`, `Restart`, and `Shut Down` actions
  - Built-in apps: **Atomic Drive** (File Explorer), **Atom Terminal** (`help`, `uname`, `neofetch`, `ls`, `cd`, `pwd`, `cat`, `mkdir`, `touch`, `rm`, `echo`, `clear`, `ps`, `mem`, `uptime`, `date`, `syscall`, `reboot`, `shutdown`), **Settings** (accent theme switcher + system info), **Calculator**, **Atom Notes**, **System Security** monitor, **Atomic Browser**, and **Lock Screen**

## Build & Run

Requirements: `nasm`, `gcc`, `ld`, `grub-mkrescue`, `xorriso`, `mtools`, `qemu-system-x86_64`.

```bash
make
qemu-system-x86_64 -cdrom atomic-os.iso -m 512M -serial stdio
```
