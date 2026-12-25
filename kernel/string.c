#include "string.h"
#include <stdarg.h>

void* ak_memcpy(void* dst, const void* src, size_t n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    while (n >= 8) {
        *(uint64_t*)d = *(const uint64_t*)s;
        d += 8; s += 8; n -= 8;
    }
    while (n--) *d++ = *s++;
    return dst;
}

void* ak_memset(void* dst, int val, size_t n) {
    uint8_t* d = (uint8_t*)dst;
    uint8_t b = (uint8_t)val;
    uint64_t q = 0x0101010101010101ULL * b;
    while (n >= 8) {
        *(uint64_t*)d = q;
        d += 8; n -= 8;
    }
    while (n--) *d++ = b;
    return dst;
}

void* ak_memmove(void* dst, const void* src, size_t n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    if (d < s) {
        while (n--) *d++ = *s++;
    } else if (d > s) {
        d += n; s += n;
        while (n--) *--d = *--s;
    }
    return dst;
}

int ak_memcmp(const void* a, const void* b, size_t n) {
    const uint8_t* x = (const uint8_t*)a;
    const uint8_t* y = (const uint8_t*)b;
    for (size_t i = 0; i < n; i++) {
        if (x[i] != y[i]) return (int)x[i] - (int)y[i];
    }
    return 0;
}

size_t ak_strlen(const char* s) {
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}

int ak_strcmp(const char* a, const char* b) {
    while (*a && (*a == *b)) { a++; b++; }
    return (uint8_t)*a - (uint8_t)*b;
}

static char to_lower(char c) {
    if (c >= 'A' && c <= 'Z') return c + ('a' - 'A');
    return c;
}

int ak_stricmp(const char* a, const char* b) {
    while (*a && to_lower(*a) == to_lower(*b)) { a++; b++; }
    return (uint8_t)to_lower(*a) - (uint8_t)to_lower(*b);
}

int ak_strncmp(const char* a, const char* b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (a[i] != b[i] || a[i] == 0) return (uint8_t)a[i] - (uint8_t)b[i];
    }
    return 0;
}

char* ak_strcpy(char* dst, const char* src) {
    char* r = dst;
    while ((*dst++ = *src++));
    return r;
}

char* ak_strncpy(char* dst, const char* src, size_t n) {
    size_t i = 0;
    for (; i < n && src[i]; i++) dst[i] = src[i];
    for (; i < n; i++) dst[i] = '\0';
    return dst;
}

char* ak_strcat(char* dst, const char* src) {
    char* r = dst;
    while (*dst) dst++;
    while ((*dst++ = *src++));
    return r;
}

char* ak_strchr(const char* s, int c) {
    while (*s) {
        if (*s == (char)c) return (char*)s;
        s++;
    }
    return (c == 0) ? (char*)s : NULL;
}

bool ak_strcontains_ci(const char* hay, const char* needle) {
    if (!needle || !*needle) return true;
    size_t nlen = ak_strlen(needle);
    for (size_t i = 0; hay[i]; i++) {
        size_t j = 0;
        while (j < nlen && hay[i + j] && to_lower(hay[i + j]) == to_lower(needle[j])) j++;
        if (j == nlen) return true;
    }
    return false;
}

void ak_utoa(uint64_t val, char* buf, int base) {
    static const char digits[] = "0123456789ABCDEF";
    char tmp[65];
    int i = 0;
    if (base < 2 || base > 16) base = 10;
    if (val == 0) {
        buf[0] = '0'; buf[1] = '\0';
        return;
    }
    while (val > 0) {
        tmp[i++] = digits[val % (uint64_t)base];
        val /= (uint64_t)base;
    }
    int j = 0;
    while (i > 0) buf[j++] = tmp[--i];
    buf[j] = '\0';
}

void ak_itoa(int64_t val, char* buf, int base) {
    if (val < 0 && base == 10) {
        *buf++ = '-';
        ak_utoa((uint64_t)(-val), buf, base);
    } else {
        ak_utoa((uint64_t)val, buf, base);
    }
}

int64_t ak_atoi(const char* s) {
    int64_t sign = 1, val = 0;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '-') { sign = -1; s++; }
    else if (*s == '+') s++;
    while (*s >= '0' && *s <= '9') {
        val = val * 10 + (*s - '0');
        s++;
    }
    return sign * val;
}

int ak_snprintf(char* buf, size_t size, const char* fmt, ...) {
    if (!size) return 0;
    va_list args;
    va_start(args, fmt);
    size_t pos = 0;
    char tmp[68];

    while (*fmt && pos < size - 1) {
        if (*fmt != '%') {
            buf[pos++] = *fmt++;
            continue;
        }
        fmt++;
        char pad = ' ';
        int width = 0;
        if (*fmt == '0') { pad = '0'; fmt++; }
        while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt - '0'); fmt++; }
        bool is_long = false;
        if (*fmt == 'l') { is_long = true; fmt++; if (*fmt == 'l') fmt++; }

        const char* out = tmp;
        tmp[0] = '\0';
        switch (*fmt) {
            case 's': {
                out = va_arg(args, const char*);
                if (!out) out = "(null)";
                break;
            }
            case 'c': {
                tmp[0] = (char)va_arg(args, int);
                tmp[1] = '\0';
                break;
            }
            case 'd':
            case 'i': {
                int64_t v = is_long ? va_arg(args, int64_t) : (int64_t)va_arg(args, int);
                ak_itoa(v, tmp, 10);
                break;
            }
            case 'u': {
                uint64_t v = is_long ? va_arg(args, uint64_t) : (uint64_t)va_arg(args, unsigned int);
                ak_utoa(v, tmp, 10);
                break;
            }
            case 'x':
            case 'X': {
                uint64_t v = is_long ? va_arg(args, uint64_t) : (uint64_t)va_arg(args, unsigned int);
                ak_utoa(v, tmp, 16);
                break;
            }
            case '%': {
                tmp[0] = '%'; tmp[1] = '\0';
                break;
            }
            default:
                tmp[0] = *fmt; tmp[1] = '\0';
                break;
        }
        if (*fmt) fmt++;
        int len = (int)ak_strlen(out);
        for (int i = len; i < width && pos < size - 1; i++) buf[pos++] = pad;
        for (int i = 0; i < len && pos < size - 1; i++) buf[pos++] = out[i];
    }
    buf[pos] = '\0';
    va_end(args);
    return (int)pos;
}
