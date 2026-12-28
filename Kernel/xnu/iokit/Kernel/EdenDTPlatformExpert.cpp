/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * EdenDTPlatformExpert - ravynOS device-tree platform expert for the
 * QEMU virt machine (lane A1d, Docs/arm64/A1d.md).
 *
 * See EdenDTPlatformExpert.h. Inherited start/configure run
 * IOPlatformExpert::start -> IODTPlatformExpert::configure ->
 * processTopLevel, which publishes /cpus and the loader DT's
 * top-level children (chosen, memory-map, arm-io, psci, and pci
 * once the loader publishes it) as IOPlatformDevice nubs.
 */
#include <IOKit/IOCatalogue.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOLib.h>
#include <machine/machine_routines.h>
#include <libkern/c++/OSArray.h>
#include <string.h>

/* Lane A2g: pe_psci.h/pe_gicv3.h are pexpert-private headers (not
 * exported to the iokit build); declare the three entry points
 * used here with the same shapes as those headers. */
extern "C" {
extern boolean_t pe_psci_present(void);
extern int32_t pe_psci_cpu_on(uint32_t cpu_affinity, vm_offset_t entry_phys,
    vm_offset_t context);
extern int32_t pe_psci_system_off(void);
extern int32_t pe_psci_system_reset(void);
extern boolean_t gGicPresent;
extern uint32_t pe_gicv3_sgi_count(unsigned int log_id);
extern uint32_t pe_gicv3_timer_count(unsigned int log_id);
extern uint64_t pe_gicv3_sgi_count_total(void);
extern void pe_gicv3_send_sgi_raw(uint64_t sgi1r);
extern uint32_t pe_gicv3_frame_affinity(unsigned int frame);
extern char LowResetVectorBase;	/* start.s reset-vector entry */
}
#include <mach/mach_time.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSUnserialize.h>
#include <pexpert/arm64/eden_early_trace.h>
#include <IOKit/IOKitKeys.h>
#include <libkern/crypto/sha1.h>
#include <uuid/uuid.h>
#include "EdenDTPlatformExpert.h"

#define super IODTPlatformExpert

OSDefineMetaClassAndStructors(EdenDTPlatformExpert, IODTPlatformExpert)

IOService *
EdenDTPlatformExpert::probe(IOService *provider, SInt32 *score)
{
	RAVYN_LATE_PUTC(0x37);	/* '7': expert probe entered */
	if (!super::probe(provider, score)) {
		return NULL;
	}
	/* Personality already carries 20000:32; restate it so the match
	 * order does not depend on the personality parse. */
	*score = 20000;
	RAVYN_LATE_PUTC(0x38);	/* '8': DT name matched */
	IOLog("EdenDTPlatformExpert: probing %s\n",
	    provider ? provider->getName() : "(null)");
	return this;
}

/* Lane F16: publish IOPlatformUUID. Apple's publish lives in
 * IOPlatformExpert::registerNVRAMController, which never runs here (no
 * DT NVRAM controller in the plain kernel), so gethostuuid() waits
 * forever and CFPreferences ByHost domains hang. Sources in order:
 * /options "platform-uuid" (Apple firmware DT), /chosen
 * unique-chip-id+chip-id (Apple embedded derivation), else SHA1 of
 * the DT root "model" (QEMU virt fallback, stable per machine type;
 * real machines hit one of the first two). */
