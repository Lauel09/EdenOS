/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2018 Johannes Lundberg
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */
/*
 * Memory the firmware set aside for Intel integrated graphics. Firmware does
 * not always report it as reserved, so i386_vm_init() removes it from the
 * usable memory whatever the memory map says.
 *
 * Adapted from FreeBSD sys/x86/pci/pci_early_quirks.c
 * (intel_graphics_stolen), commit a2ed92a9b1aa97bf2b4f5c926096952f79041ae0,
 * whose notice is above. Changed for XNU: configuration space is read
 * through ports CF8h/CFCh before any PCI support exists, and the range is
 * returned to the caller.
 */

#include <i386/cpuid.h>
#include <i386/hw_defs.h>
#include <i386/intel_gfx_ids.h>
#include <i386/intel_stolen.h>
#include <i386/intel_stolen_decode.h>
#include <i386/pio.h>
#include <pexpert/pexpert.h>

/* Bus 0, device 2, function 0. */
#define INTEL_GFX_SLOT          2

#define PCIR_VENDOR             0x00
#define PCIR_DEVICE             0x02
#define PCIR_SUBCLASS           0x0a

struct intel_gfx_device {
	uint16_t                        vendor;
	uint16_t                        device;
	enum intel_stolen_layout        layout;
};

static const struct intel_gfx_device intel_gfx_devices[] = {
	INTEL_I915G_IDS(INTEL_STOLEN_GEN3),
	INTEL_I915GM_IDS(INTEL_STOLEN_GEN3),
	INTEL_I945G_IDS(INTEL_STOLEN_GEN3),
	INTEL_I945GM_IDS(INTEL_STOLEN_GEN3),
	INTEL_VLV_IDS(INTEL_STOLEN_GEN6),
	INTEL_PINEVIEW_IDS(INTEL_STOLEN_GEN3),
	INTEL_I965G_IDS(INTEL_STOLEN_GEN3),
	INTEL_G33_IDS(INTEL_STOLEN_GEN3),
	INTEL_I965GM_IDS(INTEL_STOLEN_GEN3),
	INTEL_GM45_IDS(INTEL_STOLEN_GEN3),
	INTEL_G45_IDS(INTEL_STOLEN_GEN3),
	INTEL_IRONLAKE_D_IDS(INTEL_STOLEN_GEN3),
	INTEL_IRONLAKE_M_IDS(INTEL_STOLEN_GEN3),
	INTEL_SNB_D_IDS(INTEL_STOLEN_GEN6),
	INTEL_SNB_M_IDS(INTEL_STOLEN_GEN6),
	INTEL_IVB_M_IDS(INTEL_STOLEN_GEN6),
	INTEL_IVB_D_IDS(INTEL_STOLEN_GEN6),
	INTEL_HSW_IDS(INTEL_STOLEN_GEN6),
	INTEL_BDW_IDS(INTEL_STOLEN_GEN8),
	INTEL_CHV_IDS(INTEL_STOLEN_CHV),
	INTEL_SKL_IDS(INTEL_STOLEN_GEN9),
	INTEL_BXT_IDS(INTEL_STOLEN_GEN9),
	INTEL_KBL_IDS(INTEL_STOLEN_GEN9),
	INTEL_CFL_IDS(INTEL_STOLEN_GEN9),
	INTEL_GLK_IDS(INTEL_STOLEN_GEN9),
	INTEL_CNL_IDS(INTEL_STOLEN_GEN9),
	INTEL_ICL_11_IDS(INTEL_STOLEN_GEN11),
	INTEL_EHL_IDS(INTEL_STOLEN_GEN11),
	INTEL_JSL_IDS(INTEL_STOLEN_GEN11),
	INTEL_TGL_12_IDS(INTEL_STOLEN_GEN11),
	INTEL_RKL_IDS(INTEL_STOLEN_GEN11),
	INTEL_ADLS_IDS(INTEL_STOLEN_GEN11),
	INTEL_ADLP_IDS(INTEL_STOLEN_GEN11),
	INTEL_ADLN_IDS(INTEL_STOLEN_GEN11),
	INTEL_RPLS_IDS(INTEL_STOLEN_GEN11),
	INTEL_RPLP_IDS(INTEL_STOLEN_GEN11),
};

static uint32_t
pci_early_read32(uint32_t slot, uint32_t reg)
{
	outl(cfgAdr, 0x80000000U | (slot << 11) | (reg & 0xfc));
	return inl(cfgDat);
}

static uint16_t
pci_early_read16(uint32_t slot, uint32_t reg)
{
	return (uint16_t)(pci_early_read32(slot, reg) >> ((reg & 2) * 8));
}

boolean_t
intel_stolen_memory(uint64_t *base, uint64_t *size)
{
	const struct intel_gfx_device   *dev = NULL;
	uint32_t                        ctrl, low, high = 0;
	uint16_t                        device;
	unsigned int                    i;

	if (pci_early_read16(INTEL_GFX_SLOT, PCIR_VENDOR) != PCI_VENDOR_INTEL ||
	    pci_early_read16(INTEL_GFX_SLOT, PCIR_SUBCLASS) != PCI_CLASS_VGA) {
		return FALSE;
	}
	device = pci_early_read16(INTEL_GFX_SLOT, PCIR_DEVICE);

	for (i = 0; i < sizeof(intel_gfx_devices) / sizeof(intel_gfx_devices[0]); i++) {
		if (intel_gfx_devices[i].device == device) {
			dev = &intel_gfx_devices[i];
			break;
		}
	}
	if (dev == NULL) {
		kprintf("Intel graphics %04x: stolen memory layout not known\n",
		    device);
		return FALSE;
	}

	if (dev->layout == INTEL_STOLEN_GEN3) {
		ctrl = pci_early_read16(0, I830_GMCH_CTRL);
	} else {
		ctrl = pci_early_read16(INTEL_GFX_SLOT, SNB_GMCH_CTRL);
	}
	if (dev->layout == INTEL_STOLEN_GEN11) {
		low = pci_early_read32(INTEL_GFX_SLOT, INTEL_GEN11_BSM_DW0);
		high = pci_early_read32(INTEL_GFX_SLOT, INTEL_GEN11_BSM_DW1);
	} else {
		low = pci_early_read32(INTEL_GFX_SLOT, INTEL_BSM);
	}
	*base = intel_stolen_base(low, high);
	*size = intel_stolen_size(dev->layout, ctrl);

	return *base != 0 && *size != 0;
}
