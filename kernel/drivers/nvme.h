#ifndef ATOM_DRIVERS_NVME_H
#define ATOM_DRIVERS_NVME_H

#include <stdint.h>
#include <stddef.h>

/* NVMe Controller MMIO register offsets */
#define NVME_REG_CAP            0x0000  /* 64-bit */
#define NVME_REG_VS             0x0008  /* 32-bit */
#define NVME_REG_CC             0x0014  /* 32-bit */
#define NVME_REG_CSTS           0x001C  /* 32-bit */
#define NVME_REG_AQA            0x0024  /* 32-bit */
#define NVME_REG_ASQ            0x0028  /* 64-bit */
#define NVME_REG_ACQ            0x0030  /* 64-bit */
#define NVME_REG_DBL_BASE       0x1000

/* CC / CSTS bits */
#define NVME_CC_EN              (1U << 0)
#define NVME_CC_CSS_NVM         (0U << 4)
#define NVME_CC_IOSQES_64       (6U << 16) /* 2^6 = 64 bytes */
#define NVME_CC_IOCQES_16       (4U << 20) /* 2^4 = 16 bytes */
#define NVME_CSTS_RDY           (1U << 0)

/* NVMe NVM Command Opcodes */
#define NVME_OPC_FLUSH          0x00
#define NVME_OPC_WRITE          0x01
#define NVME_OPC_READ           0x02

#define NVME_QUEUE_DEPTH        16
#define NVME_SECTOR_SIZE        512

/* 64-byte NVMe Submission Queue Entry */
typedef struct __attribute__((packed)) {
    uint32_t cdw0;      /* opcode (7:0), flags (15:8), cid (31:16) */
    uint32_t nsid;
    uint64_t rsvd;
    uint64_t mptr;
    uint64_t prp1;
    uint64_t prp2;
    uint32_t cdw10;     /* LBA low */
    uint32_t cdw11;     /* LBA high */
    uint32_t cdw12;     /* NLB (0-based sector count) */
    uint32_t cdw13;
    uint32_t cdw14;
    uint32_t cdw15;
} nvme_sqe_t;

/* 16-byte NVMe Completion Queue Entry */
typedef struct __attribute__((packed)) {
    uint32_t dw0;
    uint32_t dw1;
    uint16_t sq_head;
    uint16_t sq_id;
    uint16_t cid;
    uint16_t status;    /* bit 0 = phase tag, bits 15:1 = status code */
} nvme_cqe_t;

typedef struct {
    nvme_sqe_t sq[NVME_QUEUE_DEPTH];
    nvme_cqe_t cq[NVME_QUEUE_DEPTH];
    uint16_t   sq_tail;
    uint16_t   cq_head;
    uint8_t    cq_phase;
    uint16_t   next_cid;
    uint16_t   qid;
    uint32_t   doorbell_stride_bytes;
} nvme_queue_t;

typedef struct {
    uint64_t     mmio_base;
    uint32_t     version;
    uint32_t     doorbell_stride_bytes;
    int          enabled;
    nvme_queue_t ioq;
    uint64_t     reads_submitted;
    uint64_t     writes_submitted;
    uint64_t     completions;
} nvme_ctrl_t;

int  nvme_ctrl_init(nvme_ctrl_t *ctrl, uint64_t mmio_base);
int  nvme_submit_io(nvme_ctrl_t *ctrl, uint8_t opcode, uint32_t nsid,
                    uint64_t lba, uint16_t sector_count, uint64_t prp1, uint16_t *out_cid);
int  nvme_poll_completion(nvme_ctrl_t *ctrl, uint16_t *out_cid, uint16_t *out_status);

#ifdef ATOM_STORAGE_HOST_TEST
typedef uint32_t (*nvme_mmio_read32_fn)(uint32_t offset);
typedef void     (*nvme_mmio_write32_fn)(uint32_t offset, uint32_t val);
void nvme_host_bind_mmio(nvme_mmio_read32_fn rfn, nvme_mmio_write32_fn wfn);
#endif

#endif /* ATOM_DRIVERS_NVME_H */
