#include "timer.h"

static hpet_info_t g_hpet;
static tsc_info_t  g_tsc;

#ifdef ATOM_SMP_HOST_TEST
static uint64_t *g_mock_hpet = NULL;
static size_t    g_mock_hpet_count = 0;
static uint64_t  g_mock_tsc = 0;

void timer_host_bind_mock(uint64_t *hpet_qwords, size_t count, uint64_t fake_tsc) {
    g_mock_hpet       = hpet_qwords;
    g_mock_hpet_count = count;
    g_mock_tsc        = fake_tsc;
}

void timer_host_set_tsc(uint64_t fake_tsc) {
    g_mock_tsc = fake_tsc;
}
#endif

static uint64_t hpet_read64(uint32_t offset) {
#ifdef ATOM_SMP_HOST_TEST
    size_t idx = (size_t)(offset >> 3);
    if (g_mock_hpet && idx < g_mock_hpet_count) {
        return g_mock_hpet[idx];
    }
    return 0;
#else
    volatile uint64_t *reg = (volatile uint64_t *)(g_hpet.mmio_base + (uint64_t)offset);
    return *reg;
#endif
}

static void hpet_write64(uint32_t offset, uint64_t value) {
#ifdef ATOM_SMP_HOST_TEST
    size_t idx = (size_t)(offset >> 3);
    if (g_mock_hpet && idx < g_mock_hpet_count) {
        g_mock_hpet[idx] = value;
    }
#else
    volatile uint64_t *reg = (volatile uint64_t *)(g_hpet.mmio_base + (uint64_t)offset);
    *reg = value;
#endif
}

int hpet_init(uint64_t mmio_base, hpet_info_t *out_info) {
    g_hpet.mmio_base  = (mmio_base != 0) ? mmio_base : ATOM_HPET_DEFAULT_BASE;
    uint64_t cap      = hpet_read64(HPET_REG_CAP_ID);
    uint64_t period   = (cap >> 32) & 0xFFFFFFFFULL;

    if (period == 0 || period > 100000000ULL) {
        /* Invalid HPET counter period (> 100 ns per tick or zero) */
        g_hpet.enabled = 0;
        return -1;
    }

    g_hpet.period_fs  = period;
    g_hpet.num_timers = (uint32_t)(((cap >> 8) & 0x1FU) + 1U);
    g_hpet.is_64bit   = (cap & (1ULL << 13)) ? 1 : 0;

    /* Reset main counter while disabled, then enable */
    hpet_write64(HPET_REG_GEN_CONFIG, 0ULL);
    hpet_write64(HPET_REG_MAIN_COUNTER, 0ULL);
    hpet_write64(HPET_REG_GEN_CONFIG, HPET_CFG_ENABLE);
    g_hpet.enabled = 1;

    if (out_info) {
        *out_info = g_hpet;
    }
    return 0;
}

uint64_t hpet_read_counter(void) {
    return hpet_read64(HPET_REG_MAIN_COUNTER);
}

void hpet_set_enabled(int enabled) {
    uint64_t cfg = hpet_read64(HPET_REG_GEN_CONFIG);
    if (enabled) {
        cfg |= HPET_CFG_ENABLE;
        g_hpet.enabled = 1;
    } else {
        cfg &= ~HPET_CFG_ENABLE;
        g_hpet.enabled = 0;
    }
    hpet_write64(HPET_REG_GEN_CONFIG, cfg);
}

uint64_t hpet_ticks_to_ns(uint64_t ticks) {
    if (g_hpet.period_fs == 0) return 0;
    /* ns = ticks * period_fs / 1,000,000 (avoid overflow using __uint128_t) */
    __uint128_t num = (__uint128_t)ticks * (__uint128_t)g_hpet.period_fs;
    return (uint64_t)(num / 1000000ULL);
}

uint64_t atom_rdtsc(void) {
#if defined(__x86_64__) && !defined(ATOM_SMP_HOST_TEST)
    uint32_t lo = 0, hi = 0;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | (uint64_t)lo;
#elif defined(ATOM_SMP_HOST_TEST)
    return g_mock_tsc;
#else
    return 0;
#endif
}

void tsc_calibrate(uint64_t elapsed_tsc, uint64_t elapsed_ns) {
    if (elapsed_ns == 0 || elapsed_tsc == 0) {
        g_tsc.calibrated = 0;
        return;
    }
    __uint128_t num = (__uint128_t)elapsed_tsc * 1000000000ULL;
    g_tsc.freq_hz    = (uint64_t)(num / elapsed_ns);
    g_tsc.start_tsc  = atom_rdtsc();
    g_tsc.calibrated = 1;
}

uint64_t tsc_ticks_to_ns(uint64_t delta_tsc) {
    if (!g_tsc.calibrated || g_tsc.freq_hz == 0) return 0;
    __uint128_t num = (__uint128_t)delta_tsc * 1000000000ULL;
    return (uint64_t)(num / g_tsc.freq_hz);
}

uint64_t tsc_monotonic_ns(void) {
    uint64_t now = atom_rdtsc();
    if (!g_tsc.calibrated || now < g_tsc.start_tsc) return 0;
    return tsc_ticks_to_ns(now - g_tsc.start_tsc);
}

void tsc_get_info(tsc_info_t *out_info) {
    if (out_info) {
        *out_info = g_tsc;
    }
}
