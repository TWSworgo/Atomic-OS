#include "drivers.h"
#include "gdt_idt.h"
#include "io.h"
#include "serial.h"
#include "string.h"

/* ---------------- PIT Timer ---------------- */
static volatile uint64_t g_ticks = 0;

static void timer_irq(cpu_regs_t* r) {
    (void)r;
    g_ticks++;
}

void timer_init(uint32_t hz) {
    uint32_t divisor = 1193182U / hz;
    outb(0x43, 0x36);
    outb(0x40, (uint8_t)(divisor & 0xFF));
    outb(0x40, (uint8_t)((divisor >> 8) & 0xFF));
    irq_register(0, timer_irq);
    serial_logf("DRV", "PIT timer initialized @ %u Hz", hz);
}

uint64_t timer_ticks(void) { return g_ticks; }

void timer_sleep_ms(uint32_t ms) {
    uint64_t target = g_ticks + (ms + 9) / 10;
    while (g_ticks < target) { hlt(); }
}

/* ---------------- CMOS RTC ---------------- */
static uint8_t rtc_reg(uint8_t reg) {
    outb(0x70, reg);
    return inb(0x71);
}

static int bcd_to_bin(uint8_t v) {
    return (v & 0x0F) + ((v >> 4) * 10);
}

void rtc_read(rtc_time_t* t) {
    while (rtc_reg(0x0A) & 0x80) {}
    uint8_t sec   = rtc_reg(0x00);
    uint8_t min   = rtc_reg(0x02);
    uint8_t hour  = rtc_reg(0x04);
    uint8_t day   = rtc_reg(0x07);
    uint8_t month = rtc_reg(0x08);
    uint8_t year  = rtc_reg(0x09);
    uint8_t regB  = rtc_reg(0x0B);

    if (!(regB & 0x04)) {
        sec   = (uint8_t)bcd_to_bin(sec);
        min   = (uint8_t)bcd_to_bin(min);
        hour  = (uint8_t)((hour & 0x80) | (bcd_to_bin(hour & 0x7F)));
        day   = (uint8_t)bcd_to_bin(day);
        month = (uint8_t)bcd_to_bin(month);
        year  = (uint8_t)bcd_to_bin(year);
    }
    if (!(regB & 0x02) && (hour & 0x80)) {
        hour = (uint8_t)(((hour & 0x7F) + 12) % 24);
    }
    t->sec   = sec;
    t->min   = min;
    t->hour  = hour;
    t->day   = day;
    t->month = month;
    t->year  = 2000 + year;
}

/* ---------------- PS/2 Keyboard ---------------- */
#define KBD_BUF_SIZE 64
static volatile uint8_t kbd_buf[KBD_BUF_SIZE];
static volatile int kbd_head = 0, kbd_tail = 0;
static bool kbd_shift = false, kbd_caps = false, kbd_ext = false;

static const char sc_normal[128] = {
    0,  27, '1','2','3','4','5','6','7','8','9','0','-','=','\b',
    '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
    0,  'a','s','d','f','g','h','j','k','l',';','\'','`',
    0,  '\\','z','x','c','v','b','n','m',',','.','/', 0,
    '*', 0, ' ', 0
};

static const char sc_shift[128] = {
    0,  27, '!','@','#','$','%','^','&','*','(',')','_','+','\b',
    '\t','Q','W','E','R','T','Y','U','I','O','P','{','}','\n',
    0,  'A','S','D','F','G','H','J','K','L',':','"','~',
    0,  '|','Z','X','C','V','B','N','M','<','>','?', 0,
    '*', 0, ' ', 0
};

static void kbd_push(uint8_t ch) {
    int next = (kbd_head + 1) % KBD_BUF_SIZE;
    if (next != kbd_tail) {
        kbd_buf[kbd_head] = ch;
        kbd_head = next;
    }
}

static void kbd_irq(cpu_regs_t* r) {
    (void)r;
    uint8_t sc = inb(0x60);
    if (sc == 0xE0) { kbd_ext = true; return; }

    if (kbd_ext) {
        kbd_ext = false;
        if (sc & 0x80) return;
        switch (sc) {
            case 0x48: kbd_push(KEY_UP);    break;
            case 0x50: kbd_push(KEY_DOWN);  break;
            case 0x4B: kbd_push(KEY_LEFT);  break;
            case 0x4D: kbd_push(KEY_RIGHT); break;
            case 0x53: kbd_push(KEY_DEL);   break;
            case 0x5B:
            case 0x5C: kbd_push(KEY_SUPER); break;
            default: break;
        }
        return;
    }

    if (sc == 0x2A || sc == 0x36) { kbd_shift = true; return; }
    if (sc == 0xAA || sc == 0xB6) { kbd_shift = false; return; }
    if (sc == 0x3A) { kbd_caps = !kbd_caps; return; }
    if (sc & 0x80) return;

    if (sc < 128) {
        char c = kbd_shift ? sc_shift[sc] : sc_normal[sc];
        if (kbd_caps && c >= 'a' && c <= 'z') c -= ('a' - 'A');
        else if (kbd_caps && c >= 'A' && c <= 'Z') c += ('a' - 'A');
        if (c) kbd_push((uint8_t)c);
    }
}

void kbd_init(void) {
    // Drain stale buffer bytes
    while (inb(0x64) & 1) inb(0x60);
    irq_register(1, kbd_irq);
    serial_log("DRV", "PS/2 Keyboard driver registered (IRQ1)");
}

bool kbd_has_key(void) { return kbd_head != kbd_tail; }

