#ifndef ATOM_SERIAL_H
#define ATOM_SERIAL_H

#include "types.h"

void serial_init(void);
void serial_putc(char c);
void serial_puts(const char* s);
void serial_log(const char* tag, const char* msg);
void serial_logf(const char* tag, const char* fmt, ...);

#endif