static void
ravynPublishPlatformUUID(EdenDTPlatformExpert *expert, IOService *provider)
{
	OSString *string = NULL;
	uuid_string_t uuidStr;
	IORegistryEntry *entry;

	entry = IORegistryEntry::fromPath("/options", gIODTPlane);
	if (entry) {
		OSData *data = OSDynamicCast(OSData, entry->getProperty("platform-uuid"));
		if (data && data->getLength() == sizeof(uuid_t)) {
			uuid_unparse((uint8_t *)data->getBytesNoCopy(), uuidStr);
			string = OSString::withCString(uuidStr);
		}
		entry->release();
	}
	if (!string) {
		entry = IORegistryEntry::fromPath("/chosen", gIODTPlane);
		if (entry) {
			OSData *d1 = OSDynamicCast(OSData, entry->getProperty("unique-chip-id"));
			OSData *d2 = OSDynamicCast(OSData, entry->getProperty("chip-id"));
			if (d1 && d1->getLength() == 8 && d2 && d2->getLength() == 4) {
				SHA1_CTX ctx;
				uint8_t digest[SHA_DIGEST_LENGTH];
				const uuid_t space = { 0xA6, 0xDD, 0x4C, 0xCB, 0xB5, 0xE8, 0x4A, 0xF5, 0xAC, 0xDD, 0xB6, 0xDC, 0x6A, 0x05, 0x42, 0xB8 };
				SHA1Init(&ctx);
				SHA1Update(&ctx, space, sizeof(space));
				SHA1Update(&ctx, d1->getBytesNoCopy(), d1->getLength());
				SHA1Update(&ctx, d2->getBytesNoCopy(), d2->getLength());
				SHA1Final(digest, &ctx);
				digest[6] = (digest[6] & 0x0F) | 0x50;
				digest[8] = (digest[8] & 0x3F) | 0x80;
				uuid_unparse(digest, uuidStr);
				string = OSString::withCString(uuidStr);
			}
			entry->release();
		}
	}
	if (!string) {
		SHA1_CTX ctx;
		uint8_t digest[SHA_DIGEST_LENGTH];
		const uuid_t space = { 0x2A, 0x06, 0x19, 0x90, 0xD3, 0x8D, 0x44, 0x40, 0xA1, 0x39, 0xC4, 0x97, 0x70, 0x37, 0x65, 0xAC };
		const char *model = "ravyn-dt";
		OSString *m = NULL;
		entry = IORegistryEntry::fromPath("/", gIODTPlane);
		if (entry) {
			m = OSDynamicCast(OSString, entry->getProperty("model"));
			if (m && m->getCStringNoCopy()) model = m->getCStringNoCopy();
		}
		SHA1Init(&ctx);
		SHA1Update(&ctx, space, sizeof(space));
		SHA1Update(&ctx, (const uint8_t *)model, strlen(model) + 1);
		SHA1Final(digest, &ctx);
		digest[6] = (digest[6] & 0x0F) | 0x50;
		digest[8] = (digest[8] & 0x3F) | 0x80;
		uuid_unparse(digest, uuidStr);
		string = OSString::withCString(uuidStr);
		if (entry) entry->release();
	}
	if (string) {
		if (provider) provider->setProperty(kIOPlatformUUIDKey, string);
		expert->setProperty(kIOPlatformUUIDKey, string);
		IOService::publishResource(kIOPlatformUUIDKey, string);
		IOLog("EdenDTPlatformExpert: IOPlatformUUID %s\n", uuidStr);
		string->release();
	}
}

bool
EdenDTPlatformExpert::start(IOService *provider)
{
	bool ok;

	IOLog("EdenDTPlatformExpert: start\n");
	RAVYN_LATE_PUTC(0x39);	/* '9': super start entered */
	ok = super::start(provider);
	RAVYN_LATE_PUTC(0x6e);	/* 'n': super start returned */
	IOLog("EdenDTPlatformExpert: start returned %d\n", ok);
	if (ok) {
		/* Mirror ACPIPlatformExpert::start (IOACPIFamily): the
		 * platform expert must registerService() itself to reach
		 * the matched state, or serviceMatching("IOPlatformExpert")
		 * never finds it (IOSecureBSDRoot waits the full 30s). */
		registerService();
		ravynPublishPlatformUUID(this, provider);	/* lane F16 */
		startSMPs();	/* lane A2g: PSCI-start secondary CPUs */
	}
	return ok;
}

