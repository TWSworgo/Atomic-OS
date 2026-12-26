#include "apic.h"

static uint64_t g_lapic_base  = ATOM_LAPIC_DEFAULT_BASE;
static uint64_t g_ioapic_base = ATOM_IOAPIC_DEFAULT_BASE;
static uint32_t g_ioapic_gsi_base = 0;

#ifdef ATOM_SMP_HOST_TEST
static uint32_t *g_mock_lapic = NULL;
static size_t    g_mock_lapic_words = 0;
static uint32_t *g_mock_ioapic_regs = NULL;
static size_t    g_mock_ioapic_count = 0;
static uint32_t  g_mock_ioapic_sel = 0;
static uint32_t  g_eoi_count = 0;
static uint32_t  g_ipi_count = 0;

void apic_host_bind_mock(uint32_t *lapic_words, size_t lapic_word_count,
                         uint32_t *ioapic_regs, size_t ioapic_reg_count) {
    g_mock_lapic        = lapic_words;
    g_mock_lapic_words  = lapic_word_count;
    g_mock_ioapic_regs  = ioapic_regs;
    g_mock_ioapic_count = ioapic_reg_count;
    g_mock_ioapic_sel   = 0;
    g_eoi_count         = 0;
    g_ipi_count         = 0;
}

uint32_t apic_host_last_eoi_count(void) { return g_eoi_count; }
uint32_t apic_host_ipi_count(void)      { return g_ipi_count; }
#endif

uint32_t lapic_read(uint32_t offset) {
#ifdef ATOM_SMP_HOST_TEST
    size_t idx = (size_t)(offset >> 2);
    if (g_mock_lapic && idx < g_mock_lapic_words) {
        return g_mock_lapic[idx];
    }
    return 0;
#else
    volatile uint32_t *reg = (volatile uint32_t *)(g_lapic_base + (uint64_t)offset);
    return *reg;
#endif
}

void lapic_write(uint32_t offset, uint32_t value) {
#ifdef ATOM_SMP_HOST_TEST
    size_t idx = (size_t)(offset >> 2);
    if (g_mock_lapic && idx < g_mock_lapic_words) {
        g_mock_lapic[idx] = value;
    }
    if (offset == LAPIC_REG_EOI)     g_eoi_count++;
    if (offset == LAPIC_REG_ICR_LOW) g_ipi_count++;
#else
    volatile uint32_t *reg = (volatile uint32_t *)(g_lapic_base + (uint64_t)offset);
    *reg = value;
#endif
}

void lapic_init(uint64_t mmio_base) {
    if (mmio_base != 0) {
        g_lapic_base = mmio_base;
    }
    /* Accept all interrupts (TPR = 0), clear errors, enable APIC with spurious vector 0xFF */
    lapic_write(LAPIC_REG_TPR, 0);
    lapic_write(LAPIC_REG_ESR, 0);
    lapic_write(LAPIC_REG_SVR, LAPIC_SVR_ENABLE | LAPIC_SPURIOUS_VECTOR);
    /* Mask LINT0/LINT1 until ACPI MADT overrides are parsed in Step 1.6 */
    lapic_write(LAPIC_REG_LVT_LINT0, LAPIC_TIMER_MASKED);
    lapic_write(LAPIC_REG_LVT_LINT1, LAPIC_TIMER_MASKED);
    lapic_write(LAPIC_REG_LVT_ERROR, LAPIC_TIMER_MASKED);
}

uint32_t lapic_get_id(void) {
    return (lapic_read(LAPIC_REG_ID) >> 24) & 0xFFU;
}

void lapic_eoi(void) {
    lapic_write(LAPIC_REG_EOI, 0);
}

void lapic_timer_setup(uint8_t vector, uint32_t initial_count, uint32_t div_cfg, int periodic) {
    lapic_write(LAPIC_REG_TIMER_DIV, div_cfg);
    uint32_t lvt = (uint32_t)vector;
    if (periodic) {
        lvt |= LAPIC_TIMER_PERIODIC;
    }
    lapic_write(LAPIC_REG_LVT_TIMER, lvt);
    lapic_write(LAPIC_REG_TIMER_INIT, initial_count);
}

void lapic_timer_mask(void) {
    uint32_t lvt = lapic_read(LAPIC_REG_LVT_TIMER);
    lapic_write(LAPIC_REG_LVT_TIMER, lvt | LAPIC_TIMER_MASKED);
}

void lapic_send_ipi(uint32_t dest_apic_id, uint32_t icr_flags, uint8_t vector) {
    lapic_write(LAPIC_REG_ICR_HIGH, (dest_apic_id & 0xFFU) << 24);
    lapic_write(LAPIC_REG_ICR_LOW, icr_flags | (uint32_t)vector);
}

