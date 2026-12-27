#include <stdio.h>
#include <assert.h>
#include <string.h>

#include "xhci.h"
#include "hid.h"

static uint32_t g_xhci_regs[512];

static uint32_t mock_r32(uint32_t offset) {
    size_t idx = (size_t)(offset >> 2);
    return (idx < 512) ? g_xhci_regs[idx] : 0U;
}

static void mock_w32(uint32_t offset, uint32_t val) {
    size_t idx = (size_t)(offset >> 2);
    if (idx < 512) g_xhci_regs[idx] = val;
}

static void test_xhci(void) {
    memset(g_xhci_regs, 0, sizeof(g_xhci_regs));
    /* CAPLENGTH = 0x20, HCIVERSION = 0x0110 (xHCI 1.1) */
    g_xhci_regs[XHCI_CAP_CAPLENGTH >> 2] = (0x0110U << 16) | 0x20U;
    /* MaxSlots = 32, MaxPorts = 8 */
    g_xhci_regs[XHCI_CAP_HCSPARAMS1 >> 2] = (8U << 24) | 32U;
    /* Port 1 connected, SuperSpeed (speed ID = 4) */
    g_xhci_regs[(0x20U + XHCI_OP_PORTSC_BASE) >> 2] = XHCI_PORTSC_CCS | (4U << XHCI_PORTSC_SPEED_SHIFT);

    xhci_host_bind_mmio(mock_r32, mock_w32);

    xhci_ctrl_t ctrl;
    assert(xhci_ctrl_init(&ctrl, 0) == 0);
    assert(ctrl.running == 1 && ctrl.hci_version == 0x0110U);
    assert(ctrl.max_slots == 32 && ctrl.max_ports == 8);
    assert(xhci_port_connected(&ctrl, 1) == 1);
    assert(xhci_port_speed(&ctrl, 1) == 4U);
    assert(xhci_port_connected(&ctrl, 2) == 0);

    /* Enqueue enough commands to trigger Link TRB wraparound & cycle toggle */
    for (int i = 0; i < XHCI_RING_SIZE + 2; i++) {
        assert(xhci_enqueue_cmd(&ctrl, (uint64_t)i, 0, XHCI_TRB_TYPE_ENABLE_SLOT) == 0);
    }
    assert(ctrl.cmds_enqueued == (uint64_t)(XHCI_RING_SIZE + 2));
    assert(ctrl.cmd_ring.cycle == 0U); /* toggled after wrap */

    fprintf(stderr, "[PASS] xHCI Controller (ver=1.1, slots=%u, ports=%u, cmds=%llu)\n",
            ctrl.max_slots, ctrl.max_ports, (unsigned long long)ctrl.cmds_enqueued);
}

static void test_hid(void) {
    hid_state_t st;
    hid_init(&st);

    /* Keyboard: press 'A' (0x04), then 'A'+'B' (0x05), then release 'A' */
    uint8_t r1[8] = {0, 0, 0x04, 0, 0, 0, 0, 0};
    uint8_t r2[8] = {0, 0, 0x04, 0x05, 0, 0, 0, 0};
    uint8_t r3[8] = {0, 0, 0x05, 0, 0, 0, 0, 0};
    hid_process_kbd_report(&st, r1);
    hid_process_kbd_report(&st, r2);
    hid_process_kbd_report(&st, r3);

    hid_event_t e;
    assert(hid_pop_event(&st, &e) && e.type == HID_EVT_KEY_DOWN && e.keycode == 0x04);
    assert(hid_pop_event(&st, &e) && e.type == HID_EVT_KEY_DOWN && e.keycode == 0x05);
    assert(hid_pop_event(&st, &e) && e.type == HID_EVT_KEY_UP   && e.keycode == 0x04);

    /* Mouse: move dx=+12, dy=-4, wheel=+1, left button down then up */
    uint8_t m1[4] = {0x01, 12, (uint8_t)(-4), 1};
    uint8_t m2[4] = {0x00, 0, 0, 0};
    hid_process_mouse_report(&st, m1);
    hid_process_mouse_report(&st, m2);

    assert(hid_pop_event(&st, &e) && e.type == HID_EVT_MOUSE_MOVE && e.dx == 12 && e.dy == -4 && e.wheel == 1);
    assert(hid_pop_event(&st, &e) && e.type == HID_EVT_MOUSE_BTN_DOWN && e.buttons == 0x01);
    assert(hid_pop_event(&st, &e) && e.type == HID_EVT_MOUSE_BTN_UP   && e.buttons == 0x01);

    fprintf(stderr, "[PASS] USB HID Framework (kbd diff + mouse move/wheel/btn events verified)\n");
}

int main(void) {
    test_xhci();
    test_hid();
    return 0;
}
