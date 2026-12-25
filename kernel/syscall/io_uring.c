#include "io_uring.h"
#include "../mm/slab.h"
#include "../mm/pmm.h"

static int is_power_of_two(uint32_t x) {
    return x != 0 && (x & (x - 1U)) == 0;
}

int atom_uring_setup(atom_uring_t *ring, uint32_t entries) {
    if (!ring || !is_power_of_two(entries) || entries > ATOM_IORING_MAX_ENTRIES) return -1;
    atom_sqe_t *sq = (atom_sqe_t *)slab_calloc(entries, sizeof(atom_sqe_t));
    atom_cqe_t *cq = (atom_cqe_t *)slab_calloc(entries, sizeof(atom_cqe_t));
    if (!sq || !cq) {
        if (sq) slab_free(sq);
        if (cq) slab_free(cq);
        return -1;
    }
    ring->sq_head = ring->sq_tail = 0;
    ring->cq_head = ring->cq_tail = 0;
    ring->sq_mask = ring->cq_mask = entries - 1U;
    ring->ring_size = entries;
    ring->total_submitted = ring->total_completed = ring->dropped_cqes = 0;
    ring->sq = sq;
    ring->cq = cq;
    return 0;
}

void atom_uring_destroy(atom_uring_t *ring) {
    if (!ring) return;
    if (ring->sq) slab_free(ring->sq);
    if (ring->cq) slab_free(ring->cq);
    ring->sq = NULL;
    ring->cq = NULL;
    ring->ring_size = 0;
    ring->sq_head = ring->sq_tail = 0;
    ring->cq_head = ring->cq_tail = 0;
}

uint32_t atom_uring_sq_pending(const atom_uring_t *ring) { return ring ? (ring->sq_tail - ring->sq_head) : 0; }
uint32_t atom_uring_cq_ready(const atom_uring_t *ring)   { return ring ? (ring->cq_tail - ring->cq_head) : 0; }

int atom_uring_push_sqe(atom_uring_t *ring, const atom_sqe_t *sqe) {
    if (!ring || !sqe || !ring->sq || atom_uring_sq_pending(ring) >= ring->ring_size) return -1;
    ring->sq[ring->sq_tail & ring->sq_mask] = *sqe;
    ring->sq_tail++;
    return 0;
}

static void post_cqe(atom_uring_t *ring, uint64_t user_data, int32_t res, uint32_t flags) {
    if (atom_uring_cq_ready(ring) >= ring->ring_size) { ring->dropped_cqes++; return; }
    uint32_t idx = ring->cq_tail & ring->cq_mask;
    ring->cq[idx].user_data = user_data;
    ring->cq[idx].res = res;
    ring->cq[idx].flags = flags;
    ring->cq_tail++;
    ring->total_completed++;
}

uint32_t atom_uring_submit(atom_uring_t *ring, uint32_t max_submit) {
    if (!ring || !ring->sq || !ring->cq) return 0;
    uint32_t done = 0;
    while (done < max_submit && atom_uring_sq_pending(ring) > 0) {
        atom_sqe_t sqe = ring->sq[ring->sq_head & ring->sq_mask];
        ring->sq_head++;
        ring->total_submitted++;
        int32_t res = 0;
        switch (sqe.opcode) {
            case ATOM_IORING_OP_NOP: res = 0; break;
            case ATOM_IORING_OP_MEM_STATS: res = (int32_t)pmm_free_kb(); break;
            case ATOM_IORING_OP_ZERO_BUF:
                if (sqe.addr && sqe.len > 0) {
                    uint8_t *p = (uint8_t *)(uintptr_t)sqe.addr;
                    for (uint32_t i = 0; i < sqe.len; i++) p[i] = 0;
                    res = (int32_t)sqe.len;
                } else res = -22;
                break;
            case ATOM_IORING_OP_COPY_BUF:
                if (sqe.addr && sqe.off && sqe.len > 0) {
                    const uint8_t *src = (const uint8_t *)(uintptr_t)sqe.addr;
                    uint8_t *dst = (uint8_t *)(uintptr_t)sqe.off;
                    for (uint32_t i = 0; i < sqe.len; i++) dst[i] = src[i];
                    res = (int32_t)sqe.len;
                } else res = -22;
                break;
            default: res = -38; break;
        }
        post_cqe(ring, sqe.user_data, res, 0);
        done++;
    }
    return done;
}

int atom_uring_pop_cqe(atom_uring_t *ring, atom_cqe_t *out_cqe) {
    if (!ring || !out_cqe || !ring->cq || atom_uring_cq_ready(ring) == 0) return 0;
    *out_cqe = ring->cq[ring->cq_head & ring->cq_mask];
    ring->cq_head++;
    return 1;
}