void
EdenDTPlatformExpert::processTopLevel(IORegistryEntry *rootEntry)
{
	unsigned int cpus = 0;
	IORegistryEntry *cpusNode;
	OSIterator *iter;

	/* Apple's platform expert registers every CPU before
	 * vm_commpage_init() reads the count: commpage_cpus() blocks in
	 * ml_get_max_cpus() until ml_init_max_cpus() (normally called by
	 * IOCPUInterruptController init; no such personality exists in
	 * the plain kernel). Count the same cpu entries the superclass
	 * is about to publish and supply the count before publishing. */
	cpusNode = rootEntry->childFromPath("cpus", gIODTPlane);
	if (cpusNode) {
		iter = IODTFindMatchingEntries(cpusNode, kIODTExclusive, NULL);
		if (iter) {
			while (iter->getNextObject()) {
				cpus++;
			}
			iter->release();
		}
		cpusNode->release();
	}
	if (cpus == 0) {
		cpus = 1;
	}
	RAVYN_LATE_PUTC(0x75);	/* 'u': before ml_init_max_cpus */
	ml_init_max_cpus(cpus);
	RAVYN_LATE_PUTC(0x76);	/* 'v': after ml_init_max_cpus */
	IOLog("EdenDTPlatformExpert: ml_init_max_cpus(%u)\n", cpus);

	super::processTopLevel(rootEntry);
}

const char *
EdenDTPlatformExpert::deleteList(void)
{
	return "";
}

const char *
EdenDTPlatformExpert::excludeList(void)
{
	return "";
}

/* Lane A2h (Docs/arm64/A2h.md): hw.machine must be the arch token so
 * uname()/HW_MACHINE stop failing EINVAL, and hw.model must be the
 * board identity from the DT root "model" property the loader
 * publishes from the firmware FDT. Inherited IODTPlatformExpert
 * reads "model" for the machine name and "compatible" for the model
 * (correct only for Apple DTs whose compatible list starts with the
 * board id); on this DT that made hw.machine EINVAL. Host reference:
 * hw.machine=arm64, hw.model=Mac16,13 (= DT model). x86_64 mirror:
 * ACPIPlatformExpert::getMachineName returns "x86", getModelName
 * returns the CPU brand string (ACPIPlatformExpert.cpp:1313-1328),
 * so uname -a has the same shape on both arches. */
bool
EdenDTPlatformExpert::getMachineName(char *name, int maxLength)
{
	if (name == NULL || maxLength <= 0) {
		return false;
	}
	strlcpy(name, "arm64", (size_t)maxLength);
	return true;
}

bool
EdenDTPlatformExpert::getModelName(char *name, int maxLength)
{
	OSData *prop = NULL;

	if (name == NULL || maxLength <= 0) {
		return false;
	}
	if (getProvider() != NULL) {
		prop = (OSData *)getProvider()->getProperty(gIODTModelKey);
	}
	if (prop != NULL) {
		strlcpy(name, (const char *)prop->getBytesNoCopy(),
		    (size_t)maxLength);
		return name[0] != '\0';
	}
	return super::getModelName(name, maxLength);
}

/* Lane A17 (Docs/arm64/A17.md): the loader reads UTC from the firmware's
 * runtime time service (UEFI GetTime, UEFI 2.x §8.3) and publishes it as
 * the DT root "ravyn-boot-time" property (u64 seconds); no RTC device
 * address is assumed. A boot_args-side handoff cannot carry it: arm_init()
 * copies only sizeof(boot_args) into const_boot_args
 * (osfmk/arm/arm_init.c:278-279), so bytes after the original are gone by
 * the time IOKit runs. getGMTTimeOfDay returns that epoch advanced by the
 * generic timer (CNTPCT at the DT timebase-frequency), which is what
 * clock_initialize_calendar (osfmk/kern/clock.c:1044) anchors the kernel
 * calendar to via PEGetUTCTimeOfDay -> IOPlatformExpert::getUTCTimeOfDay
 * (IOPlatformExpert.cpp:470). The x86_64 ACPIRTC path
 * (ACPIPlatformExpert.cpp:1822) is untouched. */
