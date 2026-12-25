#include "types.h"
#include "io.h"
#include "serial.h"
#include "gdt_idt.h"
#include "memory.h"
#include "drivers.h"
#include "sched.h"
#include "vfs.h"
#include "../ui/fb.h"
#include "../ui/shell.h"

extern uint8_t _kernel_end[];

void atom_kernel_main(uint64_t mb2_magic, uint64_t mb2_info_addr) {
    serial_init();
    serial_log("BOOT", "========================================");
    serial_log("BOOT", "  Atomic OS 1.0 Aurora");
    serial_log("BOOT", "  Atom Kernel 0.9.4-x86_64 (Bare Metal)");
    serial_log("BOOT", "========================================");

    if (mb2_magic != 0x36D76289ULL) {
        serial_log("WARN", "Unexpected Multiboot2 magic value");
    }

    mb2_boot_info_t bi;
    mb2_parse(mb2_info_addr, &bi);

    uint64_t safe_heap = (uint64_t)_kernel_end;
    if (bi.mod_wallpaper_addr + bi.mod_wallpaper_size > safe_heap) {
        safe_heap = bi.mod_wallpaper_addr + bi.mod_wallpaper_size;
    }
    mem_init(safe_heap + 0x100000ULL, bi.total_ram_bytes);

    gdt_init();
    pic_init();
    idt_init();
    timer_init(100);
    kbd_init();

    int w = bi.fb_width ? (int)bi.fb_width : 1280;
    int h = bi.fb_height ? (int)bi.fb_height : 720;
    mouse_init(w, h);

    vfs_init();
    sched_init();

    fb_init(bi.fb_addr, (uint32_t)w, (uint32_t)h, bi.fb_pitch,
            bi.mod_wallpaper_addr, bi.mod_wallpaper_size);

    sti();

    // Test Atom Kernel syscall gate int 0x80
    uint64_t total_kb = atom_syscall(2, 0, 0, 0);
    serial_logf("ATOM", "Syscall int 0x80 self-test OK (RAM=%lu MB)", total_kb / 1024ULL);

    shell_show_boot_splash();
    shell_run();
}
