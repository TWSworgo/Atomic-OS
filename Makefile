ASM      = nasm
CC       = gcc
LD       = ld

ASMFLAGS = -f elf64
CFLAGS   = -m64 -ffreestanding -fno-stack-protector -fno-pic -fno-pie \
           -mno-red-zone -O2 -Wall -Wextra -Wno-unused-parameter -Ikernel -Iui
LDFLAGS  = -n -T linker.ld -nostdlib

OBJS = build/boot.o build/isr.o \
       build/string.o build/serial.o build/gdt_idt.o build/memory.o \
       build/drivers.o build/sched.o build/vfs.o build/kernel.o \
       build/fb.o build/icons.o build/shell.o

KERNEL_ELF = build/atom-kernel.elf
ISO_FILE   = atomic-os.iso

.PHONY: all clean run

all: $(ISO_FILE)

build/boot.o: boot/boot.asm
	$(ASM) $(ASMFLAGS) $< -o $@

build/isr.o: boot/isr.asm
	$(ASM) $(ASMFLAGS) $< -o $@

build/%.o: kernel/%.c
	$(CC) $(CFLAGS) -c $< -o $@

build/%.o: ui/%.c
	$(CC) $(CFLAGS) -c $< -o $@

$(KERNEL_ELF): $(OBJS) linker.ld
	$(LD) $(LDFLAGS) -o $@ $(OBJS)

$(ISO_FILE): $(KERNEL_ELF) assets/wallpaper.rgb iso/boot/grub/grub.cfg
	cp $(KERNEL_ELF) iso/boot/atom-kernel.elf
	cp assets/wallpaper.rgb iso/boot/wallpaper.rgb
	grub-mkrescue -o $(ISO_FILE) iso 2>/dev/null || grub-mkrescue -o $(ISO_FILE) iso
	@ls -lh $(ISO_FILE)

run: $(ISO_FILE)
	qemu-system-x86_64 -cdrom $(ISO_FILE) -m 512M -serial stdio -display gtk

clean:
	rm -rf build/* iso/boot/atom-kernel.elf iso/boot/wallpaper.rgb $(ISO_FILE)
