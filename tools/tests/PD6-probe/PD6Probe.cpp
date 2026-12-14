// SPDX-License-Identifier: MPL-2.0
// PD6 boot probe: depends on PDFreeBSDKPI so the kernel starts the library at
// boot, claims the "arm-io" platform nub, and casts the platform expert with
// OSDynamicCast so the restored IOPlatformExpert::metaClass export is used.

#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/IOPlatformExpert.h>
#include <mach/kmod.h>

extern "C" kern_return_t
pd6_probe_start(kmod_info_t *ki, void *data)
{
	(void)ki;
	(void)data;
	IOLog("PD6-PROBE-LOADED\n");
	return KERN_SUCCESS;
}

class PD6Probe : public IOService
{
	OSDeclareDefaultStructors(PD6Probe)
public:
	bool start(IOService *provider) override;
};

OSDefineMetaClassAndStructors(PD6Probe, IOService)

bool
PD6Probe::start(IOService *provider)
{
	if (!IOService::start(provider)) {
		return false;
	}
	IOLog("PD6-PROBE-ATTACHED\n");
	IOService *plat = IOService::getPlatform();
	IOPlatformExpert *pe = OSDynamicCast(IOPlatformExpert, plat);
	IOLog("PD6-PROBE-PLATFORM %s\n", pe != NULL ? "yes" : "no");
	return true;
}
