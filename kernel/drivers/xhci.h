#ifndef ATOM_DRIVERS_XHCI_H
#define ATOM_DRIVERS_XHCI_H

#include <stdint.h>
#include <stddef.h>

/* xHCI Capability Register offsets (relative to MMIO base) */
#define XHCI_CAP_CAPLENGTH          0x00
#define XHCI_CAP_HCIVERSION         0x02
#define XHCI_CAP_HCSPARAMS1         0x04

/* xHCI Operational Register offsets (relative to op_base = mmio_base + cap_len) */
#define XHCI_OP_USBCMD              0x00
#define XHCI_OP_USBSTS              0x04
#define XHCI_OP_CRCR                0x18
#define XHCI_OP_DCBAAP              0x30
#define XHCI_OP_CONFIG              0x38
#define XHCI_OP_PORTSC_BASE         0x400
#define XHCI_OP_PORT_STRIDE         0x10

/* USBCMD / USBSTS bits */
#define XHCI_CMD_RUN                (1U << 0)
#define XHCI_CMD_RESET              (1U << 1)
#define XHCI_STS_HALTED             (1U << 0)
#define XHCI_STS_CNR                (1U << 11)

/* PORTSC bits */
#define XHCI_PORTSC_CCS             (1U << 0)   /* Current Connect Status */
#define XHCI_PORTSC_PED             (1U << 1)   /* Port Enabled/Disabled */
#define XHCI_PORTSC_SPEED_MASK      (0x0FU << 10)
#define XHCI_PORTSC_SPEED_SHIFT     10

/* TRB types */
#define XHCI_TRB_TYPE_ENABLE_SLOT   9U
#define XHCI_TRB_TYPE_ADDR_DEV      11U
#define XHCI_TRB_TYPE_NOOP_CMD      23U
#define XHCI_TRB_TYPE_LINK          6U
#define XHCI_TRB_TYPE_TRANSFER_EVT  32U
#define XHCI_TRB_TYPE_CMD_COMPLETE  33U
#define XHCI_TRB_TYPE_PORT_CHANGE   34U

#define XHCI_RING_SIZE              32

/* 16-byte xHCI Transfer Request Block */
typedef struct __attribute__((packed)) {
    uint64_t param;
    uint32_t status;
    uint32_t control;
} xhci_trb_t;

typedef struct {
    xhci_trb_t trbs[XHCI_RING_SIZE];
    uint32_t   enqueue;
    uint8_t    cycle;
} xhci_ring_t;

typedef struct {
    uint64_t    mmio_base;
    uint64_t    op_base;
    uint8_t     cap_length;
    uint16_t    hci_version;
    uint8_t     max_slots;
    uint8_t     max_ports;
    int         running;
    xhci_ring_t cmd_ring;
    uint64_t    cmds_enqueued;
} xhci_ctrl_t;

int  xhci_ctrl_init(xhci_ctrl_t *ctrl, uint64_t mmio_base);
int  xhci_port_connected(const xhci_ctrl_t *ctrl, uint8_t port_num);
uint8_t xhci_port_speed(const xhci_ctrl_t *ctrl, uint8_t port_num);
int  xhci_enqueue_cmd(xhci_ctrl_t *ctrl, uint64_t param, uint32_t status, uint8_t trb_type);

#ifdef ATOM_USB_HOST_TEST
typedef uint32_t (*xhci_mmio_r32_fn)(uint32_t offset);
typedef void     (*xhci_mmio_w32_fn)(uint32_t offset, uint32_t val);
void xhci_host_bind_mmio(xhci_mmio_r32_fn rfn, xhci_mmio_w32_fn wfn);
#endif

#endif /* ATOM_DRIVERS_XHCI_H */
