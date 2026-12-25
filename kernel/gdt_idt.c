#include "gdt_idt.h"
#include "io.h"
#include "serial.h"
#include "string.h"
#include "drivers.h"
#include "memory.h"

typedef struct __attribute__((packed)) {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  granularity;
    uint8_t  base_high;
} gdt_entry_t;

typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint64_t base;
} gdt_ptr_t;

typedef struct __attribute__((packed)) {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  ist;
    uint8_t  type_attr;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t zero;
} idt_entry_t;

typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint64_t base;
} idt_ptr_t;

extern void gdt_flush(gdt_ptr_t* ptr);
extern void idt_flush(idt_ptr_t* ptr);

extern void isr0(void);  extern void isr1(void);  extern void isr2(void);  extern void isr3(void);
extern void isr4(void);  extern void isr5(void);  extern void isr6(void);  extern void isr7(void);
extern void isr8(void);  extern void isr9(void);  extern void isr10(void); extern void isr11(void);
extern void isr12(void); extern void isr13(void); extern void isr14(void); extern void isr15(void);
extern void isr16(void); extern void isr17(void); extern void isr18(void); extern void isr19(void);
extern void isr20(void); extern void isr21(void); extern void isr22(void); extern void isr23(void);
extern void isr24(void); extern void isr25(void); extern void isr26(void); extern void isr27(void);
extern void isr28(void); extern void isr29(void); extern void isr30(void); extern void isr31(void);

extern void irq0(void);  extern void irq1(void);  extern void irq2(void);  extern void irq3(void);
extern void irq4(void);  extern void irq5(void);  extern void irq6(void);  extern void irq7(void);
extern void irq8(void);  extern void irq9(void);  extern void irq10(void); extern void irq11(void);
extern void irq12(void); extern void irq13(void); extern void irq14(void); extern void irq15(void);
extern void isr_syscall(void);

static gdt_entry_t gdt[3];
static gdt_ptr_t   gdtp;

static idt_entry_t idt[256];
static idt_ptr_t   idtp;

static irq_handler_t irq_handlers[16];

static const char* exception_names[32] = {
    "Division Error", "Debug", "NMI", "Breakpoint",
    "Overflow", "Bound Range Exceeded", "Invalid Opcode", "Device Not Available",
    "Double Fault", "Coprocessor Segment Overrun", "Invalid TSS", "Segment Not Present",
    "Stack-Segment Fault", "General Protection Fault", "Page Fault", "Reserved",
    "x87 FP Exception", "Alignment Check", "Machine Check", "SIMD FP Exception",
    "Virtualization Exception", "Control Protection", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved",
    "Hypervisor Injection", "VMM Communication", "Security Exception", "Reserved"
};

static void gdt_set(int i, uint8_t access, uint8_t gran) {
    ak_memset(&gdt[i], 0, sizeof(gdt_entry_t));
    gdt[i].access = access;
    gdt[i].granularity = gran;
}

void gdt_init(void) {
    gdt_set(0, 0x00, 0x00);
    gdt_set(1, 0x9A, 0x20); // 64-bit kernel code (selector 0x08)
    gdt_set(2, 0x92, 0x00); // 64-bit kernel data (selector 0x10)
    gdtp.limit = sizeof(gdt) - 1;
    gdtp.base = (uint64_t)&gdt;
    gdt_flush(&gdtp);
    serial_log("ATOM", "GDT initialized (64-bit flat mode)");
}

static void idt_set_gate(uint8_t num, uint64_t handler, uint8_t type_attr) {
    idt[num].offset_low  = (uint16_t)(handler & 0xFFFF);
    idt[num].selector    = 0x08;
    idt[num].ist         = 0;
    idt[num].type_attr   = type_attr;
    idt[num].offset_mid  = (uint16_t)((handler >> 16) & 0xFFFF);
    idt[num].offset_high = (uint32_t)((handler >> 32) & 0xFFFFFFFF);
    idt[num].zero        = 0;
}

