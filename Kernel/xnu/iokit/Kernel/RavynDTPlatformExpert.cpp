/*
 * RavynDTPlatformExpert - ravynOS device-tree platform expert for the
 * QEMU virt machine (lane A1d, Docs/arm64/A1d.md).
 *
 * See RavynDTPlatformExpert.h. Inherited start/configure run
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
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSUnserialize.h>
#include <pexpert/arm64/ravyn_early_trace.h>
#include "RavynDTPlatformExpert.h"

#define super IODTPlatformExpert

OSDefineMetaClassAndStructors(RavynDTPlatformExpert, IODTPlatformExpert)

IOService *
RavynDTPlatformExpert::probe(IOService *provider, SInt32 *score)
{
	RAVYN_LATE_PUTC(0x37);	/* '7': expert probe entered */
	if (!super::probe(provider, score)) {
		return NULL;
	}
	/* Personality already carries 20000:32; restate it so the match
	 * order does not depend on the personality parse. */
	*score = 20000;
	RAVYN_LATE_PUTC(0x38);	/* '8': DT name matched */
	IOLog("RavynDTPlatformExpert: probing %s\n",
	    provider ? provider->getName() : "(null)");
	return this;
}

bool
RavynDTPlatformExpert::start(IOService *provider)
{
	bool ok;

	IOLog("RavynDTPlatformExpert: start\n");
	RAVYN_LATE_PUTC(0x39);	/* '9': super start entered */
	ok = super::start(provider);
	RAVYN_LATE_PUTC(0x6e);	/* 'n': super start returned */
	IOLog("RavynDTPlatformExpert: start returned %d\n", ok);
	if (ok) {
		/* Mirror ACPIPlatformExpert::start (IOACPIFamily): the
		 * platform expert must registerService() itself to reach
		 * the matched state, or serviceMatching("IOPlatformExpert")
		 * never finds it (IOSecureBSDRoot waits the full 30s). */
		registerService();
	}
	return ok;
}

void
RavynDTPlatformExpert::processTopLevel(IORegistryEntry *rootEntry)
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
	IOLog("RavynDTPlatformExpert: ml_init_max_cpus(%u)\n", cpus);

	super::processTopLevel(rootEntry);
}

const char *
RavynDTPlatformExpert::deleteList(void)
{
	return "";
}

const char *
RavynDTPlatformExpert::excludeList(void)
{
	return "";
}

/* Same OSUnserialize format as gIOKernelConfigTables
 * (KernelConfigTables.cpp), registered at runtime because the
 * catalogue has no other in-kernel personality source. */
static const char *kRavynDTPlatformPersonality =
    "("
    "   {"
    "     'IOClass'         = RavynDTPlatformExpert;"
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
			IOLog("RavynDTPlatformExpert: personality registered\n");
		} else {
			IOLog("RavynDTPlatformExpert: addDrivers failed\n");
		}
	} else {
		IOLog("RavynDTPlatformExpert: personality parse failed: %s\n",
		    errorString ? errorString->getCStringNoCopy() : "(null)");
	}
	OSSafeReleaseNULL(errorString);
	OSSafeReleaseNULL(obj);
}
