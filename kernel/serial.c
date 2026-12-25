#include "serial.h"
#include "io.h"
#include "string.h"
#include <stdarg.h>

#define COM1 0x3F8

void serial_init(void) {
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x80);
    outb(COM1 + 0, 0x01); // 115200 baud
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03); // 8N1
    outb(COM1 + 2, 0xC7);
    outb(COM1 + 4, 0x0B);
}

static int serial_tx_ready(void) {
    return inb(COM1 + 5) & 0x20;
}

void serial_putc(char c) {
    if (c == '\n') serial_putc('\r');
    while (!serial_tx_ready()) {}
    outb(COM1, (uint8_t)c);
}

void serial_puts(const char* s) {
    while (*s) serial_putc(*s++);
}

void serial_log(const char* tag, const char* msg) {
    serial_puts("[");
    serial_puts(tag);
    serial_puts("] ");
    serial_puts(msg);
    serial_putc('\n');
}

void serial_logf(const char* tag, const char* fmt, ...) {
    char buf[256];
    va_list args;
    va_start(args, fmt);
    // Simple minimal formatter reusing ak_snprintf via copy of common cases
    size_t pos = 0;
    char tmp[68];
    while (*fmt && pos < sizeof(buf) - 1) {
        if (*fmt != '%') { buf[pos++] = *fmt++; continue; }
        fmt++;
        const char* out = tmp;
        tmp[0] = '\0';
        switch (*fmt) {
            case 's': out = va_arg(args, const char*); if (!out) out = "(null)"; break;
            case 'd': ak_itoa((int64_t)va_arg(args, int), tmp, 10); break;
            case 'u': ak_utoa((uint64_t)va_arg(args, unsigned int), tmp, 10); break;
            case 'l':
                if (fmt[1] == 'u') { fmt++; ak_utoa(va_arg(args, uint64_t), tmp, 10); }
                else if (fmt[1] == 'x') { fmt++; ak_utoa(va_arg(args, uint64_t), tmp, 16); }
                break;
            case 'x': ak_utoa((uint64_t)va_arg(args, unsigned int), tmp, 16); break;
            case 'c': tmp[0] = (char)va_arg(args, int); tmp[1] = '\0'; break;
            case '%': tmp[0] = '%'; tmp[1] = '\0'; break;
            default: tmp[0] = *fmt; tmp[1] = '\0'; break;
        }
        if (*fmt) fmt++;
        for (size_t i = 0; out[i] && pos < sizeof(buf) - 1; i++) buf[pos++] = out[i];
    }
    buf[pos] = '\0';
    va_end(args);
    serial_log(tag, buf);
}
