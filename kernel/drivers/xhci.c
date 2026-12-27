#include "xhci.h"

#ifdef ATOM_USB_HOST_TEST
static xhci_mmio_r32_fn g_r32 = NULL;
static xhci_mmio_w32_fn g_w32 = NULL;

void xhci_host_bind_mmio(xhci_mmio_r32_fn rfn, xhci_mmio_w32_fn wfn) {
    g_r32 = rfn;
    g_w32 = wfn;
}
#endif

static uint32_t xr32(uint64_t base, uint32_t offset) {
#ifdef ATOM_USB_HOST_TEST
    return g_r32 ? g_r32((uint32_t)base + offset) : 0U;
#else
    volatile uint32_t *p = (volatile uint32_t *)(base + (uint64_t)offset);
    return *p;
#endif
}

static void xw32(uint64_t base, uint32_t offset, uint32_t val) {
#ifdef ATOM_USB_HOST_TEST
    if (g_w32) g_w32((uint32_t)base + offset, val);
#else
    volatile uint32_t *p = (volatile uint32_t *)(base + (uint64_t)offset);
    *p = val;
#endif
}

static void x_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) p[i] = 0;
}

int xhci_ctrl_init(xhci_ctrl_t *ctrl, uint64_t mmio_base) {
    if (!ctrl) return -1;
    x_zero(ctrl, sizeof(*ctrl));
    ctrl->mmio_base = mmio_base;

    uint32_t cap0 = xr32(mmio_base, XHCI_CAP_CAPLENGTH);
    ctrl->cap_length  = (uint8_t)(cap0 & 0xFFU);
    ctrl->hci_version = (uint16_t)((cap0 >> 16) & 0xFFFFU);
    if (ctrl->cap_length == 0) return -1;

    ctrl->op_base = mmio_base + (uint64_t)ctrl->cap_length;
    uint32_t hcs1 = xr32(mmio_base, XHCI_CAP_HCSPARAMS1);
    ctrl->max_slots = (uint8_t)(hcs1 & 0xFFU);
    ctrl->max_ports = (uint8_t)((hcs1 >> 24) & 0xFFU);

    /* Ensure controller is ready (CNR == 0) */
    if (xr32(ctrl->op_base, XHCI_OP_USBSTS) & XHCI_STS_CNR) {
        return -1;
    }

    /* Reset and enable configured device slots */
    xw32(ctrl->op_base, XHCI_OP_CONFIG, (uint32_t)ctrl->max_slots);

    ctrl->cmd_ring.enqueue = 0;
    ctrl->cmd_ring.cycle   = 1U;

    /* Start host controller */
    uint32_t cmd = xr32(ctrl->op_base, XHCI_OP_USBCMD);
    cmd |= XHCI_CMD_RUN;
    xw32(ctrl->op_base, XHCI_OP_USBCMD, cmd);

    ctrl->running = 1;
    return 0;
}

int xhci_port_connected(const xhci_ctrl_t *ctrl, uint8_t port_num) {
    if (!ctrl || port_num == 0 || port_num > ctrl->max_ports) return 0;
    uint32_t off = XHCI_OP_PORTSC_BASE + (uint32_t)(port_num - 1U) * XHCI_OP_PORT_STRIDE;
    return (xr32(ctrl->op_base, off) & XHCI_PORTSC_CCS) ? 1 : 0;
}

uint8_t xhci_port_speed(const xhci_ctrl_t *ctrl, uint8_t port_num) {
    if (!ctrl || port_num == 0 || port_num > ctrl->max_ports) return 0;
    uint32_t off = XHCI_OP_PORTSC_BASE + (uint32_t)(port_num - 1U) * XHCI_OP_PORT_STRIDE;
    return (uint8_t)((xr32(ctrl->op_base, off) & XHCI_PORTSC_SPEED_MASK) >> XHCI_PORTSC_SPEED_SHIFT);
}

int xhci_enqueue_cmd(xhci_ctrl_t *ctrl, uint64_t param, uint32_t status, uint8_t trb_type) {
    if (!ctrl || !ctrl->running) return -1;
    xhci_ring_t *r = &ctrl->cmd_ring;

    /* Keep last slot reserved for Link TRB wraparound */
    if (r->enqueue >= XHCI_RING_SIZE - 1U) {
        xhci_trb_t *link = &r->trbs[XHCI_RING_SIZE - 1U];
        link->param   = (uint64_t)(uintptr_t)&r->trbs[0];
        link->status  = 0;
        link->control = ((uint32_t)XHCI_TRB_TYPE_LINK << 10) | (1U << 1) /* Toggle Cycle */ | r->cycle;
        r->enqueue = 0;
        r->cycle ^= 1U;
    }

    xhci_trb_t *t = &r->trbs[r->enqueue++];
    t->param   = param;
    t->status  = status;
    t->control = ((uint32_t)(trb_type & 0x3FU) << 10) | (uint32_t)r->cycle;
    ctrl->cmds_enqueued++;
    return 0;
}