uint8_t kbd_pop_key(void) {
    if (kbd_head == kbd_tail) return KEY_NONE;
    uint8_t c = kbd_buf[kbd_tail];
    kbd_tail = (kbd_tail + 1) % KBD_BUF_SIZE;
    return c;
}

/* ---------------- PS/2 Mouse ---------------- */
static int g_mouse_w = 1280, g_mouse_h = 720;
static volatile int g_mx = 640, g_my = 360;
static volatile bool g_mleft = false, g_mright = false;
static volatile bool g_ml_press = false, g_ml_rel = false, g_mr_press = false, g_mmoved = false;
static uint8_t g_mcycle = 0;
static uint8_t g_mpacket[3];

static void mouse_wait(bool write_mode) {
    int timeout = 100000;
    if (!write_mode) {
        while (timeout-- > 0) { if (inb(0x64) & 1) return; }
    } else {
        while (timeout-- > 0) { if ((inb(0x64) & 2) == 0) return; }
    }
}

static void mouse_write(uint8_t val) {
    mouse_wait(true);
    outb(0x64, 0xD4);
    mouse_wait(true);
    outb(0x60, val);
}

static uint8_t mouse_read(void) {
    mouse_wait(false);
    return inb(0x60);
}

static void mouse_irq(cpu_regs_t* r) {
    (void)r;
    uint8_t status = inb(0x64);
    if (!(status & 0x20)) return;
    uint8_t data = inb(0x60);

    if (g_mcycle == 0 && !(data & 0x08)) return; // Re-sync packet
    g_mpacket[g_mcycle++] = data;

    if (g_mcycle == 3) {
        g_mcycle = 0;
        uint8_t flags = g_mpacket[0];
        if (flags & 0xC0) return; // Overflow discard

        int dx = (int)g_mpacket[1] - ((flags & 0x10) ? 256 : 0);
        int dy = (int)g_mpacket[2] - ((flags & 0x20) ? 256 : 0);

        int nx = g_mx + dx;
        int ny = g_my - dy;
        if (nx < 0) nx = 0;
        if (ny < 0) ny = 0;
        if (nx >= g_mouse_w) nx = g_mouse_w - 1;
        if (ny >= g_mouse_h) ny = g_mouse_h - 1;

        if (nx != g_mx || ny != g_my) {
            g_mx = nx; g_my = ny;
            g_mmoved = true;
        }

        bool nl = (flags & 0x01) != 0;
        bool nr = (flags & 0x02) != 0;
        if (nl && !g_mleft)  g_ml_press = true;
        if (!nl && g_mleft)  g_ml_rel   = true;
        if (nr && !g_mright) g_mr_press = true;
        g_mleft  = nl;
        g_mright = nr;
    }
}

void mouse_init(int screen_w, int screen_h) {
    g_mouse_w = screen_w;
    g_mouse_h = screen_h;
    g_mx = screen_w / 2;
    g_my = screen_h / 2;

    mouse_wait(true);
    outb(0x64, 0xA8); // Enable aux device

    mouse_wait(true);
    outb(0x64, 0x20); // Get compaq status byte
    mouse_wait(false);
    uint8_t status = (inb(0x60) | 2) & ~0x20;
    mouse_wait(true);
    outb(0x64, 0x60);
    mouse_wait(true);
    outb(0x60, status);

    mouse_write(0xF6); mouse_read(); // Defaults
    mouse_write(0xF4); mouse_read(); // Enable streaming

    irq_register(12, mouse_irq);
    serial_log("DRV", "PS/2 Mouse driver initialized (IRQ12)");
}

void mouse_get_state(mouse_state_t* out) {
    cli();
    out->x = g_mx;
    out->y = g_my;
    out->left = g_mleft;
    out->right = g_mright;
    out->left_pressed = g_ml_press;
    out->left_released = g_ml_rel;
    out->right_pressed = g_mr_press;
    out->moved = g_mmoved;
    g_ml_press = false;
    g_ml_rel = false;
    g_mr_press = false;
    g_mmoved = false;
    sti();
}

/* ---------------- Power ---------------- */
void power_shutdown(void) {
    serial_log("POWER", "Atomic OS shutting down...");
    outw(0x604,  0x2000); // QEMU ACPI
    outw(0xB004, 0x2000); // Bochs / older QEMU
    outw(0x4004, 0x3400); // VirtualBox
    cli();
    for (;;) hlt();
}

void power_reboot(void) {
    serial_log("POWER", "Atomic OS rebooting...");
    uint8_t good = 0x02;
    while (good & 0x02) good = inb(0x64);
    outb(0x64, 0xFE);
    cli();
    for (;;) hlt();
}

/* ---------------- CPUID ---------------- */
static void cpuid(uint32_t leaf, uint32_t* a, uint32_t* b, uint32_t* c, uint32_t* d) {
    __asm__ volatile ("cpuid" : "=a"(*a), "=b"(*b), "=c"(*c), "=d"(*d) : "a"(leaf));
}

void cpu_get_brand(char out[49]) {
    uint32_t a, b, c, d;
    cpuid(0x80000000, &a, &b, &c, &d);
    if (a < 0x80000004) {
        ak_strcpy(out, "x86_64 Compatible Processor");
        return;
    }
    uint32_t* p = (uint32_t*)out;
    cpuid(0x80000002, &p[0], &p[1], &p[2], &p[3]);
    cpuid(0x80000003, &p[4], &p[5], &p[6], &p[7]);
    cpuid(0x80000004, &p[8], &p[9], &p[10], &p[11]);
    out[48] = '\0';
}
