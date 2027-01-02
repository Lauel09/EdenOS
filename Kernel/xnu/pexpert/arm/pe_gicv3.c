/*
 * Copyright (c) 2026 ravynOS contributors. BSD-3-Clause. See LICENSES.md.
 *
 * GICv3 interrupt controller + ARM generic timer glue for QEMU virt
 * (AArch64), lane A2b. Register sequences mirror the stub-kernel probe
 * (tools/bootloader/test/gic_timer_probe_arm64.c, Docs/arm64/A2b.md)
 * which validates them under HVF. Runtime-selected from DT
 * (arm-io device_type "qemu-virt-io", compatible "arm,gic-v3"), so the
 * BCM2837-config kernel A1 builds runs unmodified on Apple-silicon
 * paths. All Group1: PPI/SGI/SPI signal the IRQ vector, whose handler
 * is registered through ml_install_interrupt_handler (the interface
 * sleh_irq dispatches through); the timer PPI is routed to
 * rtclock_intr exactly as sleh_fiq routes the AIC timer on Apple
 * platforms. EOI/deactivate use ICC_EOIR1_EL1/ICC_DIR_EL1
 * (EOImode=0). The decrementer stays the sysreg fallback in
 * ml_set_decrementer (CNTP_TVAL_EL0, tbd ops NULL), timebase is
 * CNTPCT_EL0 at the DT timebase-frequency (= CNTFRQ_EL0).
 */
#include <pexpert/pexpert.h>
#include <pexpert/protos.h>
#include <pexpert/device_tree.h>
#include <pexpert/arm/pe_gicv3.h>
#include <machine/machine_routines.h>
#include <machine/atomic.h> /* ISB_SY */

/* Declared in <arm/machine_cpu.h> / <arm/rtclock.h>, private headers
 * unavailable to pexpert; same local-decl shape as osfmk/arm64/sleh.c. */
extern void cpu_signal_handler(void);
extern void rtclock_intr(unsigned int is_user_context);
#if defined(__arm64__)
#include <arm64/proc_reg.h>
#include <pexpert/arm64/board_config.h>
#endif

#if defined(__arm64__)

/* GICv3 distributor offsets. */
#define GICD_CTLR        0x0000
#define GICD_TYPER       0x0004
#define GICD_IGROUPR     0x0080
#define GICD_ISENABLER   0x0100
#define GICD_ICENABLER   0x0180
#define GICD_IPRIORITYR  0x0400
#define GICD_ITARGETSR   0x0800
#define GICD_ICFGR       0x0c00
#define GICD_CTLR_ARE    (1u << 4)
#define GICD_CTLR_GRP1NS (1u << 1)
#define GICD_CTLR_GRP1S  (1u << 2)

/* GICv3 redistributor offsets; frames stride 0x20000 (0x10000 RD +
 * 0x10000 SGI). SGI/PPI regs are SGI-frame-relative: IGROUPR0=0x10080
 * (lane A2e; RD-relative 0x80 is unimplemented). */
#define GICR_CTLR        0x0000
#define GICR_TYPER       0x0008
#define GICR_WAKER       0x0014
#define GICR_IGROUPR0    0x10080
#define GICR_ISENABLER0  0x10100
#define GICR_IPRIORITYR0 0x10400
#define GICR_FRAME_SIZE  0x20000ULL

#define GIC_SPURIOUS     1023
#define GIC_SGI_MAX      15

vm_offset_t gGicdBase;
vm_offset_t gGicrBase;
uint32_t    gGicTimerPpi = 30; /* QEMU_VIRT_TIMER_EL1_PHYS_IRQ fallback */
boolean_t   gGicPresent;

static vm_offset_t gGicrRegionBase;
static vm_size_t   gGicrRegionSize;
static uint32_t    gGicLineCount;

/*
 * HVF cannot emulate MMIO loads/stores whose data abort carries no
 * valid instruction syndrome (ISV=0): pair, writeback, SIMD and
 * compiler-merged/scaled-index forms all trap QEMU's HVF backend
 * (hvf.c assert(isv)) even though real hardware tolerates them.
 * Route every GIC access through one plain ldr/str of the computed
 * address in a register — no offset, writeback or pairing is
 * expressible in these accessors (lane A2c; proof by disassembly
 * of pe_gicv3.o in Docs/arm64/A2c.md).
 */
