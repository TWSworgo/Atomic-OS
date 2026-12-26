#include "pci.h"

static pci_device_t g_devices[PCI_MAX_DEVICES];
static uint32_t     g_device_count = 0;

#ifdef ATOM_PCI_HOST_TEST
static pci_mock_read_fn  g_mock_read  = NULL;
static pci_mock_write_fn g_mock_write = NULL;

void pci_host_bind_mock(pci_mock_read_fn rfn, pci_mock_write_fn wfn) {
    g_mock_read    = rfn;
    g_mock_write   = wfn;
    g_device_count = 0;
}
#else
static inline void outl(uint16_t port, uint32_t val) {
    __asm__ volatile("outl %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint32_t inl(uint16_t port) {
    uint32_t ret = 0;
    __asm__ volatile("inl %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}
#endif

#ifndef ATOM_PCI_HOST_TEST
static uint32_t make_pci_addr(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset) {
    return (1U << 31)
         | ((uint32_t)bus << 16)
         | ((uint32_t)(dev & 0x1FU) << 11)
         | ((uint32_t)(func & 0x07U) << 8)
         | ((uint32_t)(offset & 0xFCU));
}
#endif

uint32_t pci_config_read32(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset) {
#ifdef ATOM_PCI_HOST_TEST
    if (g_mock_read) return g_mock_read(bus, dev, func, (uint8_t)(offset & 0xFCU));
    return 0xFFFFFFFFU;
#else
    outl(PCI_CONFIG_ADDR_PORT, make_pci_addr(bus, dev, func, offset));
    return inl(PCI_CONFIG_DATA_PORT);
#endif
}

void pci_config_write32(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset, uint32_t val) {
#ifdef ATOM_PCI_HOST_TEST
    if (g_mock_write) g_mock_write(bus, dev, func, (uint8_t)(offset & 0xFCU), val);
#else
    outl(PCI_CONFIG_ADDR_PORT, make_pci_addr(bus, dev, func, offset));
    outl(PCI_CONFIG_DATA_PORT, val);
#endif
}

uint16_t pci_config_read16(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset) {
    uint32_t d = pci_config_read32(bus, dev, func, (uint8_t)(offset & 0xFCU));
    return (uint16_t)((d >> ((offset & 2U) * 8U)) & 0xFFFFU);
}

uint8_t pci_config_read8(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset) {
    uint32_t d = pci_config_read32(bus, dev, func, (uint8_t)(offset & 0xFCU));
    return (uint8_t)((d >> ((offset & 3U) * 8U)) & 0xFFU);
}

uint64_t pcie_ecam_addr(uint64_t ecam_base, uint8_t bus, uint8_t dev, uint8_t func, uint16_t offset) {
    return ecam_base
         | ((uint64_t)bus << 20)
         | ((uint64_t)(dev & 0x1FU) << 15)
         | ((uint64_t)(func & 0x07U) << 12)
         | ((uint64_t)(offset & 0x0FFFU));
}

static void decode_bars(pci_device_t *out) {
    int max_bars = ((out->header_type & 0x7FU) == 0x00) ? PCI_MAX_BARS : 2;
    for (int i = 0; i < PCI_MAX_BARS; i++) {
        out->bars[i].base = 0;
        out->bars[i].is_io = 0;
        out->bars[i].is_64bit = 0;
        out->bars[i].prefetchable = 0;
        out->bars[i].valid = 0;
    }

    for (int i = 0; i < max_bars; i++) {
        uint8_t off = (uint8_t)(PCI_REG_BAR0 + i * 4);
        uint32_t lo = pci_config_read32(out->bus, out->device, out->function, off);
        if (lo == 0 || lo == 0xFFFFFFFFU) continue;

        pci_bar_t *b = &out->bars[i];
        b->valid = 1U;
        if (lo & 1U) {
            b->is_io = 1U;
            b->base  = (uint64_t)(lo & 0xFFFFFFFCU);
        } else {
            uint8_t type = (uint8_t)((lo >> 1) & 0x03U);
            b->prefetchable = (uint8_t)((lo >> 3) & 0x01U);
            if (type == 0x02U && i + 1 < max_bars) {
                uint32_t hi = pci_config_read32(out->bus, out->device, out->function, (uint8_t)(off + 4));
                b->is_64bit = 1U;
                b->base     = ((uint64_t)hi << 32) | (uint64_t)(lo & 0xFFFFFFF0U);
                i++; /* Skip upper 32-bit BAR slot */
            } else {
                b->base = (uint64_t)(lo & 0xFFFFFFF0U);
            }
        }
    }
}

static void record_function(uint8_t bus, uint8_t dev, uint8_t func) {
    if (g_device_count >= PCI_MAX_DEVICES) return;
    uint16_t vendor = pci_config_read16(bus, dev, func, PCI_REG_VENDOR_ID);
    if (vendor == 0xFFFFU) return;

    pci_device_t *d = &g_devices[g_device_count++];
    d->bus         = bus;
    d->device      = dev;
    d->function    = func;
    d->vendor_id   = vendor;
    d->device_id   = pci_config_read16(bus, dev, func, PCI_REG_DEVICE_ID);
    d->revision_id = pci_config_read8(bus, dev, func, PCI_REG_REVISION_ID);
    d->prog_if     = pci_config_read8(bus, dev, func, PCI_REG_PROG_IF);
    d->subclass    = pci_config_read8(bus, dev, func, PCI_REG_SUBCLASS);
    d->class_code  = pci_config_read8(bus, dev, func, PCI_REG_CLASS_CODE);
    d->header_type = pci_config_read8(bus, dev, func, PCI_REG_HEADER_TYPE);
    d->irq_line    = pci_config_read8(bus, dev, func, PCI_REG_INTERRUPT_LINE);
    d->irq_pin     = pci_config_read8(bus, dev, func, PCI_REG_INTERRUPT_PIN);
    decode_bars(d);
}

uint32_t pci_scan_bus(uint8_t bus) {
    uint32_t start = g_device_count;
    for (uint8_t dev = 0; dev < 32; dev++) {
        uint16_t vendor = pci_config_read16(bus, dev, 0, PCI_REG_VENDOR_ID);
        if (vendor == 0xFFFFU) continue;

        record_function(bus, dev, 0);
        uint8_t hdr = pci_config_read8(bus, dev, 0, PCI_REG_HEADER_TYPE);
        if (hdr & 0x80U) {
            for (uint8_t func = 1; func < 8; func++) {
                record_function(bus, dev, func);
            }
        }
    }
    return g_device_count - start;
}

uint32_t pci_enumerate_all(uint8_t max_buses) {
    g_device_count = 0;
    for (uint16_t b = 0; b < (uint16_t)max_buses; b++) {
        pci_scan_bus((uint8_t)b);
    }
    return g_device_count;
}

uint32_t pci_device_count(void) {
    return g_device_count;
}

const pci_device_t *pci_get_device(uint32_t index) {
    if (index >= g_device_count) return NULL;
    return &g_devices[index];
}

const pci_device_t *pci_find_class(uint8_t class_code, uint8_t subclass, uint32_t start_idx) {
    for (uint32_t i = start_idx; i < g_device_count; i++) {
        if (g_devices[i].class_code == class_code && g_devices[i].subclass == subclass) {
            return &g_devices[i];
        }
    }
    return NULL;
}

const char *pci_class_name(uint8_t class_code) {
    switch (class_code) {
        case PCI_CLASS_STORAGE:    return "Mass Storage";
        case PCI_CLASS_NETWORK:    return "Network Controller";
        case PCI_CLASS_DISPLAY:    return "Display Controller";
        case PCI_CLASS_MULTIMEDIA: return "Multimedia";
        case PCI_CLASS_BRIDGE:     return "Bridge Device";
        case PCI_CLASS_SERIAL_BUS: return "Serial Bus / USB";
        default:                   return "Unknown Device";
    }
}

static void pci_set_cmd_bits(const pci_device_t *dev, uint16_t bits) {
    if (!dev) return;
    uint32_t reg = pci_config_read32(dev->bus, dev->device, dev->function, PCI_REG_COMMAND);
    reg |= (uint32_t)bits;
    pci_config_write32(dev->bus, dev->device, dev->function, PCI_REG_COMMAND, reg);
}

void pci_enable_bus_master(const pci_device_t *dev) {
    pci_set_cmd_bits(dev, PCI_CMD_BUS_MASTER);
}

void pci_enable_mmio(const pci_device_t *dev) {
    pci_set_cmd_bits(dev, PCI_CMD_MEM_SPACE);
}

void pci_enable_io(const pci_device_t *dev) {
    pci_set_cmd_bits(dev, PCI_CMD_IO_SPACE);
}
