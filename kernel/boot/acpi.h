#ifndef ATOM_BOOT_ACPI_H
#define ATOM_BOOT_ACPI_H

#include <stdint.h>
#include <stddef.h>

#define ACPI_MAX_CPUS               16
#define ACPI_MAX_IOAPICS            4
#define ACPI_MAX_ISO                16

/* ACPI Standard Table Header (36 bytes) */
typedef struct __attribute__((packed)) {
    char     signature[4];
    uint32_t length;
    uint8_t  revision;
    uint8_t  checksum;
    char     oem_id[6];
    char     oem_table_id[8];
    uint32_t oem_revision;
    uint32_t creator_id;
    uint32_t creator_revision;
} acpi_sdt_header_t;

/* ACPI RSDP v1 (20 bytes) & v2 (36 bytes) */
typedef struct __attribute__((packed)) {
    char     signature[8];      /* "RSD PTR " */
    uint8_t  checksum;
    char     oem_id[6];
    uint8_t  revision;
    uint32_t rsdt_addr;
    /* ACPI 2.0+ fields */
    uint32_t length;
    uint64_t xsdt_addr;
    uint8_t  ext_checksum;
    uint8_t  reserved[3];
} acpi_rsdp_t;

/* MADT (APIC) Header */
typedef struct __attribute__((packed)) {
    acpi_sdt_header_t hdr;
    uint32_t          lapic_addr;
    uint32_t          flags;
} acpi_madt_t;

/* MADT entry types */
#define ACPI_MADT_TYPE_LAPIC        0
#define ACPI_MADT_TYPE_IOAPIC       1
#define ACPI_MADT_TYPE_ISO          2
#define ACPI_MADT_TYPE_LAPIC_ADDR   5

typedef struct __attribute__((packed)) {
    uint8_t type;
    uint8_t length;
} acpi_madt_entry_hdr_t;

typedef struct __attribute__((packed)) {
    acpi_madt_entry_hdr_t hdr;
    uint8_t               acpi_processor_id;
    uint8_t               apic_id;
    uint32_t              flags; /* bit 0 = enabled, bit 1 = online capable */
} acpi_madt_lapic_t;

typedef struct __attribute__((packed)) {
    acpi_madt_entry_hdr_t hdr;
    uint8_t               ioapic_id;
    uint8_t               reserved;
    uint32_t              ioapic_addr;
    uint32_t              gsi_base;
} acpi_madt_ioapic_t;

typedef struct __attribute__((packed)) {
    acpi_madt_entry_hdr_t hdr;
    uint8_t               bus_source;
    uint8_t               irq_source;
    uint32_t              gsi;
    uint16_t              flags;
} acpi_madt_iso_t;

/* HPET Description Table (minimum subset) */
typedef struct __attribute__((packed)) {
    acpi_sdt_header_t hdr;
    uint32_t          event_timer_block_id;
    uint8_t           addr_space_id;
    uint8_t           reg_bit_width;
    uint8_t           reg_bit_offset;
    uint8_t           reserved;
    uint64_t          address;
    uint8_t           hpet_number;
    uint16_t          min_tick;
    uint8_t           page_protection;
} acpi_hpet_table_t;

typedef struct {
    uint64_t lapic_addr;
    uint32_t cpu_count;
    uint8_t  cpu_apic_ids[ACPI_MAX_CPUS];
    uint32_t ioapic_count;
    uint32_t ioapic_addrs[ACPI_MAX_IOAPICS];
    uint32_t ioapic_gsi_bases[ACPI_MAX_IOAPICS];
    uint32_t iso_count;
    uint8_t  iso_irq[ACPI_MAX_ISO];
    uint32_t iso_gsi[ACPI_MAX_ISO];
    uint64_t hpet_addr;
    int      has_hpet;
} acpi_platform_info_t;

uint8_t acpi_checksum(const void *ptr, size_t len);
int     acpi_validate_rsdp(const acpi_rsdp_t *rsdp);
int     acpi_parse_madt(const acpi_madt_t *madt, acpi_platform_info_t *out);
int     acpi_parse_hpet(const acpi_hpet_table_t *hpet, acpi_platform_info_t *out);

#endif /* ATOM_BOOT_ACPI_H */