static inline uint32_t
gic_rd32(vm_offset_t base, vm_offset_t off)
{
	uint32_t v;
	vm_offset_t addr = base + off;

	__asm__ volatile ("ldr %w0, [%1]" : "=r"(v) : "r"(addr) : "memory");
	return v;
}
static inline void
gic_wr32(vm_offset_t base, vm_offset_t off, uint32_t v)
{
	vm_offset_t addr = base + off;

	__asm__ volatile ("str %w1, [%0]" :: "r"(addr), "r"(v) : "memory");
}
static inline uint64_t
gic_rd64(vm_offset_t base, vm_offset_t off)
{
	uint64_t v;
	vm_offset_t addr = base + off;

	__asm__ volatile ("ldr %0, [%1]" : "=r"(v) : "r"(addr) : "memory");
	return v;
}

static uint32_t
gic_icc_ack(void)
{
	uint64_t iar;

	__asm__ volatile ("mrs %0, ICC_IAR1_EL1" : "=r"(iar));
	return (uint32_t)(iar & 0xffffffULL);
}

static void
gic_icc_eoi(uint32_t intid)
{
	/* ICC_CTLR_EL1.EOImode == 0: EOIR1 drops priority and deactivates
	 * the interrupt atomically. Writing ICC_DIR_EL1 with EOImode=0 is
	 * architecturally UNPREDICTABLE and adds an extra trap per IRQ. */
	__asm__ volatile ("msr ICC_EOIR1_EL1, %0" :: "r"((uint64_t)intid) : "memory");
	__asm__ volatile ("isb" ::: "memory");
}

/*
 * IRQ-vector handler (sleh_irq -> cdp->interrupt_handler): acknowledge
 * every pending interrupt, route timer PPI to rtclock_intr and SGIs to
 * cpu_signal_handler (mirroring sleh_fiq), EOI all. Other SPIs are
 * counted and EOI'd; device drivers register above this later.
 */
static uint64_t gGicIrqCount, gGicTimerCount, gGicSgiCount, gGicSpiCount;

/* Per-CPU SGI receive count (lane A2g SMP evidence): the boot CPU
 * sends one SGI0 per secondary after its online flag is set and
 * polls this counter for the ack. Index is the logical cpu id from
 * ml_get_cpu_number(MPIDR low32); bound generous vs the loader's
 * publish cap (BOOT-CONTRACT SS6). */
#define GIC_SGI_COUNT_MAX 64
static volatile uint32_t gGicSgiCountPerCpu[GIC_SGI_COUNT_MAX];

static unsigned int
gic_sgi_self_index(void)
{
	uint64_t mpidr;
	int      log_id;

	MRS(mpidr, "MPIDR_EL1");
	log_id = ml_get_cpu_number((uint32_t)mpidr);
	if (log_id < 0 || log_id >= GIC_SGI_COUNT_MAX) {
		return (unsigned int)(mpidr & 0xff) & (GIC_SGI_COUNT_MAX - 1);
	}
	return (unsigned int)log_id;
}

uint32_t
pe_gicv3_sgi_count(unsigned int log_id)
{
	if (log_id >= GIC_SGI_COUNT_MAX) {
		return 0;
	}
	return gGicSgiCountPerCpu[log_id];
}

/* Per-CPU timer-PPI count + global SGI total (lane A2g round 3
 * diagnostics): timer>0 with sgi-target==0 splits "handler/DAIF
 * dead on the secondary" from "SGI misrouted"; global/boot deltas
 * in the RavynDT probe detect misdelivery to the boot CPU. */
static volatile uint32_t gGicTimerCountPerCpu[GIC_SGI_COUNT_MAX];

uint32_t
pe_gicv3_timer_count(unsigned int log_id)
{
	if (log_id >= GIC_SGI_COUNT_MAX) {
		return 0;
	}
	return gGicTimerCountPerCpu[log_id];
}

uint64_t
pe_gicv3_sgi_count_total(void)
{
	return gGicSgiCount;
}

/* Raw ICC_SGI1R_EL1 write + TYPER affinity readback (lane A2g round 4:
 * cycle282 tim>0/all=0 proved the current TYPER-derived encode never
 * routes under HVF while the A2e probe's plain-Aff0 0x2 did; sweep
 * encodings in the boot probe and record the winner). */
