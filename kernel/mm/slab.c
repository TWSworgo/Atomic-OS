#include "slab.h"
#include "pmm.h"

#define SLAB_MAGIC      0x51AB42A0U
#define SLAB_LARGE_TAG  0xFFFFFFFFU

static const uint16_t g_classes[SLAB_NUM_CLASSES] = {
    16, 32, 64, 128, 256, 512, 1024, 2048
};

typedef struct slab_obj_hdr {
    uint32_t magic;
    uint32_t class_idx;
    uint64_t phys_or_order;
    uint64_t req_size;
} slab_obj_hdr_t;

typedef struct slab_free_node {
    struct slab_free_node *next;
} slab_free_node_t;

static slab_free_node_t *g_caches[SLAB_NUM_CLASSES];
static slab_stats_t      g_stats;
static pmm_phys_map_fn   g_slab_phys_map = NULL;

static inline void *s_p2v(uint64_t phys) {
    if (g_slab_phys_map) return g_slab_phys_map(phys);
    return (void *)(uintptr_t)phys;
}

static void mem_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) p[i] = 0;
}

static void mem_copy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
}

void slab_init(void) {
    for (int i = 0; i < SLAB_NUM_CLASSES; i++) g_caches[i] = NULL;
    mem_zero(&g_stats, sizeof(g_stats));
}

void slab_set_phys_map_fn(pmm_phys_map_fn fn) { g_slab_phys_map = fn; }

static int find_class(size_t size) {
    for (int i = 0; i < SLAB_NUM_CLASSES; i++) {
        if (size <= g_classes[i]) return i;
    }
    return -1;
}

static int slab_grow(int cls) {
    uint64_t phys = pmm_alloc_page();
    if (!phys) return -1;
    uint8_t *page = (uint8_t *)s_p2v(phys);
    size_t stride = sizeof(slab_obj_hdr_t) + g_classes[cls];
    size_t count = PMM_PAGE_SIZE / stride;
    if (count == 0) { pmm_free_page(phys); return -1; }
    for (size_t i = 0; i < count; i++) {
        slab_obj_hdr_t *hdr = (slab_obj_hdr_t *)(page + i * stride);
        hdr->magic = SLAB_MAGIC;
        hdr->class_idx = (uint32_t)cls;
        hdr->phys_or_order = phys;
        hdr->req_size = g_classes[cls];
        slab_free_node_t *node = (slab_free_node_t *)(hdr + 1);
        node->next = g_caches[cls];
        g_caches[cls] = node;
    }
    return 0;
}

static uint8_t order_for_bytes(size_t bytes) {
    uint64_t pages = (bytes + PMM_PAGE_SIZE - 1ULL) >> PMM_PAGE_SHIFT;
    uint8_t order = 0;
    while ((1ULL << order) < pages && order < PMM_MAX_ORDER) order++;
    return order;
}

void *slab_alloc(size_t size) {
    if (size == 0) return NULL;
    int cls = find_class(size);
    if (cls >= 0) {
        if (!g_caches[cls] && slab_grow(cls) != 0) return NULL;
        slab_free_node_t *node = g_caches[cls];
        g_caches[cls] = node->next;
        slab_obj_hdr_t *hdr = ((slab_obj_hdr_t *)node) - 1;
        hdr->magic = SLAB_MAGIC;
        hdr->class_idx = (uint32_t)cls;
        hdr->req_size = size;
        g_stats.active_allocs++;
        g_stats.total_allocs++;
        g_stats.used_bytes += g_classes[cls];
        return (void *)node;
    }
    uint8_t order = order_for_bytes(sizeof(slab_obj_hdr_t) + size);
    uint64_t phys = pmm_alloc_order(order);
    if (!phys) return NULL;
    slab_obj_hdr_t *hdr = (slab_obj_hdr_t *)s_p2v(phys);
    hdr->magic = SLAB_MAGIC;
    hdr->class_idx = SLAB_LARGE_TAG;
    hdr->phys_or_order = ((uint64_t)order << 56) | (phys & 0x00FFFFFFFFFFFFFFULL);
    hdr->req_size = size;
    g_stats.active_allocs++;
    g_stats.total_allocs++;
    g_stats.large_alloc_bytes += (1ULL << order) * PMM_PAGE_SIZE;
    g_stats.used_bytes += (1ULL << order) * PMM_PAGE_SIZE;
    return (void *)(hdr + 1);
}

void *slab_calloc(size_t count, size_t size) {
    if (count == 0 || size == 0 || count > (SIZE_MAX / size)) return NULL;
    size_t total = count * size;
    void *ptr = slab_alloc(total);
    if (ptr) mem_zero(ptr, total);
    return ptr;
}

void *slab_realloc(void *ptr, size_t new_size) {
    if (!ptr) return slab_alloc(new_size);
    if (new_size == 0) { slab_free(ptr); return NULL; }
    slab_obj_hdr_t *hdr = ((slab_obj_hdr_t *)ptr) - 1;
    if (hdr->magic != SLAB_MAGIC) return NULL;
    if (hdr->class_idx < SLAB_NUM_CLASSES && new_size <= g_classes[hdr->class_idx]) {
        hdr->req_size = new_size;
        return ptr;
    }
    void *fresh = slab_alloc(new_size);
    if (!fresh) return NULL;
    mem_copy(fresh, ptr, hdr->req_size < new_size ? hdr->req_size : new_size);
    slab_free(ptr);
    return fresh;
}

void slab_free(void *ptr) {
    if (!ptr) return;
    slab_obj_hdr_t *hdr = ((slab_obj_hdr_t *)ptr) - 1;
    if (hdr->magic != SLAB_MAGIC) return;
    if (hdr->class_idx < SLAB_NUM_CLASSES) {
        uint32_t cls = hdr->class_idx;
        slab_free_node_t *node = (slab_free_node_t *)ptr;
        node->next = g_caches[cls];
        g_caches[cls] = node;
        if (g_stats.active_allocs > 0) g_stats.active_allocs--;
        g_stats.total_frees++;
        if (g_stats.used_bytes >= g_classes[cls]) g_stats.used_bytes -= g_classes[cls];
        return;
    }
    if (hdr->class_idx == SLAB_LARGE_TAG) {
        uint8_t order = (uint8_t)(hdr->phys_or_order >> 56);
        uint64_t phys = hdr->phys_or_order & 0x00FFFFFFFFFFFFFFULL;
        uint64_t bytes = (1ULL << order) * PMM_PAGE_SIZE;
        hdr->magic = 0;
        pmm_free_order(phys, order);
        if (g_stats.active_allocs > 0) g_stats.active_allocs--;
        g_stats.total_frees++;
        if (g_stats.large_alloc_bytes >= bytes) g_stats.large_alloc_bytes -= bytes;
        if (g_stats.used_bytes >= bytes) g_stats.used_bytes -= bytes;
    }
}

void slab_get_stats(slab_stats_t *out) {
    if (out) *out = g_stats;
}
