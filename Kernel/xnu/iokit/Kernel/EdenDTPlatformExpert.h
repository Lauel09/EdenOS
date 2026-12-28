/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * EdenDTPlatformExpert - ravynOS device-tree platform expert for the
 * QEMU virt machine (lane A1d, Docs/arm64/A1d.md).
 *
 * The plain arm64 kernel carries no concrete DT platform expert, so
 * the only in-kernel personality matching IOPlatformExpertDevice is
 * IOPanicPlatform (KernelConfigTables.cpp). This expert claims the
 * loader's root device tree (compatible "qemu-virt") instead, letting
 * IODTPlatformExpert::processTopLevel publish the DT children as nubs.
 *
 * Separate ravyn file per Kernel/AGENTS.md; compiled only for arm64
 * (iokit/conf/files.arm64).
 */
#ifndef _RAVYN_DT_PLATFORM_EXPERT_H
#define _RAVYN_DT_PLATFORM_EXPERT_H

#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOCPU.h>

/* Registers this class's personality with the catalogue. Called from
 * StartIOKit immediately before the root nub registers (catalogue is
 * initialized by then); a no-op on non-arm64 builds, which do not
 * compile EdenDTPlatformExpert.cpp. */
void ravyn_register_dt_platform_expert_personality(void);

#if defined(__arm64__)
#define RAVYN_REGISTER_DT_PLATFORM_PERSONALITY() \
	ravyn_register_dt_platform_expert_personality()
#else
#define RAVYN_REGISTER_DT_PLATFORM_PERSONALITY() ((void)0)
#endif

class EdenDTPlatformExpert : public IODTPlatformExpert
{
	OSDeclareDefaultStructors(EdenDTPlatformExpert);

public:
	virtual IOService *probe(IOService *provider,
	    SInt32 *score) APPLE_KEXT_OVERRIDE;
	virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
	virtual void processTopLevel(IORegistryEntry *rootEntry)
	    APPLE_KEXT_OVERRIDE;
	virtual const char *deleteList(void) APPLE_KEXT_OVERRIDE;
	virtual const char *excludeList(void) APPLE_KEXT_OVERRIDE;
	/* Lane A2h: hw.machine is the arch token ("arm64", mirroring
	 * ACPIPlatformExpert's "x86" and the host Mac); hw.model is the
	 * DT root "model" (loader publishes the firmware identity),
	 * falling back to the inherited compatible-based name. The
	 * inherited IODTPlatformExpert versions have the roles swapped
	 * for Apple DTs, which is exactly why uname failed EINVAL. */
	virtual bool getMachineName(char *name, int maxLength)
	    APPLE_KEXT_OVERRIDE;
	virtual bool getModelName(char *name, int maxLength)
	    APPLE_KEXT_OVERRIDE;
	/* Lane A17: UTC wall clock from the loader handoff (UEFI GetTime at
	 * boot) advanced by the generic timer, so PEGetUTCTimeOfDay stops
	 * returning 1970. x86_64 keeps its ACPIRTC-backed path. */
	virtual long getGMTTimeOfDay(void) APPLE_KEXT_OVERRIDE;
	virtual void setGMTTimeOfDay(long secs) APPLE_KEXT_OVERRIDE;
	/* Power control through the DT /psci conduit: kPERestartCPU
	 * issues PSCI SYSTEM_RESET so the machine really reboots, and
	 * kPEHaltCPU / kPEUPSDelayHaltCPU issue PSCI SYSTEM_OFF. */
	virtual int haltRestart(unsigned int type) APPLE_KEXT_OVERRIDE;

private:
	/* Lane A2g SMP bring-up: create one RavynDTIOCPU per DT cpu,
	 * register secondary processors with Mach, and start them via
	 * PSCI (see RavynDTIOCPU::startCPU). No-op for -smp 1 / no PSCI. */
	void startSMPs(void);
};

/* Lane A2g: per-CPU IOCPU for DT-described arm64 CPUs (the arm64
 * counterpart of ACPICPU). startCPU issues PSCI CPU_ON to the low
 * reset vector (start.s reset_vector path); signalCPU sends SGI0
 * via ml_cpu_signal when a GICv3 is present, which is how
 * cpu_signal_internal reaches other cores on virt (HAS_IPI is
 * undefined there, so the PE_cpu_signal path is the live one). */
class RavynDTIOCPU : public IOCPU
{
	OSDeclareDefaultStructors(RavynDTIOCPU);

private:
	UInt32   _logId;
	uint32_t _physId;
	bool     _boot;

public:
	bool setupCPU(UInt32 logId, uint32_t physId, bool boot);

	virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
	virtual void initCPU(bool boot) APPLE_KEXT_OVERRIDE;
	virtual void quiesceCPU(void) APPLE_KEXT_OVERRIDE;
	virtual kern_return_t startCPU(vm_offset_t start_paddr,
	    vm_offset_t arg_paddr) APPLE_KEXT_OVERRIDE;
	virtual void haltCPU(void) APPLE_KEXT_OVERRIDE;
	virtual void signalCPU(IOCPU *target) APPLE_KEXT_OVERRIDE;
	virtual const OSSymbol *getCPUName(void) APPLE_KEXT_OVERRIDE;

	/* Secondary only: ml_processor_register() with this object's
	 * logical/physical ids (the boot CPU is pre-registered by
	 * arm_init; ml_processor_register admits avail_cpus-1 calls). */
	kern_return_t registerWithMach(void);
};

#endif /* _RAVYN_DT_PLATFORM_EXPERT_H */
