#ifndef ATOM_DRIVERS_PCI_H
#define ATOM_DRIVERS_PCI_H

#include <stdint.h>
#include <stddef.h>

#define PCI_CONFIG_ADDR_PORT    0xCF8
#define PCI_CONFIG_DATA_PORT    0xCFC
#define PCI_MAX_DEVICES         64
#define PCI_MAX_BARS            6

/* Standard PCI configuration space offsets */
#define PCI_REG_VENDOR_ID       0x00
#define PCI_REG_DEVICE_ID       0x02
#define PCI_REG_COMMAND         0x04
#define PCI_REG_STATUS          0x06
#define PCI_REG_REVISION_ID     0x08
#define PCI_REG_PROG_IF         0x09
#define PCI_REG_SUBCLASS        0x0A
#define PCI_REG_CLASS_CODE      0x0B
#define PCI_REG_HEADER_TYPE     0x0E
#define PCI_REG_BAR0            0x10
#define PCI_REG_INTERRUPT_LINE  0x3C
#define PCI_REG_INTERRUPT_PIN   0x3D

/* PCI Command register bits */
#define PCI_CMD_IO_SPACE        (1U << 0)
#define PCI_CMD_MEM_SPACE       (1U << 1)
#define PCI_CMD_BUS_MASTER      (1U << 2)
#define PCI_CMD_INT_DISABLE     (1U << 10)

/* Common PCI class codes */
#define PCI_CLASS_STORAGE       0x01
#define PCI_CLASS_NETWORK       0x02
#define PCI_CLASS_DISPLAY       0x03
#define PCI_CLASS_MULTIMEDIA    0x04
#define PCI_CLASS_BRIDGE        0x06
#define PCI_CLASS_SERIAL_BUS    0x0C

typedef struct {
    uint64_t base;
    uint8_t  is_io;
    uint8_t  is_64bit;
    uint8_t  prefetchable;
    uint8_t  valid;
} pci_bar_t;

typedef struct {
    uint8_t   bus;
    uint8_t   device;
    uint8_t   function;
    uint16_t  vendor_id;
    uint16_t  device_id;
    uint8_t   class_code;
    uint8_t   subclass;
    uint8_t   prog_if;
    uint8_t   revision_id;
    uint8_t   header_type;
    uint8_t   irq_line;
    uint8_t   irq_pin;
    pci_bar_t bars[PCI_MAX_BARS];
} pci_device_t;

/* Low-level config space access */
uint32_t pci_config_read32(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset);
void     pci_config_write32(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset, uint32_t val);
uint16_t pci_config_read16(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset);
uint8_t  pci_config_read8(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset);

/* PCIe ECAM (MMCFG) address helper */
uint64_t pcie_ecam_addr(uint64_t ecam_base, uint8_t bus, uint8_t dev, uint8_t func, uint16_t offset);

/* Enumeration & lookup */
uint32_t pci_scan_bus(uint8_t bus);
uint32_t pci_enumerate_all(uint8_t max_buses);
uint32_t pci_device_count(void);
const pci_device_t *pci_get_device(uint32_t index);
const pci_device_t *pci_find_class(uint8_t class_code, uint8_t subclass, uint32_t start_idx);
const char *pci_class_name(uint8_t class_code);

/* Device control */
void pci_enable_bus_master(const pci_device_t *dev);
void pci_enable_mmio(const pci_device_t *dev);
void pci_enable_io(const pci_device_t *dev);

#ifdef ATOM_PCI_HOST_TEST
typedef uint32_t (*pci_mock_read_fn)(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset);
typedef void     (*pci_mock_write_fn)(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset, uint32_t val);
void pci_host_bind_mock(pci_mock_read_fn rfn, pci_mock_write_fn wfn);
#endif

#endif /* ATOM_DRIVERS_PCI_H */