void
pe_gicv3_send_sgi_raw(uint64_t sgi1r)
{
	/* Ensure prior normal-memory stores (e.g. cpu_signal mask) are
	 * globally visible before the SGI is generated (GICv3 spec). */
	__builtin_arm_dsb(DSB_ISHST);
	MSR("ICC_SGI1R_EL1", sgi1r);
	__builtin_arm_isb(ISB_SY);
}

uint32_t
pe_gicv3_frame_affinity(unsigned int frame)
{
	vm_size_t frames = gGicrRegionSize / GICR_FRAME_SIZE;

	if (frame >= frames) {
		return 0;
	}
	return (uint32_t)(gic_rd64(gGicrBase + frame * GICR_FRAME_SIZE,
	    GICR_TYPER) >> 32);
}

/* GICR_TYPER Affinity_Value is bits [63:32] with Aff0 at [39:32], Aff1
 * [47:40], Aff2 [55:48], Aff3 [63:56] (GICv3 spec): a packed Aff0..Aff3
 * 32-bit value when shifted down by 32. The earlier >>8 extraction compared
 * Aff0 against MPIDR Aff3; fixed in lane X3. */
static uint32_t
gicr_typer_affinity(uint64_t typer)
{
	return (uint32_t)(typer >> 32);
}

/* MPIDR_EL1 affinity packed the way GICR_TYPER reports it (Aff0 [7:0],
 * Aff1 [15:8], Aff2 [23:16], Aff3 [31:24]). MPIDR Aff3 is [39:32], NOT
 * [31:24]: casting the low 32 bits would treat MPIDR bit 31 (RES1) as
 * Aff3 and falsely report an Aff3 mismatch on any CPU whose TYPER
 * affinity is a genuine multi-group value. */
static uint32_t
mpidr_affinity(uint64_t mpidr)
{
	return (uint32_t)((mpidr & 0x00ffffffULL) |
	    (((mpidr >> 32) & 0xffULL) << 24));
}

/* True once a CPU's runtime MPIDR affinity and its redistributor TYPER
 * affinity are seen to differ only in Aff3. On real hardware the two agree;
 * a firmware/GIC model mismatch (Aff3 routing not implemented) is detected
 * here instead of being assumed. Routing follows the GIC affinity (what the
 * distributor uses), so no assumption about Aff3 is baked in. */
static boolean_t gGicAffinityQuirk;
static boolean_t gGicAffinityQuirkLogged;
/* Cached GICR_TYPER affinities populated during pe_gicv3_cpu_init so
 * pe_gicv3_send_sgi never traps to MMIO or races on GICR_WAKER. */
static uint32_t  gGicrFrameAff[GIC_SGI_COUNT_MAX];
static vm_size_t gGicrCachedFrames;

static void
pe_gicv3_irq_handler(__unused void *target, __unused void *refCon,
    __unused void *nub, __unused int source)
{
	for (;;) {
		uint32_t intid = gic_icc_ack();

		if (intid == GIC_SPURIOUS) {
			break;
		}
		__atomic_add_fetch(&gGicIrqCount, 1, __ATOMIC_RELAXED);
		if (intid == gGicTimerPpi) {
			__atomic_add_fetch(&gGicTimerCount, 1, __ATOMIC_RELAXED);
			gGicTimerCountPerCpu[gic_sgi_self_index()]++;
			/* timer_intr resyncs via setPop/ml_set_decrementer
			 * (CNTP_TVAL_EL0 reload clears ISTATUS), so the
			 * EOI+deactivate below cannot re-fire this PPI. */
			rtclock_intr(TRUE);
		} else if (intid <= GIC_SGI_MAX) {
			__atomic_add_fetch(&gGicSgiCount, 1, __ATOMIC_RELAXED);
			gGicSgiCountPerCpu[gic_sgi_self_index()]++;
			cpu_signal_handler();
		} else {
			__atomic_add_fetch(&gGicSpiCount, 1, __ATOMIC_RELAXED);
		}
		gic_icc_eoi(intid);
	}
}

