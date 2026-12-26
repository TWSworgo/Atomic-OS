#include <stdio.h>
#include <assert.h>
#include <string.h>

#include "apic.h"
#include "timer.h"
#include "smp.h"

static void test_lapic_and_ioapic(void) {
    uint32_t mock_lapic[256];
    uint32_t mock_ioapic[64];
    memset(mock_lapic, 0, sizeof(mock_lapic));
    memset(mock_ioapic, 0, sizeof(mock_ioapic));

    /* Set mock LAPIC ID = 2, IOAPIC VER max redir = 23 (24 entries) */
    mock_lapic[LAPIC_REG_ID >> 2] = (2U << 24);
    mock_ioapic[IOAPIC_REG_VER]   = (23U << 16) | 0x11U;

    apic_host_bind_mock(mock_lapic, 256, mock_ioapic, 64);

    lapic_init(0);
    assert(lapic_get_id() == 2U);
    assert((lapic_read(LAPIC_REG_SVR) & LAPIC_SVR_ENABLE) != 0);
    assert((lapic_read(LAPIC_REG_SVR) & 0xFFU) == LAPIC_SPURIOUS_VECTOR);

    lapic_timer_setup(0x20U, 100000U, LAPIC_TIMER_DIV_16, 1);
    assert(lapic_read(LAPIC_REG_TIMER_DIV) == LAPIC_TIMER_DIV_16);
    assert((lapic_read(LAPIC_REG_LVT_TIMER) & LAPIC_TIMER_PERIODIC) != 0);
    assert(lapic_read(LAPIC_REG_TIMER_INIT) == 100000U);

    lapic_eoi();
    assert(apic_host_last_eoi_count() == 1U);

    ioapic_init(0, 0);
    assert(ioapic_max_redir() == 24U);
    /* Route IRQ1 (keyboard) to vector 0x21 on APIC ID 2, unmasked */
    ioapic_route_irq(1, 0x21, 2, 0);
    uint64_t redir = ioapic_read_redir(1);
    assert((redir & 0xFFULL) == 0x21ULL);
    assert((redir & IOAPIC_REDTBL_MASKED) == 0ULL);
    assert(((redir >> 56) & 0xFFULL) == 2ULL);

    ioapic_set_mask(1, 1);
    assert((ioapic_read_redir(1) & IOAPIC_REDTBL_MASKED) != 0ULL);

    fprintf(stderr, "[PASS] Local APIC & IOAPIC (id=%u, redir_entries=%u)\n",
            lapic_get_id(), ioapic_max_redir());
}

static void test_hpet_and_tsc(void) {
    uint64_t mock_hpet[64];
    memset(mock_hpet, 0, sizeof(mock_hpet));

    /* 100 MHz HPET -> 10,000,000 fs per tick */
    uint64_t period_fs = 10000000ULL;
    mock_hpet[HPET_REG_CAP_ID >> 3] = (period_fs << 32) | (1ULL << 13) | (2ULL << 8);

    timer_host_bind_mock(mock_hpet, 64, 1000000ULL);

    hpet_info_t info;
    assert(hpet_init(0, &info) == 0);
    assert(info.is_64bit == 1);
    assert(info.num_timers == 3U);
    assert(info.enabled == 1);
    assert(hpet_ticks_to_ns(100ULL) == 1000ULL); /* 100 ticks @ 10 ns/tick = 1000 ns */

    /* Simulate TSC running at 3.0 GHz (3,000,000 ticks per 1 ms) */
    tsc_calibrate(3000000ULL, 1000000ULL);
    tsc_info_t tinfo;
    tsc_get_info(&tinfo);
    assert(tinfo.calibrated == 1);
    assert(tinfo.freq_hz == 3000000000ULL);

    timer_host_set_tsc(1000000ULL + 6000000ULL); /* +2 ms */
    assert(tsc_monotonic_ns() == 2000000ULL);

    fprintf(stderr, "[PASS] HPET & TSC (hpet_timers=%u, tsc_ghz=%.1f)\n",
            info.num_timers, (double)tinfo.freq_hz / 1e9);
}

static void test_smp_and_ipi(void) {
    uint32_t mock_lapic[256];
    uint32_t mock_ioapic[64];
    memset(mock_lapic, 0, sizeof(mock_lapic));
    memset(mock_ioapic, 0, sizeof(mock_ioapic));
    apic_host_bind_mock(mock_lapic, 256, mock_ioapic, 64);

    smp_init(0); /* BSP APIC ID 0 */
    uint32_t c1 = 0, c2 = 0, c3 = 0;
    assert(smp_register_cpu(1, 0, 0x300000, &c1) == 0);
    assert(smp_register_cpu(2, 0, 0x310000, &c2) == 0);
    assert(smp_register_cpu(3, 0, 0x320000, &c3) == 0);
    assert(smp_online_count() == 1U);

    /* Boot 3 APs with trampoline page 0x08 (physical 0x8000) */
    assert(smp_boot_ap(c1, 0x08) == 0);
    assert(smp_boot_ap(c2, 0x08) == 0);
    assert(smp_boot_ap(c3, 0x08) == 0);
    assert(smp_online_count() == 4U);

    /* Reschedule IPI to CPU 2 */
    assert(smp_send_resched_ipi(c2) == 0);
    assert(smp_get_cpu(c2)->resched_ipis == 1ULL);

    /* Broadcast TLB shootdown from BSP (CPU 0) to 3 APs */
    uint32_t sent = smp_broadcast_tlb_shootdown(0);
    assert(sent == 3U);

    smp_stats_t st;
    smp_get_stats(&st);
    assert(st.total_cpus == 4U);
    assert(st.online_cpus == 4U);
    assert(st.total_tlb_shootdowns == 3ULL);
    /* 3 APs * 3 (INIT+SIPI+SIPI) + 1 resched + 3 TLB = 13 IPIs */
    assert(st.total_ipis_sent == 13ULL);
    assert(apic_host_ipi_count() == 13U);

    fprintf(stderr, "[PASS] SMP & IPI (cpus=%u/%u online, ipis=%llu, tlb_shootdowns=%llu)\n",
            st.online_cpus, st.total_cpus,
            (unsigned long long)st.total_ipis_sent,
            (unsigned long long)st.total_tlb_shootdowns);
}

int main(void) {
    test_lapic_and_ioapic();
    test_hpet_and_tsc();
    test_smp_and_ipi();
    return 0;
}
