#include "pmm.h"

#define FRAME_FREE       0x01
#define FRAME_RESERVED   0x02
#define FRAME_HEAD       0x04

typedef struct {
    uint8_t  flags;
    uint8_t  order;
    uint16_t refcount;
} pmm_frame_t;

typedef struct pmm_bnode {
    struct pmm_bnode *prev;
    struct pmm_bnode *next;
    uint64_t          pfn;
} pmm_bnode_t;

static pmm_frame_t     *g_frames = NULL;
static pmm_bnode_t     *g_free_lists[PMM_NUM_ORDERS];
static uint64_t         g_free_counts[PMM_NUM_ORDERS];
static uint64_t         g_total_frames = 0;
static uint64_t         g_usable_frames = 0;
static uint64_t         g_used_frames = 0;
static pmm_phys_map_fn  g_phys_map = NULL;

static inline void *phys_to_virt(uint64_t phys) {
    if (g_phys_map) return g_phys_map(phys);
    return (void *)(uintptr_t)phys;
}

static inline uint64_t align_up(uint64_t v, uint64_t a) {
    return (v + a - 1ULL) & ~(a - 1ULL);
}

static inline uint64_t align_down(uint64_t v, uint64_t a) {
    return v & ~(a - 1ULL);
}

static void bpush(uint8_t order, uint64_t pfn) {
    pmm_bnode_t *node = (pmm_bnode_t *)phys_to_virt(pfn << PMM_PAGE_SHIFT);
    node->prev = NULL;
    node->next = g_free_lists[order];
    node->pfn  = pfn;
    if (g_free_lists[order]) g_free_lists[order]->prev = node;
    g_free_lists[order] = node;
    g_free_counts[order]++;
    g_frames[pfn].flags = (uint8_t)(FRAME_FREE | FRAME_HEAD);
    g_frames[pfn].order = order;
    g_frames[pfn].refcount = 0;
}

static void bremove(uint8_t order, uint64_t pfn) {
    pmm_bnode_t *node = (pmm_bnode_t *)phys_to_virt(pfn << PMM_PAGE_SHIFT);
    if (node->prev) node->prev->next = node->next;
    else if (g_free_lists[order] == node) g_free_lists[order] = node->next;
    if (node->next) node->next->prev = node->prev;
    node->prev = NULL;
    node->next = NULL;
    if (g_free_counts[order] > 0) g_free_counts[order]--;
}

static uint64_t bpop(uint8_t order) {
    pmm_bnode_t *node = g_free_lists[order];
    if (!node) return UINT64_MAX;
    uint64_t pfn = node->pfn;
    g_free_lists[order] = node->next;
    if (node->next) node->next->prev = NULL;
    node->prev = NULL;
    node->next = NULL;
    if (g_free_counts[order] > 0) g_free_counts[order]--;
    return pfn;
}

void pmm_set_phys_map_fn(pmm_phys_map_fn fn) { g_phys_map = fn; }

uint64_t pmm_metadata_bytes(uint64_t max_phys_addr) {
    return align_up((max_phys_addr >> PMM_PAGE_SHIFT) * sizeof(pmm_frame_t), PMM_PAGE_SIZE);
}

