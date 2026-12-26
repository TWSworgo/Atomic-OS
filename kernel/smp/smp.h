#ifndef ATOM_SMP_H
#define ATOM_SMP_H

#include <stdint.h>
#include <stddef.h>

#define ATOM_MAX_CPUS               16
#define ATOM_IPI_VEC_RESCHED        0xF0U
#define ATOM_IPI_VEC_TLB_SHOOTDOWN  0xF1U
#define ATOM_IPI_VEC_HALT           0xF2U

typedef struct {
    uint32_t cpu_id;
    uint32_t apic_id;
    uint8_t  is_bsp;
    uint8_t  online;
    uint32_t current_tid;
    uint64_t kstack_top;
    uint64_t ticks;
    uint64_t resched_ipis;
    uint64_t tlb_shootdowns;
} atom_cpu_t;

typedef struct {
    uint32_t total_cpus;
    uint32_t online_cpus;
    uint32_t bsp_apic_id;
    uint64_t total_ipis_sent;
    uint64_t total_tlb_shootdowns;
} smp_stats_t;

void     smp_init(uint32_t bsp_apic_id);
int      smp_register_cpu(uint32_t apic_id, int is_bsp, uint64_t kstack_top, uint32_t *out_cpu_id);
int      smp_boot_ap(uint32_t cpu_id, uint8_t trampoline_page);
uint32_t smp_online_count(void);
int      smp_send_resched_ipi(uint32_t target_cpu_id);
uint32_t smp_broadcast_tlb_shootdown(uint32_t sender_cpu_id);
const atom_cpu_t *smp_get_cpu(uint32_t cpu_id);
void     smp_get_stats(smp_stats_t *out);

#endif /* ATOM_SMP_H */