void lapic_send_init(uint32_t dest_apic_id) {
    lapic_send_ipi(dest_apic_id, LAPIC_ICR_DELIV_INIT | LAPIC_ICR_LEVEL_ASSERT, 0);
}

void lapic_send_sipi(uint32_t dest_apic_id, uint8_t trampoline_page) {
    lapic_send_ipi(dest_apic_id, LAPIC_ICR_DELIV_STARTUP | LAPIC_ICR_LEVEL_ASSERT, trampoline_page);
}

/* ---- IOAPIC ---- */
uint32_t ioapic_read(uint32_t reg) {
#ifdef ATOM_SMP_HOST_TEST
    g_mock_ioapic_sel = reg;
    if (g_mock_ioapic_regs && g_mock_ioapic_sel < g_mock_ioapic_count) {
        return g_mock_ioapic_regs[g_mock_ioapic_sel];
    }
    return 0;
#else
    volatile uint32_t *sel = (volatile uint32_t *)(g_ioapic_base + IOAPIC_REG_IOREGSEL);
    volatile uint32_t *win = (volatile uint32_t *)(g_ioapic_base + IOAPIC_REG_IOWIN);
    *sel = reg;
    return *win;
#endif
}

void ioapic_write(uint32_t reg, uint32_t value) {
#ifdef ATOM_SMP_HOST_TEST
    g_mock_ioapic_sel = reg;
    if (g_mock_ioapic_regs && g_mock_ioapic_sel < g_mock_ioapic_count) {
        g_mock_ioapic_regs[g_mock_ioapic_sel] = value;
    }
#else
    volatile uint32_t *sel = (volatile uint32_t *)(g_ioapic_base + IOAPIC_REG_IOREGSEL);
    volatile uint32_t *win = (volatile uint32_t *)(g_ioapic_base + IOAPIC_REG_IOWIN);
    *sel = reg;
    *win = value;
#endif
}

uint32_t ioapic_max_redir(void) {
    uint32_t ver = ioapic_read(IOAPIC_REG_VER);
    return ((ver >> 16) & 0xFFU) + 1U;
}

void ioapic_init(uint64_t mmio_base, uint32_t gsi_base) {
    if (mmio_base != 0) {
        g_ioapic_base = mmio_base;
    }
    g_ioapic_gsi_base = gsi_base;
    uint32_t max_entries = ioapic_max_redir();
    if (max_entries > 24U) {
        max_entries = 24U;
    }
    for (uint32_t i = 0; i < max_entries; i++) {
        uint32_t reg_lo = IOAPIC_REG_REDTBL_BASE + i * 2U;
        ioapic_write(reg_lo, (uint32_t)IOAPIC_REDTBL_MASKED);
        ioapic_write(reg_lo + 1U, 0U);
    }
}

void ioapic_route_irq(uint8_t irq, uint8_t vector, uint8_t dest_apic_id, int masked) {
    uint32_t gsi_offset = (uint32_t)irq;
    if (gsi_offset >= g_ioapic_gsi_base) {
        gsi_offset -= g_ioapic_gsi_base;
    }
    uint32_t reg_lo = IOAPIC_REG_REDTBL_BASE + gsi_offset * 2U;
    uint64_t entry = (uint64_t)vector | ((uint64_t)dest_apic_id << 56);
    if (masked) {
        entry |= IOAPIC_REDTBL_MASKED;
    }
    ioapic_write(reg_lo,     (uint32_t)(entry & 0xFFFFFFFFULL));
    ioapic_write(reg_lo + 1U, (uint32_t)(entry >> 32));
}

void ioapic_set_mask(uint8_t irq, int masked) {
    uint32_t gsi_offset = (uint32_t)irq;
    if (gsi_offset >= g_ioapic_gsi_base) {
        gsi_offset -= g_ioapic_gsi_base;
    }
    uint32_t reg_lo = IOAPIC_REG_REDTBL_BASE + gsi_offset * 2U;
    uint32_t lo = ioapic_read(reg_lo);
    if (masked) {
        lo |= (uint32_t)IOAPIC_REDTBL_MASKED;
    } else {
        lo &= ~(uint32_t)IOAPIC_REDTBL_MASKED;
    }
    ioapic_write(reg_lo, lo);
}

uint64_t ioapic_read_redir(uint8_t irq) {
    uint32_t gsi_offset = (uint32_t)irq;
    if (gsi_offset >= g_ioapic_gsi_base) {
        gsi_offset -= g_ioapic_gsi_base;
    }
    uint32_t reg_lo = IOAPIC_REG_REDTBL_BASE + gsi_offset * 2U;
    uint64_t lo = (uint64_t)ioapic_read(reg_lo);
    uint64_t hi = (uint64_t)ioapic_read(reg_lo + 1U);
    return lo | (hi << 32);
}
