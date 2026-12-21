/*
 * Copyright (c) 2026 EdenOS Project. All rights reserved.
 *
 * Arch-neutral interface between IOACPIFamily core / uACPI OSAL and
 * architecture-specific backends under arch/i386/ and arch/arm64/.
 */

#ifndef _IOACPIFAMILY_ACPI_ARCH_H
#define _IOACPIFAMILY_ACPI_ARCH_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

class IOService;
class OSArray;
class ACPIPlatformExpert;

/* SystemIO port access (x86 in/out; safe no-op/0xFF on arm64). */
uint8_t  acpi_arch_io_read8(uint16_t port);
uint16_t acpi_arch_io_read16(uint16_t port);
uint32_t acpi_arch_io_read32(uint16_t port);
void     acpi_arch_io_write8(uint16_t port, uint8_t val);
void     acpi_arch_io_write16(uint16_t port, uint16_t val);
void     acpi_arch_io_write32(uint16_t port, uint32_t val);

/* Register an ECAM (MCFG) segment for PCI configuration access. */
void acpi_arch_register_ecam(uint16_t segment, uint8_t start_bus,
                             uint8_t end_bus, uint64_t base_addr);

/* PCI configuration space read/write (ECAM first, x86 0xCF8/0xCFC fallback on i386/x86_64). */
bool acpi_arch_pci_read(uint16_t segment, uint8_t bus, uint8_t dev, uint8_t fn,
                        uint32_t offset, uint8_t width_bytes, uint64_t *out_val);
bool acpi_arch_pci_write(uint16_t segment, uint8_t bus, uint8_t dev, uint8_t fn,
                         uint32_t offset, uint8_t width_bytes, uint64_t val);

/* Platform identity strings. */
bool acpi_arch_get_model_name(char *name, int maxLength);
bool acpi_arch_get_machine_name(char *name, int maxLength);

/* Legacy PIC disable (x86 only; no-op on arm64). */
void acpi_arch_disable_legacy_pic(void);

/* Power/reset using parsed FADT parameters (with arch-appropriate fallback). */
struct acpi_power_params {
    uint32_t pm1a_cnt_blk;
    uint32_t pm1b_cnt_blk;
    uint16_t s5_slp_typa;
    uint16_t s5_slp_typb;
    bool     s5_valid;
    uint64_t reset_reg_addr;
    uint8_t  reset_reg_space; /* 0=SystemMemory, 1=SystemIO */
    uint8_t  reset_value;
    bool     reset_supported;
    uint16_t arm_boot_arch;
};

void acpi_arch_set_power_params(const struct acpi_power_params *params);
int  acpi_arch_halt_restart(unsigned int type);

/* Interrupt controller setup (AppleAPIC on x86; GIC coexistence on arm64). */
void acpi_arch_setup_interrupt_controller(ACPIPlatformExpert *pe, IOService *nub);

/* Parse and publish MADT records for the current architecture (and cross-arch
 * fields like GICC/GICD/GICR/ITS + LAPIC/x2APIC/IOAPIC). */
void acpi_arch_parse_madt(ACPIPlatformExpert *pe, const uint8_t *madt,
                          uint32_t length, IOService *nub, OSArray *cpuArray);

/* Platform RTC hooks (CMOS RTC on x86; 0/no-op on arm64). */
long acpi_arch_get_gmt_time(void);
void acpi_arch_set_gmt_time(long secs);

#endif /* _IOACPIFAMILY_ACPI_ARCH_H */
