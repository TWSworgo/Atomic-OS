#include <stdio.h>
#include <assert.h>
#include <string.h>

#include "nvme.h"
#include "block.h"

#define DISK_SECTORS 1024

static uint8_t     g_ram_disk[DISK_SECTORS * NVME_SECTOR_SIZE];
static uint32_t    g_csts = NVME_CSTS_RDY;
static uint32_t    g_last_dbl_offset = 0;
static uint32_t    g_last_dbl_val = 0;
static nvme_ctrl_t g_ctrl;

static uint32_t mock_mmio_r32(uint32_t offset) {
    if (offset == NVME_REG_CAP + 4) return 0U; /* stride = 4 bytes */
    if (offset == NVME_REG_VS)      return 0x00010400U; /* NVMe 1.4 */
    if (offset == NVME_REG_CSTS)    return g_csts;
    return 0U;
}

static void mock_mmio_w32(uint32_t offset, uint32_t val) {
    if (offset >= NVME_REG_DBL_BASE) {
        g_last_dbl_offset = offset;
        g_last_dbl_val    = val;
    }
}

static void complete_pending_cqe(nvme_ctrl_t *c, uint16_t cid) {
    nvme_cqe_t *cqe = &c->ioq.cq[c->ioq.cq_head];
    cqe->cid    = cid;
    cqe->status = (uint16_t)(c->ioq.cq_phase & 1U); /* success (SC=0) + matching phase */
}

static int nvme_ram_read(void *ctx, uint64_t lba, uint32_t count, void *buf) {
    nvme_ctrl_t *c = (nvme_ctrl_t *)ctx;
    uint16_t cid = 0, out_cid = 0, status = 1;
    if (nvme_submit_io(c, NVME_OPC_READ, 1, lba, (uint16_t)count, (uint64_t)(uintptr_t)buf, &cid) != 0) return -1;
    memcpy(buf, g_ram_disk + lba * NVME_SECTOR_SIZE, (size_t)count * NVME_SECTOR_SIZE);
    complete_pending_cqe(c, cid);
    if (!nvme_poll_completion(c, &out_cid, &status)) return -1;
    return (out_cid == cid && status == 0) ? 0 : -1;
}

static int nvme_ram_write(void *ctx, uint64_t lba, uint32_t count, void *buf) {
    nvme_ctrl_t *c = (nvme_ctrl_t *)ctx;
    uint16_t cid = 0, out_cid = 0, status = 1;
    if (nvme_submit_io(c, NVME_OPC_WRITE, 1, lba, (uint16_t)count, (uint64_t)(uintptr_t)buf, &cid) != 0) return -1;
    memcpy(g_ram_disk + lba * NVME_SECTOR_SIZE, buf, (size_t)count * NVME_SECTOR_SIZE);
    complete_pending_cqe(c, cid);
    if (!nvme_poll_completion(c, &out_cid, &status)) return -1;
    return (out_cid == cid && status == 0) ? 0 : -1;
}

int main(void) {
    memset(g_ram_disk, 0, sizeof(g_ram_disk));
    nvme_host_bind_mmio(mock_mmio_r32, mock_mmio_w32);

    assert(nvme_ctrl_init(&g_ctrl, 0xFEBC0000ULL) == 0);
    assert(g_ctrl.enabled == 1 && g_ctrl.version == 0x00010400U);

    block_init();
    uint32_t bid = 99;
    assert(block_register("nvme0n1", NVME_SECTOR_SIZE, DISK_SECTORS, &g_ctrl,
                          nvme_ram_read, nvme_ram_write, &bid) == 0);
    assert(bid == 0 && block_count() == 1U);

    const block_device_t *dev = block_find("nvme0n1");
    assert(dev != NULL);

    uint8_t wbuf[NVME_SECTOR_SIZE * 2];
    uint8_t rbuf[NVME_SECTOR_SIZE * 2];
    memset(wbuf, 0xA5, sizeof(wbuf));
    memcpy(wbuf, "ATOMIC-OS-NVME-GPT", 18);
    memset(rbuf, 0, sizeof(rbuf));

    assert(block_write(dev, 10, 2, wbuf) == 0);
    assert(block_read(dev, 10, 2, rbuf) == 0);
    assert(memcmp(wbuf, rbuf, sizeof(wbuf)) == 0);

    /* Out-of-bounds read/write must fail */
    assert(block_read(dev, DISK_SECTORS, 1, rbuf) == -1);
    assert(block_write(dev, DISK_SECTORS - 1, 2, wbuf) == -1);

    assert(g_ctrl.reads_submitted == 1ULL);
    assert(g_ctrl.writes_submitted == 1ULL);
    assert(g_ctrl.completions == 2ULL);
    assert(g_last_dbl_offset == NVME_REG_DBL_BASE + 3U * 4U);
    assert(g_last_dbl_val == 2U);

    fprintf(stderr, "[PASS] NVMe & Block Layer (dev=%s, ver=1.4, reads=%llu, writes=%llu, completions=%llu)\n",
            dev->name,
            (unsigned long long)g_ctrl.reads_submitted,
            (unsigned long long)g_ctrl.writes_submitted,
            (unsigned long long)g_ctrl.completions);
    return 0;
}
