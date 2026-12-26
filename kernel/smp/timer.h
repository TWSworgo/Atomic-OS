#ifndef ATOM_SMP_TIMER_H
#define ATOM_SMP_TIMER_H

#include <stdint.h>
#include <stddef.h>

#define ATOM_HPET_DEFAULT_BASE      0xFED00000ULL

/* HPET MMIO register offsets */
#define HPET_REG_CAP_ID             0x000
#define HPET_REG_GEN_CONFIG         0x010
#define HPET_REG_GEN_INT_STATUS     0x020
#define HPET_REG_MAIN_COUNTER       0x0F0

#define HPET_CFG_ENABLE             (1ULL << 0)
#define HPET_CFG_LEGACY_RT          (1ULL << 1)

typedef struct {
    uint64_t mmio_base;
    uint64_t period_fs;     /* Femtoseconds per HPET tick (1e-15 s) */
    uint32_t num_timers;
    int      is_64bit;
    int      enabled;
} hpet_info_t;

typedef struct {
    uint64_t freq_hz;       /* Calibrated TSC frequency in Hz */
    uint64_t start_tsc;
    int      calibrated;
} tsc_info_t;

/* HPET API */
int      hpet_init(uint64_t mmio_base, hpet_info_t *out_info);
uint64_t hpet_read_counter(void);
void     hpet_set_enabled(int enabled);
uint64_t hpet_ticks_to_ns(uint64_t ticks);

/* TSC API */
uint64_t atom_rdtsc(void);
void     tsc_calibrate(uint64_t elapsed_tsc, uint64_t elapsed_ns);
uint64_t tsc_ticks_to_ns(uint64_t delta_tsc);
uint64_t tsc_monotonic_ns(void);
void     tsc_get_info(tsc_info_t *out_info);

#ifdef ATOM_SMP_HOST_TEST
void timer_host_bind_mock(uint64_t *hpet_qwords, size_t count, uint64_t fake_tsc);
void timer_host_set_tsc(uint64_t fake_tsc);
#endif

#endif /* ATOM_SMP_TIMER_H */
