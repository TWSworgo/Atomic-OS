#ifndef ATOM_GDT_IDT_H
#define ATOM_GDT_IDT_H

#include "types.h"

typedef void (*irq_handler_t)(cpu_regs_t* regs);

void gdt_init(void);
void idt_init(void);
void pic_init(void);
void irq_register(uint8_t irq, irq_handler_t handler);

uint64_t atom_syscall(uint64_t num, uint64_t a1, uint64_t a2, uint64_t a3);

#endif