boolean_t
pe_gicv3_map_from_dt(void)
{
	DTEntry entryP;
	uintptr_t *reg_prop;
	uint32_t prop_size;
	char *compat;

	if (SecureDTFindEntry("interrupt-controller", "master", &entryP) != kSuccess) {
		return FALSE;
	}
	if (SecureDTGetProperty(entryP, "compatible", (void **)&compat, &prop_size) != kSuccess ||
	    strncmp(compat, "arm,gic-v3", 10) != 0) {
		return FALSE;
	}
	if (SecureDTGetProperty(entryP, "reg", (void **)&reg_prop, &prop_size) != kSuccess ||
	    prop_size < 4 * sizeof(uintptr_t)) {
		kprintf("pe_gicv3: interrupt-controller reg missing/short (%u bytes)\n", prop_size);
		return FALSE;
	}
	/* arm-io ranges {0,0} on virt: reg addresses are absolute phys. */
	gGicdBase = (vm_offset_t)reg_prop[0];
	gGicrRegionBase = (vm_offset_t)reg_prop[2];
	gGicrRegionSize = (vm_size_t)reg_prop[3];
	gGicdBase = ml_io_map(gGicdBase, (vm_size_t)reg_prop[1]);
	gGicrBase = ml_io_map(gGicrRegionBase, gGicrRegionSize);
	if (gGicdBase == 0 || gGicrBase == 0) {
		kprintf("pe_gicv3: ml_io_map failed gicd=%lx gicr=%lx\n",
		    (unsigned long)gGicdBase, (unsigned long)gGicrBase);
		return FALSE;
	}

	/* EL1 physical timer PPI from the DT timer node (interrupts[0]). */
	if (SecureDTFindEntry("device_type", "timer", &entryP) == kSuccess &&
	    SecureDTGetProperty(entryP, "interrupts", (void **)&reg_prop, &prop_size) == kSuccess &&
	    prop_size >= sizeof(uint32_t)) {
		gGicTimerPpi = *(uint32_t *)reg_prop;
	}

	gGicPresent = TRUE;
	kprintf("pe_gicv3: GICD virt %lx GICR virt %lx timer PPI %u\n",
	    (unsigned long)gGicdBase, (unsigned long)gGicrBase, gGicTimerPpi);
	return TRUE;
}

void
pe_gicv3_distributor_init(void)
{
	uint32_t typer, i;

	typer = gic_rd32(gGicdBase, GICD_TYPER);
	gGicLineCount = ((typer & 0x1f) + 1) * 32;

	gic_wr32(gGicdBase, GICD_CTLR, 0);
	for (i = 32; i < gGicLineCount; i += 32) {
		gic_wr32(gGicdBase, GICD_ICENABLER + 4 * (i / 32), 0xffffffffu);
	}
	for (i = 0; i < gGicLineCount; i += 32) {
		gic_wr32(gGicdBase, GICD_IGROUPR + 4 * (i / 32), 0xffffffffu);
	}
	/* Affinity routing + Group1 enable (S+NS: QEMU DS=1 merges groups);
	 * Group0 stays off (no FIQ). */
	gic_wr32(gGicdBase, GICD_CTLR, GICD_CTLR_ARE | GICD_CTLR_GRP1NS | GICD_CTLR_GRP1S);
}

/* Clear ProcessorSleep, poll ChildrenAsleep==0. Iteration-bounded:
 * timebase_frequency_hz may not be published yet when cpu_init runs
 * at pe_arm_init_timer entry, so do not derive the bound from it. */
static void
gicr_wake(vm_offset_t frame)
{
	uint32_t waker = gic_rd32(frame, GICR_WAKER);
	uint32_t spins = 2000000;

	gic_wr32(frame, GICR_WAKER, waker & ~(1u << 1));
	while ((gic_rd32(frame, GICR_WAKER) & (1u << 2)) && spins-- > 0) {
		/* bounded poll */
	}
}