void pic_init(void) {
    outb(0x20, 0x11); io_wait();
    outb(0xA0, 0x11); io_wait();
    outb(0x21, 0x20); io_wait(); // Master IRQ 0..7 -> 32..39
    outb(0xA1, 0x28); io_wait(); // Slave  IRQ 8..15 -> 40..47
    outb(0x21, 0x04); io_wait();
    outb(0xA1, 0x02); io_wait();
    outb(0x21, 0x01); io_wait();
    outb(0xA1, 0x01); io_wait();
    // Unmask IRQ0 (timer), IRQ1 (keyboard), IRQ2 (cascade), IRQ12 (mouse)
    outb(0x21, 0xF8);
    outb(0xA1, 0xEF);
    serial_log("ATOM", "PIC 8259 remapped (vectors 32-47)");
}

void idt_init(void) {
    ak_memset(idt, 0, sizeof(idt));
    ak_memset(irq_handlers, 0, sizeof(irq_handlers));

    void (*isrs[32])(void) = {
        isr0, isr1, isr2, isr3, isr4, isr5, isr6, isr7,
        isr8, isr9, isr10, isr11, isr12, isr13, isr14, isr15,
        isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23,
        isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31
    };
    void (*irqs[16])(void) = {
        irq0, irq1, irq2, irq3, irq4, irq5, irq6, irq7,
        irq8, irq9, irq10, irq11, irq12, irq13, irq14, irq15
    };

    for (int i = 0; i < 32; i++) idt_set_gate((uint8_t)i, (uint64_t)isrs[i], 0x8E);
    for (int i = 0; i < 16; i++) idt_set_gate((uint8_t)(32 + i), (uint64_t)irqs[i], 0x8E);
    idt_set_gate(0x80, (uint64_t)isr_syscall, 0x8E);

    idtp.limit = sizeof(idt) - 1;
    idtp.base = (uint64_t)&idt;
    idt_flush(&idtp);
    serial_log("ATOM", "IDT loaded (256 vectors + int 0x80 syscall gate)");
}

void irq_register(uint8_t irq, irq_handler_t handler) {
    if (irq < 16) irq_handlers[irq] = handler;
}

void isr_dispatch(cpu_regs_t* regs) {
    uint64_t n = regs->int_no;
    const char* name = (n < 32) ? exception_names[n] : "Unknown Exception";
    serial_logf("PANIC", "CPU Exception %u: %s | err=%lx rip=%lx",
                (unsigned)n, name, regs->err_code, regs->rip);
    for (;;) { cli(); hlt(); }
}

void irq_dispatch(cpu_regs_t* regs) {
    uint64_t irq = regs->int_no - 32;
    if (irq < 16 && irq_handlers[irq]) {
        irq_handlers[irq](regs);
    }
    if (irq >= 8) outb(0xA0, 0x20);
    outb(0x20, 0x20);
}

void syscall_dispatch(cpu_regs_t* regs) {
    switch (regs->rax) {
        case 1: // sys_uptime_ms
            regs->rax = timer_ticks() * 10;
            break;
        case 2: // sys_mem_total_kb
            regs->rax = mem_total_kb();
            break;
        case 3: // sys_mem_used_kb
            regs->rax = mem_used_kb();
            break;
        case 4: // sys_log
            if (regs->rdi) serial_log("SYSCALL", (const char*)regs->rdi);
            regs->rax = 0;
            break;
        default:
            regs->rax = (uint64_t)-1;
            break;
    }
}

uint64_t atom_syscall(uint64_t num, uint64_t a1, uint64_t a2, uint64_t a3) {
    uint64_t ret;
    __asm__ volatile (
        "int $0x80"
        : "=a"(ret)
        : "a"(num), "D"(a1), "S"(a2), "d"(a3)
        : "memory"
    );
    return ret;
}
