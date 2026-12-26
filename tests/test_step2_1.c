#include <stdio.h>
#include <assert.h>
#include <string.h>

#include "pci.h"

/* Simulated PCI config space for 4 devices (including a multi-function device) */
static uint32_t g_cfg[4][32][8][16];

static uint32_t mock_read(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset) {
    if (bus >= 4 || dev >= 32 || func >= 8 || (offset >> 2) >= 16) return 0xFFFFFFFFU;
    return g_cfg[bus][dev][func][offset >> 2];
}

static void mock_write(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset, uint32_t val) {
    if (bus >= 4 || dev >= 32 || func >= 8 || (offset >> 2) >= 16) return;
    g_cfg[bus][dev][func][offset >> 2] = val;
}

static void install_dev(uint8_t bus, uint8_t dev, uint8_t func,
                        uint16_t vendor, uint16_t device,
                        uint8_t cls, uint8_t sub, uint8_t pif, uint8_t hdr) {
    g_cfg[bus][dev][func][0] = ((uint32_t)device << 16) | vendor;
    g_cfg[bus][dev][func][2] = ((uint32_t)cls << 24) | ((uint32_t)sub << 16) | ((uint32_t)pif << 8);
    g_cfg[bus][dev][func][3] = ((uint32_t)hdr << 16);
}

int main(void) {
    memset(g_cfg, 0xFF, sizeof(g_cfg));

    /* 00:00.0 Host Bridge */
    install_dev(0, 0, 0, 0x8086, 0x29C0, PCI_CLASS_BRIDGE, 0x00, 0x00, 0x00);
    g_cfg[0][0][0][4] = 0;

    /* 00:01.0 Display Controller (VirtIO-GPU) */
    install_dev(0, 1, 0, 0x1AF4, 0x1050, PCI_CLASS_DISPLAY, 0x00, 0x00, 0x00);
    g_cfg[0][1][0][4] = 0xE0000008U; /* 32-bit prefetchable MMIO */
    g_cfg[0][1][0][5] = 0;

    /* 00:02.0 NVMe Storage Controller (64-bit MMIO BAR0) */
    install_dev(0, 2, 0, 0x1B36, 0x0010, PCI_CLASS_STORAGE, 0x08, 0x02, 0x00);
    g_cfg[0][2][0][1] = 0; /* Command register */
    g_cfg[0][2][0][4] = 0xFEBC0004U; /* 64-bit MMIO low */
    g_cfg[0][2][0][5] = 0x00000001U; /* 64-bit MMIO high */
    g_cfg[0][2][0][15] = 0x0000010BU; /* IRQ line 11, pin 1 */

    /* 00:03.0 & 00:03.1 Multi-function: VirtIO-Net + xHCI USB 3.0 */
    install_dev(0, 3, 0, 0x1AF4, 0x1000, PCI_CLASS_NETWORK, 0x00, 0x00, 0x80);
    g_cfg[0][3][0][4] = 0x0000C001U; /* I/O BAR0 */
    g_cfg[0][3][0][5] = 0xFEB00000U; /* MMIO BAR1 */
    install_dev(0, 3, 1, 0x1B36, 0x000D, PCI_CLASS_SERIAL_BUS, 0x03, 0x30, 0x00);
    g_cfg[0][3][1][4] = 0xFEBD0000U;

    pci_host_bind_mock(mock_read, mock_write);
    uint32_t found = pci_enumerate_all(2);
    assert(found == 5U);
    assert(pci_device_count() == 5U);

    const pci_device_t *nvme = pci_find_class(PCI_CLASS_STORAGE, 0x08, 0);
    assert(nvme != NULL);
    assert(nvme->vendor_id == 0x1B36 && nvme->device_id == 0x0010);
    assert(nvme->bars[0].valid && nvme->bars[0].is_64bit);
    assert(nvme->bars[0].base == 0x00000001FEBC0000ULL);
    assert(nvme->irq_line == 11);

    pci_enable_bus_master(nvme);
    pci_enable_mmio(nvme);
    uint32_t cmd = pci_config_read32(nvme->bus, nvme->device, nvme->function, PCI_REG_COMMAND);
    assert((cmd & (PCI_CMD_BUS_MASTER | PCI_CMD_MEM_SPACE)) == (PCI_CMD_BUS_MASTER | PCI_CMD_MEM_SPACE));

    const pci_device_t *nic = pci_find_class(PCI_CLASS_NETWORK, 0x00, 0);
    assert(nic != NULL && nic->bars[0].is_io && nic->bars[0].base == 0xC000ULL);

    const pci_device_t *usb = pci_find_class(PCI_CLASS_SERIAL_BUS, 0x03, 0);
    assert(usb != NULL && usb->function == 1 && usb->prog_if == 0x30);

    uint64_t ecam = pcie_ecam_addr(0xB0000000ULL, 0, 2, 0, 0x10);
    assert(ecam == 0xB0010010ULL);

    fprintf(stderr, "[PASS] PCI/PCIe Enumeration (%u devices: %s, %s, %s, %s)\n",
            found,
            pci_class_name(PCI_CLASS_DISPLAY),
            pci_class_name(PCI_CLASS_STORAGE),
            pci_class_name(PCI_CLASS_NETWORK),
            pci_class_name(PCI_CLASS_SERIAL_BUS));
    return 0;
}