static int64_t gRavynTimeAdjust;

static uint64_t
ravyn_loader_boot_time(IOService *provider)
{
	OSData *prop;
	uint64_t boot = 0;

	if (provider == NULL) {
		return 0;
	}
	prop = OSDynamicCast(OSData, provider->getProperty("ravyn-boot-time"));
	if (prop == NULL || prop->getLength() < sizeof(boot)) {
		return 0;	/* older loader: keep the inherited epoch-0 clock */
	}
	memcpy(&boot, prop->getBytesNoCopy(), sizeof(boot));
	return boot;
}

static uint64_t
ravyn_uptime_seconds(void)
{
	uint64_t hz = gPEClockFrequencyInfo.timebase_frequency_hz;

	if (hz == 0) {
		return 0;
	}
	return mach_absolute_time() / hz;
}

long
EdenDTPlatformExpert::getGMTTimeOfDay(void)
{
	uint64_t boot = ravyn_loader_boot_time(getProvider());

	if (boot == 0) {
		return super::getGMTTimeOfDay();
	}
	return (long)((int64_t)boot + (int64_t)ravyn_uptime_seconds() +
	    gRavynTimeAdjust);
}

void
EdenDTPlatformExpert::setGMTTimeOfDay(long secs)
{
	uint64_t boot = ravyn_loader_boot_time(getProvider());

	if (boot == 0) {
		super::setGMTTimeOfDay(secs);
		return;
	}
	/* No writable RTC is assumed: keep the delta so settimeofday's
	 * PESetUTCTimeOfDay (clock.c:818) stays coherent with later reads. */
	gRavynTimeAdjust = (int64_t)secs -
	    (int64_t)(boot + ravyn_uptime_seconds());
}

/* Power control: QEMU virt firmware exposes system reset / power off
 * through PSCI (the same /psci conduit startSMPs uses for CPU_ON). The
 * inherited haltRestart path only calls PE_halt_restart, which on arm64
 * is never set, so Restart spun in halt_all_cpus until the 30s
 * "Halt/Restart Timed Out" panic and Shut Down left the VM halted. */
int
EdenDTPlatformExpert::haltRestart(unsigned int type)
{
	if (type == kPEPanicSync) {
		return 0;
	}
	if (type == kPERestartCPU) {
		IOLog("EdenDTPlatformExpert: PSCI SYSTEM_RESET\n");
		(void)pe_psci_system_reset();
	} else if (type == kPEHaltCPU || type == kPEUPSDelayHaltCPU) {
		IOLog("EdenDTPlatformExpert: PSCI SYSTEM_OFF\n");
		(void)pe_psci_system_off();
	}
	return super::haltRestart(type);
}

/* processor_start has no header declaration in kern/ (IOCPU.cpp
 * reaches it the same way); declare it here (lane A2g). */
extern "C" kern_return_t processor_start(processor_t processor);

#undef super
#define super IOCPU

OSDefineMetaClassAndStructors(RavynDTIOCPU, IOCPU)

bool
RavynDTIOCPU::setupCPU(UInt32 logId, uint32_t physId, bool boot)
{
	_logId = logId;
	_physId = physId;
	_boot = boot;
	return true;
}

bool
RavynDTIOCPU::start(IOService *provider)
{
	if (provider == NULL || !super::start(provider)) {
		return false;
	}
	setCPUNumber(_logId);	/* IOCPU::start resets it to 0 */
	setCPUState(_boot ? kIOCPUStateRunning : kIOCPUStateUninitalized);
	if (_boot) {
		/* Boot cpu_data is pre-registered by arm_init, which
		 * leaves cpu_id/cpu_phys_id unset; point them at this
		 * object so PE_cpu_signal from cpu0 stays valid. */
		ml_set_boot_cpu_id((cpu_id_t)(uintptr_t)this);
	}
	IOLog("RavynDTIOCPU: cpu %u phys 0x%x boot=%d\n",
	    (unsigned)_logId, (unsigned)_physId, (int)_boot);
	return true;
}