static vm_offset_t
gicr_frame_for_self(void)
{
	uint64_t mpidr;
	uint32_t self_aff;
	vm_size_t frames, f;

	MRS(mpidr, "MPIDR_EL1");
	self_aff = mpidr_affinity(mpidr);
	frames = gGicrRegionSize / GICR_FRAME_SIZE;
	if (frames == 0) {
		frames = 1;
	}
	for (f = 0; f < frames; f++) {
		vm_offset_t frame = gGicrBase + f * GICR_FRAME_SIZE;
		uint64_t typer;

		gicr_wake(frame); /* TYPER is 0 while ProcessorSleep=1 (probe fact) */
		typer = gic_rd64(frame, GICR_TYPER);
		/* TYPER affinity is the packed Aff0..Aff3 target; compare
		 * all four levels, then the low 24 bits (lane A2d, layout
		 * fixed lane X3/X4). */
		if (gicr_typer_affinity(typer) == self_aff) {
			return frame;
		}
		if ((gicr_typer_affinity(typer) & 0x00ffffffu) ==
		    (self_aff & 0x00ffffffu)) {
			return frame;
		}
	}
	/* No affinity match (e.g. HVF guest MPIDR Aff3 differs from the
	 * QEMU GIC affinity): fall back to the Aff0 index when in range —
	 * frame order follows affinity order on QEMU virt — else frame 0.
	 * pe_gicv3_cpu_init programs every frame anyway (lane A2d), so
	 * this only affects which frame is reported as "self". */
	if ((mpidr & 0xffULL) < frames) {
		kprintf("pe_gicv3: no GICR frame for mpidr %llx, using Aff0 frame %llu\n",
		    (unsigned long long)mpidr, (unsigned long long)(mpidr & 0xffULL));
		return gGicrBase + (mpidr & 0xffULL) * GICR_FRAME_SIZE;
	}
	kprintf("pe_gicv3: no GICR frame for mpidr %llx, using frame 0\n",
	    (unsigned long long)mpidr);
	return gGicrBase;
}

void
pe_gicv3_cpu_init(void)
{
	vm_offset_t frame;
	vm_size_t   frames, f;

	frame = gicr_frame_for_self();

	/* Lane X3/X4: detect (do not assume) a GIC affinity mismatch -- the
	 * packed MPIDR affinity and GICR_TYPER differ only in Aff3. */
	{
		uint64_t mpidr, typer;
		uint32_t aff;

		MRS(mpidr, "MPIDR_EL1");
		aff = mpidr_affinity(mpidr);
		gicr_wake(frame);
		typer = gic_rd64(frame, GICR_TYPER);
		if ((aff & 0x00ffffffu) ==
		    (gicr_typer_affinity(typer) & 0x00ffffffu) &&
		    (aff & 0xff000000u) !=
		    (gicr_typer_affinity(typer) & 0xff000000u)) {
			gGicAffinityQuirk = TRUE;
			if (!gGicAffinityQuirkLogged) {
				gGicAffinityQuirkLogged = TRUE;
				kprintf("pe_gicv3: affinity quirk: MPIDR aff 0x%x vs GICR_TYPER 0x%x"
				    " (Aff3 differs; SGI routing follows the GIC affinity)\n",
				    (unsigned)aff, (unsigned)gicr_typer_affinity(typer));
			}
		}
	}

	/* Lane A2d: wake + program EVERY published frame, not only the
	 * self frame. TYPER affinity matching is unreliable under HVF
	 * (guest MPIDR Aff3 != QEMU GIC affinity; probe cycles5-7 read
	 * TYPER/WAKER back as 0), and enabling a PPI/SGI in another
	 * CPU's frame is idempotent and required before that CPU runs
	 * its own cpu_init. Own-frame identity only matters for the
	 * log line below; the ICC init remains per-CPU. */
	frames = gGicrRegionSize / GICR_FRAME_SIZE;
	if (frames == 0) {
		frames = 1;
	}
	if (frames > GIC_SGI_COUNT_MAX) {
		frames = GIC_SGI_COUNT_MAX;
	}
	for (f = 0; f < frames; f++) {
		vm_offset_t fr = gGicrBase + f * GICR_FRAME_SIZE;

		gicr_wake(fr);
		gGicrFrameAff[f] = gicr_typer_affinity(gic_rd64(fr, GICR_TYPER));
		/* IGROUPR bit=1 selects Group1 (0=Group0): SGIs 0-15 + timer PPI. */
		gic_wr32(fr, GICR_IGROUPR0, 0xffffu | (1u << gGicTimerPpi));
		gic_wr32(fr, GICR_ISENABLER0, (1u << gGicTimerPpi) | 0xffffu);
	}
	__atomic_store_n(&gGicrCachedFrames, frames, __ATOMIC_RELEASE);
	kprintf("pe_gicv3: cpu_init frames=%lu self_frame_offset=%lu "
	    "isenabler0_self=0x%x\n",
	    (unsigned long)frames,
	    (unsigned long)(frame - gGicrBase),
	    gic_rd32(frame, GICR_ISENABLER0));

	/* CPU interface: SRE on, EOImode=0, unmask all priorities, Group1. */
	MSR("ICC_SRE_EL1", 1);
	__builtin_arm_isb(ISB_SY);
	MSR("ICC_CTLR_EL1", 0);
	MSR("ICC_PMR_EL1", 0xff);
	MSR("ICC_BPR1_EL1", 0);
	MSR("ICC_IGRPEN0_EL1", 0);
	MSR("ICC_IGRPEN1_EL1", 1);
	__builtin_arm_isb(ISB_SY);

	ml_install_interrupt_handler(NULL, 0, NULL, pe_gicv3_irq_handler, NULL);
}