int pmm_init(const pmm_mmap_entry_t *entries, size_t entry_count,
             uint64_t meta_base, uint64_t max_phys_addr) {
    if (!entries || entry_count == 0 || max_phys_addr < PMM_PAGE_SIZE) return -1;
    g_total_frames = max_phys_addr >> PMM_PAGE_SHIFT;
    g_usable_frames = 0;
    g_used_frames = 0;
    for (int i = 0; i < PMM_NUM_ORDERS; i++) {
        g_free_lists[i] = NULL;
        g_free_counts[i] = 0;
    }

    uint64_t meta_phys = align_up(meta_base, PMM_PAGE_SIZE);
    uint64_t meta_size = pmm_metadata_bytes(max_phys_addr);
    g_frames = (pmm_frame_t *)phys_to_virt(meta_phys);

    for (uint64_t i = 0; i < g_total_frames; i++) {
        g_frames[i].flags = FRAME_RESERVED;
        g_frames[i].order = 0;
        g_frames[i].refcount = 0;
    }

    for (size_t e = 0; e < entry_count; e++) {
        if (entries[e].type != PMM_MEM_AVAILABLE || entries[e].length == 0) continue;
        uint64_t start = align_up(entries[e].base, PMM_PAGE_SIZE);
        uint64_t end   = align_down(entries[e].base + entries[e].length, PMM_PAGE_SIZE);
        if (end > max_phys_addr) end = align_down(max_phys_addr, PMM_PAGE_SIZE);
        if (end <= start) continue;
        for (uint64_t pfn = start >> PMM_PAGE_SHIFT; pfn < (end >> PMM_PAGE_SHIFT); pfn++) {
            g_frames[pfn].flags = 0;
            g_frames[pfn].order = 0;
            g_frames[pfn].refcount = 0;
        }
    }

    pmm_reserve_region(0, PMM_PAGE_SIZE);
    pmm_reserve_region(meta_phys, meta_size);

    uint64_t pfn = 0;
    while (pfn < g_total_frames) {
        if (g_frames[pfn].flags & FRAME_RESERVED) { pfn++; continue; }
        uint8_t order = PMM_MAX_ORDER;
        while (order > 0) {
            uint64_t span = 1ULL << order;
            if ((pfn & (span - 1ULL)) == 0 && (pfn + span) <= g_total_frames) {
                int all_free = 1;
                for (uint64_t k = 0; k < span; k++) {
                    if (g_frames[pfn + k].flags & FRAME_RESERVED) { all_free = 0; break; }
                }
                if (all_free) break;
            }
            order--;
        }
        uint64_t span = 1ULL << order;
        for (uint64_t k = 1; k < span; k++) {
            g_frames[pfn + k].flags = 0;
            g_frames[pfn + k].order = order;
            g_frames[pfn + k].refcount = 0;
        }
        bpush(order, pfn);
        g_usable_frames += span;
        pfn += span;
    }
    return 0;
}

void pmm_reserve_region(uint64_t base, uint64_t size) {
    if (!g_frames || size == 0) return;
    uint64_t pfn_s = align_down(base, PMM_PAGE_SIZE) >> PMM_PAGE_SHIFT;
    uint64_t pfn_e = align_up(base + size, PMM_PAGE_SIZE) >> PMM_PAGE_SHIFT;
    if (pfn_e > g_total_frames) pfn_e = g_total_frames;
    for (uint64_t pfn = pfn_s; pfn < pfn_e; pfn++) {
        g_frames[pfn].flags = FRAME_RESERVED;
        g_frames[pfn].order = 0;
        g_frames[pfn].refcount = 0;
    }
}

uint64_t pmm_alloc_order(uint8_t order) {
    if (!g_frames || order > PMM_MAX_ORDER) return 0;
    uint8_t found = order;
    while (found <= PMM_MAX_ORDER && !g_free_lists[found]) found++;
    if (found > PMM_MAX_ORDER) return 0;
    uint64_t pfn = bpop(found);
    if (pfn == UINT64_MAX) return 0;
    while (found > order) {
        found--;
        bpush(found, pfn + (1ULL << found));
    }
    uint64_t span = 1ULL << order;
    g_frames[pfn].flags = FRAME_HEAD;
    g_frames[pfn].order = order;
    g_frames[pfn].refcount = 1;
    for (uint64_t k = 1; k < span; k++) {
        g_frames[pfn + k].flags = 0;
        g_frames[pfn + k].order = order;
        g_frames[pfn + k].refcount = 1;
    }
    g_used_frames += span;
    return pfn << PMM_PAGE_SHIFT;
}

