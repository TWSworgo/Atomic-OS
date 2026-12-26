#ifndef ATOM_SMP_APIC_H
#define ATOM_SMP_APIC_H

#include <stdint.h>
#include <stddef.h>

#define ATOM_LAPIC_DEFAULT_BASE     0xFEE00000ULL
#define ATOM_IOAPIC_DEFAULT_BASE    0xFEC00000ULL

/* Local APIC register offsets */
#define LAPIC_REG_ID                0x020
#define LAPIC_REG_VERSION           0x030
#define LAPIC_REG_TPR               0x080
#define LAPIC_REG_EOI               0x0B0
#define LAPIC_REG_SVR               0x0F0
#define LAPIC_REG_ESR               0x280
#define LAPIC_REG_ICR_LOW           0x300
#define LAPIC_REG_ICR_HIGH          0x310
#define LAPIC_REG_LVT_TIMER         0x320
#define LAPIC_REG_LVT_LINT0         0x350
#define LAPIC_REG_LVT_LINT1         0x360
#define LAPIC_REG_LVT_ERROR         0x370
#define LAPIC_REG_TIMER_INIT        0x380
#define LAPIC_REG_TIMER_CURR        0x390
#define LAPIC_REG_TIMER_DIV         0x3E0

/* Spurious Interrupt Vector Register flags */
#define LAPIC_SVR_ENABLE            (1U << 8)
#define LAPIC_SPURIOUS_VECTOR       0xFFU

/* LVT Timer flags */
#define LAPIC_TIMER_PERIODIC        (1U << 17)
#define LAPIC_TIMER_MASKED          (1U << 16)
#define LAPIC_TIMER_DIV_16          0x03U

/* IPI delivery modes */
#define LAPIC_ICR_DELIV_FIXED       (0U << 8)
#define LAPIC_ICR_DELIV_INIT        (5U << 8)
#define LAPIC_ICR_DELIV_STARTUP     (6U << 8)
#define LAPIC_ICR_LEVEL_ASSERT      (1U << 14)
#define LAPIC_ICR_TRIGGER_LEVEL     (1U << 15)
#define LAPIC_ICR_DEST_ALL_EXCL     (3U << 18)

/* IOAPIC indirect registers */
#define IOAPIC_REG_IOREGSEL         0x00
#define IOAPIC_REG_IOWIN            0x10
#define IOAPIC_REG_ID               0x00
#define IOAPIC_REG_VER              0x01
#define IOAPIC_REG_REDTBL_BASE      0x10

#define IOAPIC_REDTBL_MASKED        (1ULL << 16)

/* Local APIC API */
void     lapic_init(uint64_t mmio_base);
uint32_t lapic_read(uint32_t offset);
void     lapic_write(uint32_t offset, uint32_t value);
uint32_t lapic_get_id(void);
void     lapic_eoi(void);
void     lapic_timer_setup(uint8_t vector, uint32_t initial_count, uint32_t div_cfg, int periodic);
void     lapic_timer_mask(void);
void     lapic_send_ipi(uint32_t dest_apic_id, uint32_t icr_flags, uint8_t vector);
void     lapic_send_init(uint32_t dest_apic_id);
void     lapic_send_sipi(uint32_t dest_apic_id, uint8_t trampoline_page);

/* IOAPIC API */
void     ioapic_init(uint64_t mmio_base, uint32_t gsi_base);
uint32_t ioapic_read(uint32_t reg);
void     ioapic_write(uint32_t reg, uint32_t value);
uint32_t ioapic_max_redir(void);
void     ioapic_route_irq(uint8_t irq, uint8_t vector, uint8_t dest_apic_id, int masked);
void     ioapic_set_mask(uint8_t irq, int masked);
uint64_t ioapic_read_redir(uint8_t irq);

#ifdef ATOM_SMP_HOST_TEST
/* Bind simulated register arrays for host unit testing */
void apic_host_bind_mock(uint32_t *lapic_words, size_t lapic_word_count,
                         uint32_t *ioapic_regs, size_t ioapic_reg_count);
uint32_t apic_host_last_eoi_count(void);
uint32_t apic_host_ipi_count(void);
#endif

#endif /* ATOM_SMP_APIC_H */
