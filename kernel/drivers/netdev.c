#include "netdev.h"

static net_device_t g_netdevs[NET_MAX_DEVICES];
static uint32_t     g_netdev_count = 0;

static void nd_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) p[i] = 0;
}

static int nd_streq(const char *a, const char *b) {
    if (!a || !b) return 0;
    size_t i = 0;
    while (a[i] && b[i]) {
        if (a[i] != b[i]) return 0;
        i++;
    }
    return a[i] == b[i];
}

static void nd_copy_name(char *dst, const char *src, size_t max_len) {
    size_t i = 0;
    if (src) {
        while (i + 1 < max_len && src[i]) {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

void netdev_init(void) {
    nd_zero(g_netdevs, sizeof(g_netdevs));
    g_netdev_count = 0;
}

int netdev_register(const char *name, const uint8_t mac[6], uint16_t mtu,
                    void *ctx, net_tx_fn tx_fn, uint32_t *out_id) {
    if (!name || !mac || !tx_fn || mtu == 0) return -1;
    if (g_netdev_count >= NET_MAX_DEVICES) return -1;

    uint32_t id = g_netdev_count++;
    net_device_t *d = &g_netdevs[id];
    nd_zero(d, sizeof(*d));
    nd_copy_name(d->name, name, NET_NAME_LEN);
    for (int i = 0; i < 6; i++) d->mac[i] = mac[i];
    d->mtu     = mtu;
    d->link_up = 1U;
    d->active  = 1U;
    d->ctx     = ctx;
    d->tx      = tx_fn;

    if (out_id) *out_id = id;
    return 0;
}

net_device_t *netdev_find(const char *name) {
    for (uint32_t i = 0; i < g_netdev_count; i++) {
        if (g_netdevs[i].active && nd_streq(g_netdevs[i].name, name)) {
            return &g_netdevs[i];
        }
    }
    return NULL;
}

int netdev_transmit(net_device_t *dev, const uint8_t *frame, uint16_t len) {
    if (!dev || !dev->active || !dev->link_up || !dev->tx || !frame) return -1;
    if (len < ETH_HEADER_LEN || len > (uint16_t)(ETH_HEADER_LEN + dev->mtu)) {
        dev->tx_drops++;
        return -1;
    }
    int rc = dev->tx(dev->ctx, frame, len);
    if (rc == 0) {
        dev->tx_packets++;
        dev->tx_bytes += (uint64_t)len;
    } else {
        dev->tx_drops++;
    }
    return rc;
}

void netdev_account_rx(net_device_t *dev, uint16_t len) {
    if (!dev || !dev->active) return;
    dev->rx_packets++;
    dev->rx_bytes += (uint64_t)len;
}
