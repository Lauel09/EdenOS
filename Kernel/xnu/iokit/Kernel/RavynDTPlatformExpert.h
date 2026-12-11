/*
 * RavynDTPlatformExpert - ravynOS device-tree platform expert for the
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

/* Registers this class's personality with the catalogue. Called from
 * StartIOKit immediately before the root nub registers (catalogue is
 * initialized by then); a no-op on non-arm64 builds, which do not
 * compile RavynDTPlatformExpert.cpp. */
void ravyn_register_dt_platform_expert_personality(void);

#if defined(__arm64__)
#define RAVYN_REGISTER_DT_PLATFORM_PERSONALITY() \
	ravyn_register_dt_platform_expert_personality()
#else
#define RAVYN_REGISTER_DT_PLATFORM_PERSONALITY() ((void)0)
#endif

class RavynDTPlatformExpert : public IODTPlatformExpert
{
	OSDeclareDefaultStructors(RavynDTPlatformExpert);

public:
	virtual IOService *probe(IOService *provider,
	    SInt32 *score) APPLE_KEXT_OVERRIDE;
	virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
	virtual void processTopLevel(IORegistryEntry *rootEntry)
	    APPLE_KEXT_OVERRIDE;
	virtual const char *deleteList(void) APPLE_KEXT_OVERRIDE;
	virtual const char *excludeList(void) APPLE_KEXT_OVERRIDE;
};

#endif /* _RAVYN_DT_PLATFORM_EXPERT_H */
