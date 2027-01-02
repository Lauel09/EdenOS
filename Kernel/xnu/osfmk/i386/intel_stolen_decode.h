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
/*-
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
 * Decoding of the Intel integrated graphics stolen memory registers, from
 * FreeBSD sys/x86/pci/pci_early_quirks.c and .h, commit
 * a2ed92a9b1aa97bf2b4f5c926096952f79041ae0, whose notices are above. Changed for
 * XNU: takes register values rather than reading them, so that
 * tools/tests/x86-decode-host-test.sh can check it.
 */
#ifndef _I386_INTEL_STOLEN_DECODE_H_
#define _I386_INTEL_STOLEN_DECODE_H_

#include <stdint.h>

#define	PCI_VENDOR_INTEL	0x8086
#define	PCI_CLASS_VGA		0x0300

#define	INTEL_BSM		0x5c
#define	INTEL_GEN11_BSM_DW0	0xc0
#define	INTEL_GEN11_BSM_DW1	0xc4
#define	INTEL_BSM_MASK		(-(1u << 20))

#define	INTEL_GMCH_CTRL		0x52
#define	INTEL_GMCH_VGA_DISABLE  (1 << 1)
#define	SNB_GMCH_CTRL		0x50
#define	SNB_GMCH_GGMS_SHIFT	8 /* GTT Graphics Memory Size */
#define	SNB_GMCH_GGMS_MASK	0x3
#define	SNB_GMCH_GMS_SHIFT	3 /* Graphics Mode Select */
#define	SNB_GMCH_GMS_MASK	0x1f
#define	BDW_GMCH_GGMS_SHIFT	6
#define	BDW_GMCH_GGMS_MASK	0x3
#define	BDW_GMCH_GMS_SHIFT	8
#define	BDW_GMCH_GMS_MASK	0xff

#define	I830_GMCH_CTRL			0x52
#define	I830_GMCH_GMS_MASK		0x70
#define	I830_GMCH_GMS_LOCAL		0x10
#define	I830_GMCH_GMS_STOLEN_512	0x20
#define	I830_GMCH_GMS_STOLEN_1024	0x30
#define	I830_GMCH_GMS_STOLEN_8192	0x40

#define	I855_GMCH_GMS_MASK		0xF0
#define	I855_GMCH_GMS_STOLEN_0M		0x0
#define	I855_GMCH_GMS_STOLEN_1M		(0x1 << 4)
#define	I855_GMCH_GMS_STOLEN_4M		(0x2 << 4)
#define	I855_GMCH_GMS_STOLEN_8M		(0x3 << 4)
#define	I855_GMCH_GMS_STOLEN_16M	(0x4 << 4)
#define	I855_GMCH_GMS_STOLEN_32M	(0x5 << 4)
#define	I915_GMCH_GMS_STOLEN_48M	(0x6 << 4)
#define	I915_GMCH_GMS_STOLEN_64M	(0x7 << 4)
#define	G33_GMCH_GMS_STOLEN_128M	(0x8 << 4)
#define	G33_GMCH_GMS_STOLEN_256M	(0x9 << 4)
#define	INTEL_GMCH_GMS_STOLEN_96M	(0xa << 4)
#define	INTEL_GMCH_GMS_STOLEN_160M	(0xb << 4)
#define	INTEL_GMCH_GMS_STOLEN_224M	(0xc << 4)
#define	INTEL_GMCH_GMS_STOLEN_352M	(0xd << 4)


/* Which register layout a device has. */
enum intel_stolen_layout {
	INTEL_STOLEN_GEN3,
	INTEL_STOLEN_GEN6,
	INTEL_STOLEN_GEN8,
	INTEL_STOLEN_GEN9,
	INTEL_STOLEN_CHV,
	INTEL_STOLEN_GEN11,
};

#define	INTEL_MIB(v)	((uint64_t)(v) << 20)

/*
 * Size in bytes from the graphics control register: I830_GMCH_CTRL of the
 * host bridge for gen3, SNB_GMCH_CTRL of the graphics device otherwise.
 */
static inline uint64_t
intel_stolen_size(enum intel_stolen_layout layout, uint32_t ctrl)
{
	uint64_t val;

	switch (layout) {
	case INTEL_STOLEN_GEN3:
		switch (ctrl & I855_GMCH_GMS_MASK) {
		case I855_GMCH_GMS_STOLEN_1M:
			return INTEL_MIB(1);
		case I855_GMCH_GMS_STOLEN_4M:
			return INTEL_MIB(4);
		case I855_GMCH_GMS_STOLEN_8M:
			return INTEL_MIB(8);
		case I855_GMCH_GMS_STOLEN_16M:
			return INTEL_MIB(16);
		case I855_GMCH_GMS_STOLEN_32M:
			return INTEL_MIB(32);
		case I915_GMCH_GMS_STOLEN_48M:
			return INTEL_MIB(48);
		case I915_GMCH_GMS_STOLEN_64M:
			return INTEL_MIB(64);
		case G33_GMCH_GMS_STOLEN_128M:
			return INTEL_MIB(128);
		case G33_GMCH_GMS_STOLEN_256M:
			return INTEL_MIB(256);
		case INTEL_GMCH_GMS_STOLEN_96M:
			return INTEL_MIB(96);
		case INTEL_GMCH_GMS_STOLEN_160M:
			return INTEL_MIB(160);
		case INTEL_GMCH_GMS_STOLEN_224M:
			return INTEL_MIB(224);
		case INTEL_GMCH_GMS_STOLEN_352M:
			return INTEL_MIB(352);
		}
		return 0;
	case INTEL_STOLEN_GEN6:
		val = (ctrl >> SNB_GMCH_GMS_SHIFT) & SNB_GMCH_GMS_MASK;
		return val * INTEL_MIB(32);
	case INTEL_STOLEN_GEN8:
		val = (ctrl >> BDW_GMCH_GMS_SHIFT) & BDW_GMCH_GMS_MASK;
		return val * INTEL_MIB(32);
	case INTEL_STOLEN_CHV:
		val = (ctrl >> SNB_GMCH_GMS_SHIFT) & SNB_GMCH_GMS_MASK;
		/*
		 * 0x0  to 0x10: 32MB increments starting at 0MB
		 * 0x11 to 0x16: 4MB increments starting at 8MB
		 * 0x17 to 0x1d: 4MB increments start at 36MB
		 */
		if (val < 0x11) {
			return val * INTEL_MIB(32);
		} else if (val < 0x17) {
			return (val - 0x11) * INTEL_MIB(4) + INTEL_MIB(8);
		}
		return (val - 0x17) * INTEL_MIB(4) + INTEL_MIB(36);
	case INTEL_STOLEN_GEN9:
	case INTEL_STOLEN_GEN11:
		val = (ctrl >> BDW_GMCH_GMS_SHIFT) & BDW_GMCH_GMS_MASK;
		/* 0x0  to 0xEF: 32MB increments starting at 0MB */
		/* 0xF0 to 0xFE: 4MB increments starting at 4MB */
		if (val < 0xF0) {
			return val * INTEL_MIB(32);
		}
		return (val - 0xF0) * INTEL_MIB(4) + INTEL_MIB(4);
	}
	return 0;
}

/* Base address: bsm_high is zero except on gen11. */
static inline uint64_t
intel_stolen_base(uint32_t bsm_low, uint32_t bsm_high)
{
	return ((uint64_t)bsm_high << 32) | (bsm_low & INTEL_BSM_MASK);
}

#endif /* _I386_INTEL_STOLEN_DECODE_H_ */
