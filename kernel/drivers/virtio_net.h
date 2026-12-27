#ifndef ATOM_DRIVERS_VIRTIO_NET_H
#define ATOM_DRIVERS_VIRTIO_NET_H

#include <stdint.h>
#include <stddef.h>
#include "netdev.h"

#define VIRTIO_NET_QUEUE_SIZE       16
#define VIRTIO_NET_HDR_LEN          12
#define VIRTIO_NET_BUF_SIZE         (VIRTIO_NET_HDR_LEN + ETH_FRAME_MAX)

#define VIRTQ_DESC_F_NEXT           1U
#define VIRTQ_DESC_F_WRITE          2U

typedef struct __attribute__((packed)) {
    uint64_t addr;
    uint32_t len;
    uint16_t flags;
    uint16_t next;
} virtq_desc_t;

typedef struct __attribute__((packed)) {
    uint8_t  flags;
    uint8_t  gso_type;
    uint16_t hdr_len;
    uint16_t gso_size;
    uint16_t csum_start;
    uint16_t csum_offset;
    uint16_t num_buffers;
} virtio_net_hdr_t;

typedef struct {
    virtq_desc_t desc[VIRTIO_NET_QUEUE_SIZE];
    uint8_t      buffers[VIRTIO_NET_QUEUE_SIZE][VIRTIO_NET_BUF_SIZE];
    uint16_t     lens[VIRTIO_NET_QUEUE_SIZE];
    uint16_t     head;
    uint16_t     tail;
    uint32_t     count;
} virtio_net_queue_t;

typedef struct {
    uint64_t           mmio_base;
    uint8_t            mac[6];
    uint8_t            initialized;
    virtio_net_queue_t txq;
    virtio_net_queue_t rxq;
    uint64_t           tx_notifies;
} virtio_net_dev_t;

int virtio_net_init(virtio_net_dev_t *nic, uint64_t mmio_base, const uint8_t mac[6]);
int virtio_net_tx(void *ctx, const uint8_t *frame, uint16_t len);
int virtio_net_push_rx_mock(virtio_net_dev_t *nic, const uint8_t *frame, uint16_t len);
int virtio_net_poll_rx(virtio_net_dev_t *nic, uint8_t *out_frame, uint16_t max_len, uint16_t *out_len);

#endif /* ATOM_DRIVERS_VIRTIO_NET_H */
