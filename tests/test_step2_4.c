#include <stdio.h>
#include <assert.h>
#include <string.h>

#include "netdev.h"
#include "virtio_net.h"

static virtio_net_dev_t g_nic;

int main(void) {
    const uint8_t mac[6] = { 0x52, 0x54, 0x00, 0x12, 0x34, 0x56 };
    assert(virtio_net_init(&g_nic, 0xFEB00000ULL, mac) == 0);

    netdev_init();
    uint32_t id = 99;
    assert(netdev_register("eth0", mac, ETH_MTU, &g_nic, virtio_net_tx, &id) == 0);
    assert(id == 0);

    net_device_t *eth0 = netdev_find("eth0");
    assert(eth0 != NULL && eth0->link_up == 1);

    /* Build a minimal 60-byte Ethernet frame (EtherType 0x0806 ARP) */
    uint8_t tx_frame[60];
    memset(tx_frame, 0, sizeof(tx_frame));
    memset(tx_frame, 0xFF, 6);            /* dst broadcast */
    memcpy(tx_frame + 6, mac, 6);         /* src mac */
    tx_frame[12] = 0x08; tx_frame[13] = 0x06;
    memcpy(tx_frame + 14, "ATOMIC-OS-NET", 13);

    assert(netdev_transmit(eth0, tx_frame, sizeof(tx_frame)) == 0);
    assert(eth0->tx_packets == 1ULL && eth0->tx_bytes == 60ULL);
    assert(g_nic.tx_notifies == 1ULL);

    /* Undersized & oversized frames must be dropped */
    assert(netdev_transmit(eth0, tx_frame, 10) == -1);
    assert(netdev_transmit(eth0, tx_frame, ETH_FRAME_MAX + 1) == -1);
    assert(eth0->tx_drops == 2ULL);

    /* Loopback frame into RX queue and poll */
    assert(virtio_net_push_rx_mock(&g_nic, tx_frame, sizeof(tx_frame)) == 0);
    uint8_t rx_frame[ETH_FRAME_MAX];
    uint16_t rx_len = 0;
    assert(virtio_net_poll_rx(&g_nic, rx_frame, sizeof(rx_frame), &rx_len) == 1);
    assert(rx_len == sizeof(tx_frame));
    assert(memcmp(tx_frame, rx_frame, sizeof(tx_frame)) == 0);
    netdev_account_rx(eth0, rx_len);
    assert(eth0->rx_packets == 1ULL && eth0->rx_bytes == 60ULL);

    fprintf(stderr, "[PASS] VirtIO-Net & NetDev (dev=%s, mac=52:54:00:12:34:56, tx=%llu, rx=%llu, drops=%llu)\n",
            eth0->name,
            (unsigned long long)eth0->tx_packets,
            (unsigned long long)eth0->rx_packets,
            (unsigned long long)eth0->tx_drops);
    return 0;
}