void
pe_gicv3_send_sgi(uint32_t cpu_mpidr, uint32_t intid)
{
	/* ICC_SGI1R_EL1 (GICv3 spec): INTID [27:24], TargetList [15:0] is a
	 * MASK of Aff0[3:0] (bit n = CPU with Aff0=n in the Aff1/2/3 group),
	 * Aff1 [23:16] = MPIDR[15:8], Aff2 [39:32] = MPIDR[23:16],
	 * Aff3 [55:48] = MPIDR[31:24], IRM=0.
	 *
	 * Lane X3/X4: encode the full Aff0-Aff3 affinity generally. The target
	 * redistributor's TYPER affinity is the affinity the GIC actually
	 * routes by; on real hardware it equals the CPU's MPIDR affinity.
	 * cpu_mpidr is the DT reg truncated to 32 bits by the kernel, so it
	 * carries Aff0-Aff2 only; the frame match below recovers the full
	 * TYPER affinity. A detected MPIDR/TYPER Aff3 mismatch
	 * (gGicAffinityQuirk, logged at cpu_init) drops Aff3 because such a
	 * GIC model routes plain-Aff0 shapes only. The old code zeroed Aff3
	 * unconditionally, which was wrong for genuine multi-group hardware. */
	uint32_t aff = cpu_mpidr;
	vm_size_t frames = __atomic_load_n(&gGicrCachedFrames, __ATOMIC_ACQUIRE);
	vm_size_t f;
	int matched = 0;

	for (f = 0; f < frames; f++) {
		if (gGicrFrameAff[f] == cpu_mpidr) {
			aff = cpu_mpidr;
			matched = 1;
			break;
		}
	}
	if (!matched) {
		for (f = 0; f < frames; f++) {
			if ((gGicrFrameAff[f] & 0x00ffffffu) ==
			    (cpu_mpidr & 0x00ffffffu)) {
				aff = gGicrFrameAff[f];
				matched = 1;
				break;
			}
		}
	}
	if (!matched && (cpu_mpidr & 0xff) < frames) {
		/* Frame order follows affinity order: last-resort Aff0 index. */
		aff = gGicrFrameAff[cpu_mpidr & 0xff];
	}
	if (gGicAffinityQuirk) {
		/* Detected HVF GIC model: its topology has no Aff3 (the
		 * distributor routes plain-Aff0 shapes only). Only in this
		 * detected and logged case is Aff3 dropped; real multi-group
		 * hardware keeps the full spec encoding. */
		aff &= 0x00ffffffu;
	}

	uint64_t sgi = ((uint64_t)(intid & 0xf) << 24) |
	    (1ULL << (aff & 0xf)) |
	    ((uint64_t)((aff >> 8) & 0xff) << 16) |
	    ((uint64_t)((aff >> 16) & 0xff) << 32) |
	    ((uint64_t)((aff >> 24) & 0xff) << 48);

	/* Order prior memory writes (cpu_signal bitmask / xcall args) before SGI. */
	__builtin_arm_dsb(DSB_ISHST);
	MSR("ICC_SGI1R_EL1", sgi);
	__builtin_arm_isb(ISB_SY);
}

#else /* !__arm64__ */
/* pexpert/arm64 builds only; x86_64 pexpert never lists this file. */
#endif /* __arm64__ */
