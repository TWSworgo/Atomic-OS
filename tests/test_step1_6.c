#include <stdio.h>
#include <assert.h>
#include <string.h>

#include "acpi.h"
#include "uefi_boot.h"

static void finalize_checksum(void *buf, size_t len, uint8_t *checksum_field) {
    *checksum_field = 0;
    uint8_t sum = acpi_checksum(buf, len);
    *checksum_field = (uint8_t)(0U - sum);
}

static void test_acpi_rsdp_madt_hpet(void) {
    acpi_rsdp_t rsdp;
    memset(&rsdp, 0, sizeof(rsdp));
    memcpy(rsdp.signature, "RSD PTR ", 8);
    rsdp.revision  = 2;
    rsdp.length    = sizeof(acpi_rsdp_t);
    rsdp.xsdt_addr = 0x10000000ULL;
    finalize_checksum(&rsdp, 20, &rsdp.checksum);
    finalize_checksum(&rsdp, rsdp.length, &rsdp.ext_checksum);
    assert(acpi_validate_rsdp(&rsdp) == 0);

    /* Corrupt byte -> must fail checksum */
    rsdp.oem_id[0] = 'X';
    assert(acpi_validate_rsdp(&rsdp) != 0);

    /* Build synthetic MADT with 2 LAPICs (1 disabled), 1 IOAPIC, 1 ISO */
    uint8_t buf[256];
    memset(buf, 0, sizeof(buf));
    acpi_madt_t *madt = (acpi_madt_t *)buf;
    memcpy(madt->hdr.signature, "APIC", 4);
    madt->lapic_addr = 0xFEE00000U;
    size_t pos = sizeof(acpi_madt_t);

    acpi_madt_lapic_t *l0 = (acpi_madt_lapic_t *)(buf + pos);
    l0->hdr.type = ACPI_MADT_TYPE_LAPIC; l0->hdr.length = sizeof(*l0);
    l0->apic_id = 0; l0->flags = 1; pos += sizeof(*l0);

    acpi_madt_lapic_t *l1 = (acpi_madt_lapic_t *)(buf + pos);
    l1->hdr.type = ACPI_MADT_TYPE_LAPIC; l1->hdr.length = sizeof(*l1);
    l1->apic_id = 1; l1->flags = 1; pos += sizeof(*l1);

    acpi_madt_lapic_t *l2 = (acpi_madt_lapic_t *)(buf + pos);
    l2->hdr.type = ACPI_MADT_TYPE_LAPIC; l2->hdr.length = sizeof(*l2);
    l2->apic_id = 9; l2->flags = 0; /* disabled */ pos += sizeof(*l2);

    acpi_madt_ioapic_t *io = (acpi_madt_ioapic_t *)(buf + pos);
    io->hdr.type = ACPI_MADT_TYPE_IOAPIC; io->hdr.length = sizeof(*io);
    io->ioapic_addr = 0xFEC00000U; io->gsi_base = 0; pos += sizeof(*io);

    acpi_madt_iso_t *iso = (acpi_madt_iso_t *)(buf + pos);
    iso->hdr.type = ACPI_MADT_TYPE_ISO; iso->hdr.length = sizeof(*iso);
    iso->irq_source = 0; iso->gsi = 2; pos += sizeof(*iso);

    madt->hdr.length = (uint32_t)pos;
    finalize_checksum(madt, pos, &madt->hdr.checksum);

    acpi_platform_info_t plat;
    memset(&plat, 0, sizeof(plat));
    assert(acpi_parse_madt(madt, &plat) == 0);
    assert(plat.lapic_addr == 0xFEE00000ULL);
    assert(plat.cpu_count == 2U);
    assert(plat.cpu_apic_ids[0] == 0U && plat.cpu_apic_ids[1] == 1U);
    assert(plat.ioapic_count == 1U && plat.ioapic_addrs[0] == 0xFEC00000U);
    assert(plat.iso_count == 1U && plat.iso_irq[0] == 0U && plat.iso_gsi[0] == 2U);

    acpi_hpet_table_t hpet;
    memset(&hpet, 0, sizeof(hpet));
    memcpy(hpet.hdr.signature, "HPET", 4);
    hpet.hdr.length = sizeof(hpet);
    hpet.address    = 0xFED00000ULL;
    finalize_checksum(&hpet, sizeof(hpet), &hpet.hdr.checksum);
    assert(acpi_parse_hpet(&hpet, &plat) == 0);
    assert(plat.has_hpet == 1 && plat.hpet_addr == 0xFED00000ULL);

    fprintf(stderr, "[PASS] ACPI RSDP/MADT/HPET (cpus=%u, ioapics=%u, hpet=0x%llx)\n",
            plat.cpu_count, plat.ioapic_count, (unsigned long long)plat.hpet_addr);
}

static void test_uefi_boot_info(void) {
    atom_boot_info_t bi;
    memset(&bi, 0, sizeof(bi));
    bi.magic     = ATOM_UEFI_BOOT_MAGIC;
    bi.version   = 1;
    bi.rsdp_phys = 0x7FF0000ULL;
    bi.fb.fb_phys = 0xE0000000ULL;
    bi.fb.width   = 1280;
    bi.fb.height  = 720;
    bi.fb.pitch   = 1280 * 4;
    bi.fb.bpp     = 32;

    bi.mmap[0] = (uefi_mmap_entry_t){ 0x00100000ULL, 1024,  UEFI_MEM_USABLE };       /* 4 MiB */
    bi.mmap[1] = (uefi_mmap_entry_t){ 0x01000000ULL, 16384, UEFI_MEM_USABLE };       /* 64 MiB */
    bi.mmap[2] = (uefi_mmap_entry_t){ 0x07F00000ULL, 256,   UEFI_MEM_ACPI_RECLAIM }; /* 1 MiB */
    bi.mmap_count = 3;

    assert(uefi_validate_boot_info(&bi) == 0);
    uefi_mem_summary_t sum;
    uefi_summarize_memory(&bi, &sum);
    assert(sum.usable_regions == 2U);
    assert(sum.total_usable_bytes == 68ULL * 1024ULL * 1024ULL);
    assert(sum.largest_usable_start == 0x01000000ULL);
    assert(sum.total_reclaim_bytes == 1ULL * 1024ULL * 1024ULL);

    fprintf(stderr, "[PASS] UEFI Boot Handoff (usable=%llu MiB, reclaim=%llu MiB, fb=%ux%ux%u)\n",
            (unsigned long long)(sum.total_usable_bytes / (1024ULL * 1024ULL)),
            (unsigned long long)(sum.total_reclaim_bytes / (1024ULL * 1024ULL)),
            bi.fb.width, bi.fb.height, bi.fb.bpp);
}

int main(void) {
    test_acpi_rsdp_madt_hpet();
    test_uefi_boot_info();
    return 0;
}