void
RavynDTIOCPU::initCPU(bool __unused boot)
{
	setCPUState(kIOCPUStateRunning);
}

void
RavynDTIOCPU::quiesceCPU(void)
{
	/* Not required for SMP bring-up. */
}

kern_return_t
RavynDTIOCPU::startCPU(vm_offset_t __unused start_paddr,
    vm_offset_t __unused arg_paddr)
{
	/* PSCI-standing entry is the low reset vector in the loaded
	 * kernel image (phys, MMU off): start.s reset_vector finds
	 * this CPU's cpu_data via ResetHandlerData and calls the
	 * handler cpu_start() installed (start_cpu). cpu_start()
	 * passes NULL start_paddr, so derive the entry here.
	 * pe_psci_cpu_on masks the affinity Aff3..Aff0 on
	 * INVALID_PARAMETERS retries (QEMU/HVF machine MPIDRs). */
	vm_offset_t entry = ml_static_vtop((vm_offset_t)&LowResetVectorBase);
	int32_t     rc = pe_psci_cpu_on(_physId, entry, 0);

	IOLog("RavynDTIOCPU: cpu %u PSCI CPU_ON aff=0x%x entry=0x%lx rc=%d\n",
	    (unsigned)_logId, (unsigned)_physId, (unsigned long)entry, (int)rc);
	return rc == 0 ? KERN_SUCCESS : KERN_FAILURE;
}

void
RavynDTIOCPU::haltCPU(void)
{
	/* No PSCI CPU_OFF wiring yet (lane A2g scope: bring-up only;
	 * CPUs are never hot-removed in the boot-to-login path). */
}

void
RavynDTIOCPU::signalCPU(IOCPU *target)
{
	/* cpu_signal path on virt (HAS_IPI undefined): SGI0 to the
	 * target's DT affinity via ml_cpu_signal -> pe_gicv3_send_sgi.
	 * Deferred signals arrive here too (base signalCPUDeferred
	 * forwards to signalCPU) and are delivered immediately. */
	uint32_t phys;

	if (!gGicPresent || target == NULL) {
		return;
	}
	phys = ml_get_cpu_phys_id(target->getCPUNumber());
	if (phys != (uint32_t)-1) {
		ml_cpu_signal(phys);
	}
}

const OSSymbol *
RavynDTIOCPU::getCPUName(void)
{
	switch (_logId) {
	case 0: return OSSymbol::withCStringNoCopy("cpu0");
	case 1: return OSSymbol::withCStringNoCopy("cpu1");
	case 2: return OSSymbol::withCStringNoCopy("cpu2");
	case 3: return OSSymbol::withCStringNoCopy("cpu3");
	case 4: return OSSymbol::withCStringNoCopy("cpu4");
	case 5: return OSSymbol::withCStringNoCopy("cpu5");
	case 6: return OSSymbol::withCStringNoCopy("cpu6");
	case 7: return OSSymbol::withCStringNoCopy("cpu7");
	default: return OSSymbol::withCStringNoCopy("cpu");
	}
}

kern_return_t
RavynDTIOCPU::registerWithMach(void)
{
	ml_processor_info_t info;
	ipi_handler_t       ipi = NULL;
	perfmon_interrupt_handler_func pmi = NULL;
	kern_return_t       kr;

	memset(&info, 0, sizeof(info));
	info.cpu_id = (cpu_id_t)(uintptr_t)this;
	info.phys_id = _physId;
	info.log_id = _logId;
	info.cluster_id = 0;
	info.cluster_type = CLUSTER_TYPE_SMP;

	kr = ml_processor_register(&info, &machProcessor, &ipi, &pmi);
	ipi_handler = ipi;
	IOLog("RavynDTIOCPU: cpu %u ml_processor_register rc=%d proc=%p\n",
	    (unsigned)_logId, (int)kr, (void *)machProcessor);
	return kr;
}

#undef super
#define super IODTPlatformExpert

