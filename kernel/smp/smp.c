#include "smp.h"
#include "apic.h"

static atom_cpu_t g_cpus[ATOM_MAX_CPUS];
static uint32_t   g_cpu_count = 0;
static uint32_t   g_bsp_apic_id = 0;
static uint64_t   g_total_ipis = 0;
static uint64_t   g_total_tlb_shootdowns = 0;

static void s_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) p[i] = 0;
}

void smp_init(uint32_t bsp_apic_id) {
    s_zero(g_cpus, sizeof(g_cpus));
    g_cpu_count            = 0;
    g_bsp_apic_id          = bsp_apic_id;
    g_total_ipis           = 0;
    g_total_tlb_shootdowns = 0;

    /* Automatically register the Bootstrap Processor (BSP) as online CPU 0 */
    uint32_t bsp_id = 0;
    smp_register_cpu(bsp_apic_id, 1, 0, &bsp_id);
}

int smp_register_cpu(uint32_t apic_id, int is_bsp, uint64_t kstack_top, uint32_t *out_cpu_id) {
    if (g_cpu_count >= ATOM_MAX_CPUS) {
        return -1;
    }
    for (uint32_t i = 0; i < g_cpu_count; i++) {
        if (g_cpus[i].apic_id == apic_id) {
            return -1; /* Duplicate APIC ID */
        }
    }

    uint32_t id = g_cpu_count++;
    atom_cpu_t *c = &g_cpus[id];
    s_zero(c, sizeof(*c));
    c->cpu_id     = id;
    c->apic_id    = apic_id;
    c->is_bsp     = is_bsp ? 1U : 0U;
    c->online     = is_bsp ? 1U : 0U;
    c->kstack_top = kstack_top;

    if (out_cpu_id) *out_cpu_id = id;
    return 0;
}

int smp_boot_ap(uint32_t cpu_id, uint8_t trampoline_page) {
    if (cpu_id >= g_cpu_count) return -1;
    atom_cpu_t *c = &g_cpus[cpu_id];
    if (c->online) return 0;

    /* Standard Intel/AMD MP INIT-SIPI-SIPI wakeup sequence */
    lapic_send_init(c->apic_id);
    g_total_ipis++;

    lapic_send_sipi(c->apic_id, trampoline_page);
    g_total_ipis++;

    lapic_send_sipi(c->apic_id, trampoline_page);
    g_total_ipis++;

    c->online = 1U;
    return 0;
}

uint32_t smp_online_count(void) {
    uint32_t count = 0;
    for (uint32_t i = 0; i < g_cpu_count; i++) {
        if (g_cpus[i].online) count++;
    }
    return count;
}

int smp_send_resched_ipi(uint32_t target_cpu_id) {
    if (target_cpu_id >= g_cpu_count) return -1;
    atom_cpu_t *c = &g_cpus[target_cpu_id];
    if (!c->online) return -1;

    lapic_send_ipi(c->apic_id, LAPIC_ICR_DELIV_FIXED | LAPIC_ICR_LEVEL_ASSERT, ATOM_IPI_VEC_RESCHED);
    c->resched_ipis++;
    g_total_ipis++;
    return 0;
}

uint32_t smp_broadcast_tlb_shootdown(uint32_t sender_cpu_id) {
    uint32_t sent = 0;
    for (uint32_t i = 0; i < g_cpu_count; i++) {
        if (i == sender_cpu_id || !g_cpus[i].online) continue;
        lapic_send_ipi(g_cpus[i].apic_id,
                       LAPIC_ICR_DELIV_FIXED | LAPIC_ICR_LEVEL_ASSERT,
                       ATOM_IPI_VEC_TLB_SHOOTDOWN);
        g_cpus[i].tlb_shootdowns++;
        g_total_ipis++;
        g_total_tlb_shootdowns++;
        sent++;
    }
    return sent;
}

const atom_cpu_t *smp_get_cpu(uint32_t cpu_id) {
    if (cpu_id >= g_cpu_count) return NULL;
    return &g_cpus[cpu_id];
}

void smp_get_stats(smp_stats_t *out) {
    if (!out) return;
    out->total_cpus           = g_cpu_count;
    out->online_cpus          = smp_online_count();
    out->bsp_apic_id          = g_bsp_apic_id;
    out->total_ipis_sent      = g_total_ipis;
    out->total_tlb_shootdowns = g_total_tlb_shootdowns;
}