void pmm_free_order(uint64_t phys_addr, uint8_t order) {
    if (!g_frames || order > PMM_MAX_ORDER || (phys_addr & (PMM_PAGE_SIZE - 1ULL))) return;
    uint64_t pfn = phys_addr >> PMM_PAGE_SHIFT;
    if (pfn >= g_total_frames) return;
    if ((g_frames[pfn].flags & (FRAME_FREE | FRAME_RESERVED)) ||
        !(g_frames[pfn].flags & FRAME_HEAD) || g_frames[pfn].order != order) return;

    uint64_t span = 1ULL << order;
    if (g_used_frames >= span) g_used_frames -= span;

    while (order < PMM_MAX_ORDER) {
        uint64_t buddy = pfn ^ (1ULL << order);
        if (buddy >= g_total_frames) break;
        if (!(g_frames[buddy].flags & FRAME_FREE) ||
            !(g_frames[buddy].flags & FRAME_HEAD) || g_frames[buddy].order != order) break;
        bremove(order, buddy);
        if (buddy < pfn) pfn = buddy;
        order++;
    }
    span = 1ULL << order;
    for (uint64_t k = 1; k < span; k++) {
        g_frames[pfn + k].flags = 0;
        g_frames[pfn + k].order = order;
        g_frames[pfn + k].refcount = 0;
    }
    bpush(order, pfn);
}

uint64_t pmm_alloc_page(void) { return pmm_alloc_order(0); }
void pmm_free_page(uint64_t phys_addr) { pmm_free_order(phys_addr, 0); }

uint16_t pmm_ref_inc(uint64_t phys_addr) {
    if (!g_frames) return 0;
    uint64_t pfn = phys_addr >> PMM_PAGE_SHIFT;
    if (pfn >= g_total_frames || (g_frames[pfn].flags & FRAME_RESERVED)) return 0;
    if (g_frames[pfn].refcount < UINT16_MAX) g_frames[pfn].refcount++;
    return g_frames[pfn].refcount;
}

uint16_t pmm_ref_dec(uint64_t phys_addr) {
    if (!g_frames) return 0;
    uint64_t pfn = phys_addr >> PMM_PAGE_SHIFT;
    if (pfn >= g_total_frames || (g_frames[pfn].flags & (FRAME_FREE | FRAME_RESERVED))) return 0;
    if (g_frames[pfn].refcount > 0) g_frames[pfn].refcount--;
    uint16_t left = g_frames[pfn].refcount;
    if (left == 0) pmm_free_order(pfn << PMM_PAGE_SHIFT, g_frames[pfn].order);
    return left;
}

uint16_t pmm_ref_get(uint64_t phys_addr) {
    if (!g_frames) return 0;
    uint64_t pfn = phys_addr >> PMM_PAGE_SHIFT;
    return (pfn < g_total_frames) ? g_frames[pfn].refcount : 0;
}

void pmm_get_stats(pmm_stats_t *out) {
    if (!out) return;
    out->total_frames = g_total_frames;
    out->usable_frames = g_usable_frames;
    out->used_frames = g_used_frames;
    out->free_frames = (g_usable_frames >= g_used_frames) ? (g_usable_frames - g_used_frames) : 0;
    out->total_bytes = g_usable_frames * PMM_PAGE_SIZE;
    out->used_bytes = g_used_frames * PMM_PAGE_SIZE;
    out->free_bytes = out->free_frames * PMM_PAGE_SIZE;
    for (int i = 0; i < PMM_NUM_ORDERS; i++) out->free_blocks[i] = g_free_counts[i];
}

uint64_t pmm_total_kb(void) { return (g_usable_frames * PMM_PAGE_SIZE) >> 10; }
uint64_t pmm_used_kb(void)  { return (g_used_frames * PMM_PAGE_SIZE) >> 10; }
uint64_t pmm_free_kb(void)  {
    uint64_t f = (g_usable_frames >= g_used_frames) ? (g_usable_frames - g_used_frames) : 0;
    return (f * PMM_PAGE_SIZE) >> 10;
}