/* Lane A2g round 2 (BULKTEST cycle224): processor_start returns as
 * soon as PSCI CPU_ON returns, so boot and secondary kprintf/IOLog
 * lines otherwise interleave byte-wise and the secondary copies of
 * arm_cpu_init's online line are unreadable (the boot CPU never
 * prints one at all: it enters via arm_init, not arm_init_cpu).
 * Bring secondaries up one at a time instead: start, then poll the
 * per-CPU online flag set at the end of arm_init_cpu, then an SGI
 * echo (send SGI0, poll the target's receive counter in
 * pe_gicv3_irq_handler). Evidence lines are printed here, by the
 * boot CPU only, after each wait -- intact by construction, and
 * stronger than a print: flag + delivered IPI read back. */
static void
ravyn_smp_yield(void)
{
#if defined(__arm64__)
	__asm__ volatile ("yield" ::: "memory");
#elif defined(__x86_64__)
	__asm__ volatile ("pause" ::: "memory");
#else
	__asm__ volatile ("" ::: "memory");
#endif
}

static uint64_t
ravyn_smp_deadline(uint64_t timeout_ns)
{
	/* mach_timebase_info() is user-only (#ifndef KERNEL); the
	 * kernel timebase rate is gPEClockFrequencyInfo (same source
	 * osfmk/arm64/machine_routines.c uses). Fallback: ticks==ns. */
	uint64_t hz = gPEClockFrequencyInfo.timebase_frequency_hz;

	if (hz == 0) {
		hz = 1000000000ULL;
	}
	return mach_absolute_time() + (timeout_ns * hz) / 1000000000ULL;
}

static boolean_t
ravyn_smp_wait_online(unsigned int logId, uint64_t timeout_ns)
{
	uint64_t deadline = ravyn_smp_deadline(timeout_ns);

	while (!ml_cpu_is_online(logId)) {
		if (mach_absolute_time() >= deadline) {
			return FALSE;
		}
		ravyn_smp_yield();
	}
	return TRUE;
}

/* Round 4 (cycle282: tim>0/all=0 — SGI dies in routing; A2e probe
 * serials show frame1 TYPER affinity 0x01000001 while the winning
 * probe SGI was plain-Aff0 0x2): sweep encodings per target —
 * var0 production ml_cpu_signal (TYPER-derived), var1 plain Aff0,
 * var2 full DT phys affinity — 500 ms each; report winner in
 * *variant (9 = none). sgi=1 iff any variant acked. */
static int
ravyn_smp_probe_sgi(unsigned int logId, uint32_t phys, int boot,
    unsigned int *timDelta, uint64_t *allDelta, unsigned int *bootDelta,
    int *variant)
{
	uint32_t before, beforeTim, beforeBoot;
	uint64_t beforeAll;
	int      ack = 0, v;

	*timDelta = 0;
	*allDelta = 0;
	*bootDelta = 0;
	*variant = 9;
	if (!gGicPresent || phys == (uint32_t)-1) {
		return 0;
	}
	before = pe_gicv3_sgi_count(logId);
	beforeTim = pe_gicv3_timer_count(logId);
	beforeAll = pe_gicv3_sgi_count_total();
	beforeBoot = (boot >= 0) ?
	    pe_gicv3_sgi_count((unsigned int)boot) : 0;
	for (v = 0; v < 3 && !ack; v++) {
		uint64_t slice = ravyn_smp_deadline(500ULL * NSEC_PER_MSEC);

		if (v == 0) {
			ml_cpu_signal(phys);
		} else if (v == 1) {
			pe_gicv3_send_sgi_raw(1ULL << (phys & 0xf));
		} else {
			pe_gicv3_send_sgi_raw(
			    (1ULL << (phys & 0xf)) |
			    ((uint64_t)((phys >> 8) & 0xff) << 16) |
			    ((uint64_t)((phys >> 16) & 0xff) << 32) |
			    ((uint64_t)((phys >> 24) & 0xff) << 48));
		}
		while (mach_absolute_time() < slice) {
			if (pe_gicv3_sgi_count(logId) != before) {
				ack = 1;
				*variant = v;
				break;
			}
			ravyn_smp_yield();
		}
	}
	*timDelta = pe_gicv3_timer_count(logId) - beforeTim;
	*allDelta = pe_gicv3_sgi_count_total() - beforeAll;
	if (boot >= 0) {
		*bootDelta = pe_gicv3_sgi_count((unsigned int)boot) -
		    beforeBoot;
	}
	return ack;
}

