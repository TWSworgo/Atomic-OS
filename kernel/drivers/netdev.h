#ifndef ATOM_DRIVERS_NETDEV_H
#define ATOM_DRIVERS_NETDEV_H

#include <stdint.h>
#include <stddef.h>

#define NET_MAX_DEVICES         8
#define NET_NAME_LEN            16
#define ETH_HEADER_LEN          14
#define ETH_MTU                 1500
#define ETH_FRAME_MAX           (ETH_HEADER_LEN + ETH_MTU)

typedef int (*net_tx_fn)(void *ctx, const uint8_t *frame, uint16_t len);

typedef struct {
    char      name[NET_NAME_LEN];
    uint8_t   mac[6];
    uint16_t  mtu;
    uint8_t   link_up;
    uint8_t   active;
    void     *ctx;
    net_tx_fn tx;
    uint64_t  tx_packets;
    uint64_t  tx_bytes;
    uint64_t  rx_packets;
    uint64_t  rx_bytes;
    uint64_t  tx_drops;
} net_device_t;

void netdev_init(void);
int  netdev_register(const char *name, const uint8_t mac[6], uint16_t mtu,
                     void *ctx, net_tx_fn tx_fn, uint32_t *out_id);
net_device_t *netdev_find(const char *name);
int  netdev_transmit(net_device_t *dev, const uint8_t *frame, uint16_t len);
void netdev_account_rx(net_device_t *dev, uint16_t len);

#endif /* ATOM_DRIVERS_NETDEV_H */
