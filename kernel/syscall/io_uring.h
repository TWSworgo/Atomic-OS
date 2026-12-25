#ifndef ATOM_IO_URING_H
#define ATOM_IO_URING_H

#include <stdint.h>
#include <stddef.h>

#define ATOM_IORING_OP_NOP        0
#define ATOM_IORING_OP_MEM_STATS  1
#define ATOM_IORING_OP_ZERO_BUF   2
#define ATOM_IORING_OP_COPY_BUF   3

#define ATOM_IORING_MAX_ENTRIES   64

typedef struct {
    uint8_t  opcode;
    uint8_t  flags;
    uint16_t ioprio;
    uint32_t fd;
    uint64_t addr;
    uint64_t off;
    uint32_t len;
    uint32_t rw_flags;
    uint64_t user_data;
} atom_sqe_t;

typedef struct {
    uint64_t user_data;
    int32_t  res;
    uint32_t flags;
} atom_cqe_t;

typedef struct {
    uint32_t   sq_head;
    uint32_t   sq_tail;
    uint32_t   sq_mask;
    uint32_t   cq_head;
    uint32_t   cq_tail;
    uint32_t   cq_mask;
    uint32_t   ring_size;
    uint64_t   total_submitted;
    uint64_t   total_completed;
    uint64_t   dropped_cqes;
    atom_sqe_t *sq;
    atom_cqe_t *cq;
} atom_uring_t;

int      atom_uring_setup(atom_uring_t *ring, uint32_t entries);
void     atom_uring_destroy(atom_uring_t *ring);
int      atom_uring_push_sqe(atom_uring_t *ring, const atom_sqe_t *sqe);
uint32_t atom_uring_submit(atom_uring_t *ring, uint32_t max_submit);
int      atom_uring_pop_cqe(atom_uring_t *ring, atom_cqe_t *out_cqe);
uint32_t atom_uring_sq_pending(const atom_uring_t *ring);
uint32_t atom_uring_cq_ready(const atom_uring_t *ring);

#endif /* ATOM_IO_URING_H */
