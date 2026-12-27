#include "virtio_net.h"

static void v_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) p[i] = 0;
}

static void v_copy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
}

int virtio_net_init(virtio_net_dev_t *nic, uint64_t mmio_base, const uint8_t mac[6]) {
    if (!nic || !mac) return -1;
    v_zero(nic, sizeof(*nic));
    nic->mmio_base = mmio_base;
    for (int i = 0; i < 6; i++) nic->mac[i] = mac[i];

    /* Pre-wire virtqueue descriptors to DMA-ready packet buffers */
    for (uint32_t i = 0; i < VIRTIO_NET_QUEUE_SIZE; i++) {
        nic->txq.desc[i].addr  = (uint64_t)(uintptr_t)&nic->txq.buffers[i][0];
        nic->txq.desc[i].len   = 0;
        nic->txq.desc[i].flags = 0;
        nic->txq.desc[i].next  = 0;

        nic->rxq.desc[i].addr  = (uint64_t)(uintptr_t)&nic->rxq.buffers[i][0];
        nic->rxq.desc[i].len   = VIRTIO_NET_BUF_SIZE;
        nic->rxq.desc[i].flags = VIRTQ_DESC_F_WRITE;
        nic->rxq.desc[i].next  = 0;
    }

    nic->initialized = 1U;
    return 0;
}

int virtio_net_tx(void *ctx, const uint8_t *frame, uint16_t len) {
    virtio_net_dev_t *nic = (virtio_net_dev_t *)ctx;
    if (!nic || !nic->initialized || !frame) return -1;
    if (len < ETH_HEADER_LEN || len > ETH_FRAME_MAX) return -1;

    virtio_net_queue_t *q = &nic->txq;
    uint16_t idx = q->tail;

    /* Prepend 12-byte VirtIO net header (zeroed = no offloads) */
    v_zero(&q->buffers[idx][0], VIRTIO_NET_HDR_LEN);
    v_copy(&q->buffers[idx][VIRTIO_NET_HDR_LEN], frame, len);

    q->desc[idx].len = (uint32_t)(VIRTIO_NET_HDR_LEN + len);
    q->lens[idx]     = len;
    q->tail          = (uint16_t)((q->tail + 1U) % VIRTIO_NET_QUEUE_SIZE);
    if (q->count < VIRTIO_NET_QUEUE_SIZE) q->count++;

    nic->tx_notifies++;
    return 0;
}

int virtio_net_push_rx_mock(virtio_net_dev_t *nic, const uint8_t *frame, uint16_t len) {
    if (!nic || !nic->initialized || !frame) return -1;
    if (len < ETH_HEADER_LEN || len > ETH_FRAME_MAX) return -1;
    virtio_net_queue_t *q = &nic->rxq;
    if (q->count >= VIRTIO_NET_QUEUE_SIZE) return -1;

    uint16_t idx = q->tail;
    v_zero(&q->buffers[idx][0], VIRTIO_NET_HDR_LEN);
    v_copy(&q->buffers[idx][VIRTIO_NET_HDR_LEN], frame, len);
    q->lens[idx] = len;
    q->tail      = (uint16_t)((q->tail + 1U) % VIRTIO_NET_QUEUE_SIZE);
    q->count++;
    return 0;
}

int virtio_net_poll_rx(virtio_net_dev_t *nic, uint8_t *out_frame, uint16_t max_len, uint16_t *out_len) {
    if (!nic || !nic->initialized || !out_frame) return 0;
    virtio_net_queue_t *q = &nic->rxq;
    if (q->count == 0) return 0;

    uint16_t idx = q->head;
    uint16_t len = q->lens[idx];
    if (len > max_len) return -1;

    v_copy(out_frame, &q->buffers[idx][VIRTIO_NET_HDR_LEN], len);
    q->head = (uint16_t)((q->head + 1U) % VIRTIO_NET_QUEUE_SIZE);
    q->count--;

    if (out_len) *out_len = len;
    return 1;
}
