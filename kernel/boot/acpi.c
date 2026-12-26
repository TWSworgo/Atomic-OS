#include "acpi.h"

static int sig_eq(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (a[i] != b[i]) return 0;
    }
    return 1;
}

uint8_t acpi_checksum(const void *ptr, size_t len) {
    if (!ptr) return 1;
    const uint8_t *bytes = (const uint8_t *)ptr;
    uint8_t sum = 0;
    for (size_t i = 0; i < len; i++) {
        sum = (uint8_t)(sum + bytes[i]);
    }
    return sum;
}

int acpi_validate_rsdp(const acpi_rsdp_t *rsdp) {
    if (!rsdp) return -1;
    if (!sig_eq(rsdp->signature, "RSD PTR ", 8)) return -1;
    if (acpi_checksum(rsdp, 20) != 0) return -1;
    if (rsdp->revision >= 2) {
        if (rsdp->length < 36) return -1;
        if (acpi_checksum(rsdp, rsdp->length) != 0) return -1;
    }
    return 0;
}

int acpi_parse_madt(const acpi_madt_t *madt, acpi_platform_info_t *out) {
    if (!madt || !out) return -1;
    if (!sig_eq(madt->hdr.signature, "APIC", 4)) return -1;
    if (madt->hdr.length < sizeof(acpi_madt_t)) return -1;
    if (acpi_checksum(madt, madt->hdr.length) != 0) return -1;

    out->lapic_addr = (uint64_t)madt->lapic_addr;

    const uint8_t *base = (const uint8_t *)madt;
    uint32_t offset = (uint32_t)sizeof(acpi_madt_t);

    while (offset + sizeof(acpi_madt_entry_hdr_t) <= madt->hdr.length) {
        const acpi_madt_entry_hdr_t *eh = (const acpi_madt_entry_hdr_t *)(base + offset);
        if (eh->length < sizeof(acpi_madt_entry_hdr_t) || offset + eh->length > madt->hdr.length) {
            return -1;
        }

        if (eh->type == ACPI_MADT_TYPE_LAPIC && eh->length >= sizeof(acpi_madt_lapic_t)) {
            const acpi_madt_lapic_t *la = (const acpi_madt_lapic_t *)eh;
            if ((la->flags & 0x3U) != 0 && out->cpu_count < ACPI_MAX_CPUS) {
                out->cpu_apic_ids[out->cpu_count++] = la->apic_id;
            }
        } else if (eh->type == ACPI_MADT_TYPE_IOAPIC && eh->length >= sizeof(acpi_madt_ioapic_t)) {
            const acpi_madt_ioapic_t *io = (const acpi_madt_ioapic_t *)eh;
            if (out->ioapic_count < ACPI_MAX_IOAPICS) {
                uint32_t idx = out->ioapic_count++;
                out->ioapic_addrs[idx]     = io->ioapic_addr;
                out->ioapic_gsi_bases[idx] = io->gsi_base;
            }
        } else if (eh->type == ACPI_MADT_TYPE_ISO && eh->length >= sizeof(acpi_madt_iso_t)) {
            const acpi_madt_iso_t *iso = (const acpi_madt_iso_t *)eh;
            if (out->iso_count < ACPI_MAX_ISO) {
                uint32_t idx = out->iso_count++;
                out->iso_irq[idx] = iso->irq_source;
                out->iso_gsi[idx] = iso->gsi;
            }
        } else if (eh->type == ACPI_MADT_TYPE_LAPIC_ADDR && eh->length >= 12) {
            uint64_t override_addr = 0;
            const uint8_t *p = base + offset + 4;
            for (int i = 0; i < 8; i++) {
                override_addr |= ((uint64_t)p[i]) << (i * 8);
            }
            out->lapic_addr = override_addr;
        }

        offset += eh->length;
    }
    return 0;
}

int acpi_parse_hpet(const acpi_hpet_table_t *hpet, acpi_platform_info_t *out) {
    if (!hpet || !out) return -1;
    if (!sig_eq(hpet->hdr.signature, "HPET", 4)) return -1;
    if (hpet->hdr.length < sizeof(acpi_hpet_table_t)) return -1;
    if (acpi_checksum(hpet, hpet->hdr.length) != 0) return -1;

    out->hpet_addr = hpet->address;
    out->has_hpet  = 1;
    return 0;
}
