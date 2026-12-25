#ifndef ATOM_MM_SLAB_H
#define ATOM_MM_SLAB_H

#include <stdint.h>
#include <stddef.h>

#define SLAB_NUM_CLASSES 8  /* 16, 32, 64, 128, 256, 512, 1024, 2048 bytes */

typedef struct {
    uint64_t active_allocs;
    uint64_t total_allocs;
    uint64_t total_frees;
    uint64_t used_bytes;
    uint64_t large_alloc_bytes;
} slab_stats_t;

void slab_init(void);
void *slab_alloc(size_t size);
void *slab_calloc(size_t count, size_t size);
void *slab_realloc(void *ptr, size_t new_size);
void slab_free(void *ptr);
void slab_get_stats(slab_stats_t *out);

#endif /* ATOM_MM_SLAB_H */