static void
ravyn_smp_boot_evidence(int boot)
{
	uint32_t     phys;
	int          sgi = 0, var = 9;
	unsigned int tim = 0, bootDelta = 0;
	uint64_t     allDelta = 0;

	if (boot < 0) {
		return;
	}
	phys = ml_get_cpu_phys_id((unsigned int)boot);
	if (gGicPresent && phys != (uint32_t)-1) {
		sgi = ravyn_smp_probe_sgi((unsigned int)boot, phys, boot,
		    &tim, &allDelta, &bootDelta, &var);
	}
	IOLog("EdenDTPlatformExpert: cpu %d online=1 sgi=%d var=%d tim=%u all=%llu boot=%u\n",
	    boot, sgi, var, tim, (unsigned long long)allDelta, bootDelta);
}

void
EdenDTPlatformExpert::startSMPs(void)
{
	unsigned int       count = ml_get_cpu_count();
	int                boot = ml_get_boot_cpu_number();
	IOService          *provider = getProvider();
	IOService          *attachTo = provider;
	IORegistryEntry    *cpusNode = NULL;
	RavynDTIOCPU       *objs[16];
	unsigned int       i, nobj = 0;
	boolean_t          istate;

	IOLog("EdenDTPlatformExpert: SMP cpus=%u boot=%d psci=%d hw.ncpu=%u\n",
	    count, boot, (int)pe_psci_present(),
	    (unsigned)ml_get_max_cpus());
	if (count <= 1 || !pe_psci_present()) {
		ravyn_smp_boot_evidence(boot);
		return;	/* -smp 1 / no PSCI: no secondaries to start */
	}
	if (gGicPresent) {
		/* Round-4 SGI-encoding evidence: TYPER affinity per frame
		 * (probe serials: frame1 = 0x01000001; winner SGI was 0x2).
		 * Secondaries not started yet: these prints cannot race. */
		for (i = 0; i < count; i++) {
			IOLog("EdenDTPlatformExpert: gicr typer frame %u aff 0x%x\n",
			    i, pe_gicv3_frame_affinity(i));
		}
	}
	/* Attach the per-CPU services under the /cpus nub when it
	 * published as a service, else under the platform device. */
	if (provider != NULL) {
		cpusNode = provider->childFromPath("cpus", gIODTPlane);
	}
	if (cpusNode != NULL) {
		IOService *cpusSvc = OSDynamicCast(IOService, cpusNode);
		if (cpusSvc != NULL) {
			attachTo = cpusSvc;
		}
	}
	if (attachTo == NULL) {
		IOLog("EdenDTPlatformExpert: SMP no attach provider; skipping\n");
		if (cpusNode != NULL) cpusNode->release();
		return;
	}
	if (count > 16) {
		count = 16;	/* array bound; kernel MAX_CPUS is smaller */
	}
	for (i = 0; i < count; i++) {
		uint32_t        phys = ml_get_cpu_phys_id(i);
		RavynDTIOCPU    *obj;

		if (phys == (uint32_t)-1) {
			continue;
		}
		obj = new RavynDTIOCPU;
		if (obj == NULL || !obj->init()) {
			IOLog("EdenDTPlatformExpert: cpu %u IOCPU alloc/init failed\n", i);
			if (obj != NULL) obj->release();
			continue;
		}
		obj->setupCPU(i, phys, (int)i == boot);
		obj->attach(attachTo);
		if (!obj->start(attachTo)) {
			IOLog("EdenDTPlatformExpert: cpu %u IOCPU start failed\n", i);
			obj->release();
			continue;
		}
		obj->registerService();
		objs[nobj++] = obj;
	}
	/* Register secondaries with Mach. ACPICPU's x86 note applies:
	 * processor_init() inside ml_processor_register publishes the
	 * processor slot last, so keep interrupts off across the loop
	 * (no allocation of pageable memory happens here). */
	istate = ml_set_interrupts_enabled(FALSE);
	for (i = 0; i < nobj; i++) {
		if (static_cast<int>(objs[i]->getCPUNumber()) == boot) {
			continue;	/* boot CPU pre-registered by arm_init */
		}
		(void)objs[i]->registerWithMach();
	}
	ml_set_interrupts_enabled(istate);
	/* Start each secondary in turn: processor_start -> cpu_start
	 * -> PE_cpu_start -> RavynDTIOCPU::startCPU (PSCI CPU_ON).
	 * The secondary runs arm_init_cpu -> slave_main on its own;
	 * wait for its online flag (and SGI echo) before starting the
	 * next, so at most one CPU prints at a time and each evidence
	 * line below is read back, not raced. Bounded waits: a CPU
	 * that never comes online logs online=0 and boot continues. */
	for (i = 0; i < nobj; i++) {
		kern_return_t kr;
		unsigned int  logId;
		boolean_t     online;
		int           sgi = 0, var = 9;
		unsigned int  tim = 0, bootDelta = 0;
		uint64_t      allDelta = 0;

		if (static_cast<int>(objs[i]->getCPUNumber()) == boot) {
			continue;
		}
		logId = (unsigned)objs[i]->getCPUNumber();
		kr = processor_start(objs[i]->getMachProcessor());
		IOLog("EdenDTPlatformExpert: cpu %u processor_start rc=%d\n",
		    logId, (int)kr);
		online = (kr == KERN_SUCCESS) &&
		    ravyn_smp_wait_online(logId, 5ULL * NSEC_PER_SEC);
		if (online) {
			sgi = ravyn_smp_probe_sgi(logId,
			    ml_get_cpu_phys_id(logId), boot,
			    &tim, &allDelta, &bootDelta, &var);
		}
		IOLog("EdenDTPlatformExpert: cpu %u online=%d sgi=%d var=%d tim=%u all=%llu boot=%u\n",
		    logId, (int)online, sgi, var, tim,
		    (unsigned long long)allDelta, bootDelta);
	}
	ravyn_smp_boot_evidence(boot);
	if (cpusNode != NULL) {
		cpusNode->release();
	}
}

