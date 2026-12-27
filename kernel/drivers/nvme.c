#include "nvme.h"

#ifdef ATOM_STORAGE_HOST_TEST
static nvme_mmio_read32_fn  g_r32 = NULL;
static nvme_mmio_write32_fn g_w32 = NULL;

void nvme_host_bind_mmio(nvme_mmio_read32_fn rfn, nvme_mmio_write32_fn wfn) {
    g_r32 = rfn;
    g_w32 = wfn;
}
#endif

static uint32_t mmio_read32(const nvme_ctrl_t *ctrl, uint32_t offset) {
#ifdef ATOM_STORAGE_HOST_TEST
    (void)ctrl;
    return g_r32 ? g_r32(offset) : 0U;
#else
    volatile uint32_t *p = (volatile uint32_t *)(ctrl->mmio_base + (uint64_t)offset);
    return *p;
#endif
}

static void mmio_write32(const nvme_ctrl_t *ctrl, uint32_t offset, uint32_t val) {
#ifdef ATOM_STORAGE_HOST_TEST
    (void)ctrl;
    if (g_w32) g_w32(offset, val);
#else
    volatile uint32_t *p = (volatile uint32_t *)(ctrl->mmio_base + (uint64_t)offset);
    *p = val;
#endif
}

static void n_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) p[i] = 0;
}

int nvme_ctrl_init(nvme_ctrl_t *ctrl, uint64_t mmio_base) {
    if (!ctrl) return -1;
    n_zero(ctrl, sizeof(*ctrl));
    ctrl->mmio_base = mmio_base;

    uint32_t cap_hi = mmio_read32(ctrl, NVME_REG_CAP + 4);
    uint32_t dstrd  = cap_hi & 0x0FU; /* bits 35:32 of CAP */
    ctrl->doorbell_stride_bytes = 4U << dstrd;
    ctrl->version = mmio_read32(ctrl, NVME_REG_VS);

    /* Configure I/O Queue 1 */
    ctrl->ioq.qid = 1;
    ctrl->ioq.cq_phase = 1;
    ctrl->ioq.next_cid = 1;
    ctrl->ioq.doorbell_stride_bytes = ctrl->doorbell_stride_bytes;

    /* Enable controller with standard 64B SQEs and 16B CQEs */
    uint32_t cc = NVME_CC_EN | NVME_CC_CSS_NVM | NVME_CC_IOSQES_64 | NVME_CC_IOCQES_16;
    mmio_write32(ctrl, NVME_REG_CC, cc);

    if ((mmio_read32(ctrl, NVME_REG_CSTS) & NVME_CSTS_RDY) == 0U) {
        ctrl->enabled = 0;
        return -1;
    }

    ctrl->enabled = 1;
    return 0;
}

int nvme_submit_io(nvme_ctrl_t *ctrl, uint8_t opcode, uint32_t nsid,
                   uint64_t lba, uint16_t sector_count, uint64_t prp1, uint16_t *out_cid) {
    if (!ctrl || !ctrl->enabled || sector_count == 0) return -1;

    nvme_queue_t *q = &ctrl->ioq;
    uint16_t tail = q->sq_tail;
    uint16_t cid  = q->next_cid++;
    if (q->next_cid == 0) q->next_cid = 1;

    nvme_sqe_t *sqe = &q->sq[tail];
    n_zero(sqe, sizeof(*sqe));
    sqe->cdw0  = (uint32_t)opcode | ((uint32_t)cid << 16);
    sqe->nsid  = nsid;
    sqe->prp1  = prp1;
    sqe->cdw10 = (uint32_t)(lba & 0xFFFFFFFFULL);
    sqe->cdw11 = (uint32_t)(lba >> 32);
    sqe->cdw12 = (uint32_t)(sector_count - 1U);

    tail = (uint16_t)((tail + 1U) % NVME_QUEUE_DEPTH);
    q->sq_tail = tail;

    /* Ring Submission Queue Tail Doorbell: 0x1000 + (2 * qid) * dstrd */
    uint32_t sq_dbl = NVME_REG_DBL_BASE + (2U * (uint32_t)q->qid) * q->doorbell_stride_bytes;
    mmio_write32(ctrl, sq_dbl, (uint32_t)tail);

    if (opcode == NVME_OPC_READ)  ctrl->reads_submitted++;
    if (opcode == NVME_OPC_WRITE) ctrl->writes_submitted++;
    if (out_cid) *out_cid = cid;
    return 0;
}

int nvme_poll_completion(nvme_ctrl_t *ctrl, uint16_t *out_cid, uint16_t *out_status) {
    if (!ctrl || !ctrl->enabled) return 0;

    nvme_queue_t *q = &ctrl->ioq;
    nvme_cqe_t *cqe = &q->cq[q->cq_head];
    uint8_t phase = (uint8_t)(cqe->status & 1U);
    if (phase != q->cq_phase) {
        return 0; /* No new completion */
    }

    if (out_cid)    *out_cid    = cqe->cid;
    if (out_status) *out_status = (uint16_t)(cqe->status >> 1);

    q->cq_head = (uint16_t)((q->cq_head + 1U) % NVME_QUEUE_DEPTH);
    if (q->cq_head == 0) {
        q->cq_phase ^= 1U;
    }

    /* Ring Completion Queue Head Doorbell: 0x1000 + (2 * qid + 1) * dstrd */
    uint32_t cq_dbl = NVME_REG_DBL_BASE + (2U * (uint32_t)q->qid + 1U) * q->doorbell_stride_bytes;
    mmio_write32(ctrl, cq_dbl, (uint32_t)q->cq_head);

    ctrl->completions++;
    return 1;
}
