#ifndef ATOM_PROC_TSS_H
#define ATOM_PROC_TSS_H

#include <stdint.h>
#include <stddef.h>

#define GDT_SEL_NULL        0x00
#define GDT_SEL_KERNEL_CODE 0x08
#define GDT_SEL_KERNEL_DATA 0x10
#define GDT_SEL_USER_DATA   0x18
#define GDT_SEL_USER_CODE   0x20
#define GDT_SEL_TSS         0x28

#define GDT_RPL_USER        0x03
#define GDT_USER_DS         (GDT_SEL_USER_DATA | GDT_RPL_USER)
#define GDT_USER_CS         (GDT_SEL_USER_CODE | GDT_RPL_USER)
#define GDT_NUM_ENTRIES     7

typedef struct {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  granularity;
    uint8_t  base_high;
} __attribute__((packed)) gdt_entry_t;

typedef struct {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  granularity;
    uint8_t  base_high;
    uint32_t base_upper;
    uint32_t reserved;
} __attribute__((packed)) gdt_tss_entry_t;

typedef struct {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed)) gdt_ptr_t;

typedef struct {
    uint32_t reserved0;
    uint64_t rsp0;
    uint64_t rsp1;
    uint64_t rsp2;
    uint64_t reserved1;
    uint64_t ist[7];
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iopb_offset;
} __attribute__((packed)) tss64_t;

void gdt_tss_init(uint64_t kernel_rsp0, uint64_t ist1_double_fault, uint64_t ist2_nmi);
void tss_set_kernel_stack(uint64_t rsp0);
const tss64_t   *tss_get_active(void);
const gdt_ptr_t *gdt_get_ptr(void);
uint64_t         gdt_get_entry_raw(int index);

#endif /* ATOM_PROC_TSS_H */