/* Same OSUnserialize format as gIOKernelConfigTables
 * (KernelConfigTables.cpp), registered at runtime because the
 * catalogue has no other in-kernel personality source. */
static const char *kRavynDTPlatformPersonality =
    "("
    "   {"
    "     'IOClass'         = EdenDTPlatformExpert;"
    "     'IOProviderClass' = IOPlatformExpertDevice;"
    "     'IONameMatch'     = qemu-virt;"
    "     'IOProbeScore'    = 20000:32;"
    "   }"
    ")";

void
ravyn_register_dt_platform_expert_personality(void)
{
	OSArray *array;
	OSString *errorString = NULL;
	OSObject *obj;

	if (!gIOCatalogue) {
		return;
	}
	obj = OSUnserialize(kRavynDTPlatformPersonality, &errorString);
	array = OSDynamicCast(OSArray, obj);
	if (array) {
		if (gIOCatalogue->addDrivers(array, false)) {
			IOLog("EdenDTPlatformExpert: personality registered\n");
		} else {
			IOLog("EdenDTPlatformExpert: addDrivers failed\n");
		}
	} else {
		IOLog("EdenDTPlatformExpert: personality parse failed: %s\n",
		    errorString ? errorString->getCStringNoCopy() : "(null)");
	}
	OSSafeReleaseNULL(errorString);
	OSSafeReleaseNULL(obj);
}
