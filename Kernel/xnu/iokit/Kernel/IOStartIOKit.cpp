/*
 * Copyright (c) 1998-2010 Apple Inc. All rights reserved.
 *
 * @APPLE_OSREFERENCE_LICENSE_HEADER_START@
 *
 * This file contains Original Code and/or Modifications of Original Code
 * as defined in and that are subject to the Apple Public Source License
 * Version 2.0 (the 'License'). You may not use this file except in
 * compliance with the License. The rights granted to you under the License
 * may not be used to create, or enable the creation or redistribution of,
 * unlawful or unlicensed copies of an Apple operating system, or to
 * circumvent, violate, or enable the circumvention or violation of, any
 * terms of an Apple operating system software license agreement.
 *
 * Please obtain a copy of the License at
 * http://www.opensource.apple.com/apsl/ and read it before using this file.
 *
 * The Original Code and all software distributed under the License are
 * distributed on an 'AS IS' basis, WITHOUT WARRANTY OF ANY KIND, EITHER
 * EXPRESS OR IMPLIED, AND APPLE HEREBY DISCLAIMS ALL SUCH WARRANTIES,
 * INCLUDING WITHOUT LIMITATION, ANY WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE, QUIET ENJOYMENT OR NON-INFRINGEMENT.
 * Please see the License for the specific language governing rights and
 * limitations under the License.
 *
 * @APPLE_OSREFERENCE_LICENSE_HEADER_END@
 */

#include <libkern/c++/OSUnserialize.h>
#include <libkern/c++/OSKext.h>
#include <libkern/version.h>
#include <IOKit/IORegistryEntry.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOCatalogue.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOKitKeys.h>
#include <IOKit/IOKitDebug.h>
#include <IOKit/pwr_mgt/RootDomain.h>
#include <IOKit/pwr_mgt/IOPMinformeeList.h>
#include <IOKit/IOStatisticsPrivate.h>
#include <IOKit/IOKitKeysPrivate.h>
#include <IOKit/IOInterruptAccountingPrivate.h>
#include <IOKit/assert.h>
#include <sys/conf.h>
#if defined(__arm64__)
#include <pexpert/arm64/ravyn_early_trace.h>	/* lane A1d StartIOKit markers (no-op off arm64/BCM2837) */
#else
#define RAVYN_EARLY_TRACE(s) ((void)0)
#define RAVYN_LATE_PUTC(c) ((void)0)
#endif
#include "RavynDTPlatformExpert.h"	/* lane A1d: personality registration hook (no-op off arm64) */

#include "IOKitKernelInternal.h"

const OSSymbol * gIOProgressBackbufferKey;
OSSet *          gIORemoveOnReadProperties;

extern "C" {
void StartIOKit( void * p1, void * p2, void * p3, void * p4 );
void IORegistrySetOSBuildVersion(char * build_version);
void IORecordProgressBackbuffer(void * buffer, size_t size, uint32_t theme);

extern void OSlibkernInit(void);

void iokit_post_constructor_init(void);

#include <kern/clock.h>
#include <sys/time.h>

/*
 * ravynOS: under emulation the ACPI platform expert can publish IORTC after
 * the 30 s wait below, and the calendar then stayed at 1970.  If the RTC was
 * not there in time, set the calendar again once it is published.
 */
static bool
IOKitLateRTCHandler(void * target __unused, void * refCon __unused,
    IOService * newService __unused, IONotifier * notifier)
{
	clock_initialize_calendar();
	notifier->remove();
	return true;
}

void
IOKitInitializeTime( void )
{
	mach_timespec_t         t;
	IOService *             rtc = NULL;

	t.tv_sec = 30;
	t.tv_nsec = 0;

// RTC is not present on this target
#if !defined(BCM2837) && !defined(QEMU_VIRT)
	rtc = IOService::waitForService(
		IOService::resourceMatching("IORTC"), &t );
#endif
#if defined(__i386__) || defined(__x86_64__)
	IOService::waitForService(
		IOService::resourceMatching("IONVRAM"), &t );
#endif

	clock_initialize_calendar();

#if !defined(BCM2837) && !defined(QEMU_VIRT)
	if (rtc == NULL) {
		IOService::addMatchingNotification(gIOPublishNotification,
		    IOService::resourceMatching("IORTC"),
		    &IOKitLateRTCHandler, NULL, NULL, 0);
	}
#endif
}

void
iokit_post_constructor_init(void)
{
	IORegistryEntry *           root;
	OSObject *                  obj;

	IOCPUInitialize();
	root = IORegistryEntry::initialize();
	assert( root );
	IOService::initialize();
	IOCatalogue::initialize();
	IOStatistics::initialize();
	OSKext::initialize();
	IOUserClient::initialize();
	IOMemoryDescriptor::initialize();
	IORootParent::initialize();

	// Initializes IOPMinformeeList class-wide shared lock
	IOPMinformeeList::getSharedRecursiveLock();

	obj = OSString::withCString( version );
	assert( obj );
	if (obj) {
		root->setProperty( kIOKitBuildVersionKey, obj );
		obj->release();
	}
	obj = IOKitDiagnostics::diagnostics();
	if (obj) {
		root->setProperty( kIOKitDiagnosticsKey, obj );
		obj->release();
	}
}

/*****
 * Pointer into bootstrap KLD segment for functions never used past startup.
 */
void (*record_startup_extensions_function)(void) = NULL;

void
StartIOKit( void * p1, void * p2, void * p3, void * p4 )
{
	IOPlatformExpertDevice *    rootNub;
	int                         debugFlags;

	RAVYN_LATE_PUTC(0x53);	/* 'S': StartIOKit entered */
	if (PE_parse_boot_argn( "io", &debugFlags, sizeof(debugFlags))) {
		gIOKitDebug = debugFlags;
	}
#if DEVELOPMENT || DEBUG
	else {
		gIOKitDebug |= kIOWaitQuietPanics;
	}
#endif /* DEVELOPMENT || DEBUG */

	if (PE_parse_boot_argn( "iotrace", &debugFlags, sizeof(debugFlags))) {
		gIOKitTrace = debugFlags;
	}

	// Compat for boot-args
	gIOKitTrace |= (gIOKitDebug & kIOTraceCompatBootArgs);

	if (PE_parse_boot_argn( "pmtimeout", &debugFlags, sizeof(debugFlags))) {
		gCanSleepTimeout = debugFlags;
	}

	if (PE_parse_boot_argn( "dk", &debugFlags, sizeof(debugFlags))) {
		gIODKDebug = debugFlags;
	}


	//
	// Have to start IOKit environment before we attempt to start
	// the C++ runtime environment.  At some stage we have to clean up
	// the initialisation path so that OS C++ can initialise independantly
	// of iokit basic service initialisation, or better we have IOLib stuff
	// initialise as basic OS services.
	//
	IOLibInit();
	RAVYN_LATE_PUTC(0x54);	/* 'T': after IOLibInit */
	OSlibkernInit();
	RAVYN_LATE_PUTC(0x55);	/* 'U': after OSlibkernInit */
	IOMachPortInitialize();
	RAVYN_LATE_PUTC(0x56);	/* 'V': after IOMachPortInitialize */
	devsw_init();
	RAVYN_LATE_PUTC(0x57);	/* 'W': after devsw_init */

	gIOProgressBackbufferKey  = OSSymbol::withCStringNoCopy(kIOProgressBackbufferKey);
	gIORemoveOnReadProperties = OSSet::withObjects((const OSObject **) &gIOProgressBackbufferKey, 1);
	RAVYN_LATE_PUTC(0x58);	/* 'X': after progress-backbuffer symbol/set */

	interruptAccountingInit();
	RAVYN_LATE_PUTC(0x59);	/* 'Y': after interruptAccountingInit */

	rootNub = new IOPlatformExpertDevice;
	RAVYN_LATE_PUTC(0x5a);	/* 'Z': after new IOPlatformExpertDevice */
	if (rootNub && rootNub->initWithArgs( p1, p2, p3, p4)) {
		RAVYN_LATE_PUTC(0x33);	/* '3': initWithArgs ok, before attach */
		rootNub->attach( NULL );
		RAVYN_LATE_PUTC(0x34);	/* '4': after attach */

		/* If the bootstrap segment set up a function to record startup
		 * extensions, call it now.
		 */
		if (record_startup_extensions_function) {
		  record_startup_extensions_function();
		}
		RAVYN_LATE_PUTC(0x35);	/* '5': after startup-extensions hook */

		/* ravyn hook (Kernel/AGENTS.md: logic in the separate ravyn
		 * file): register the DT platform expert personality before
		 * the root nub is matched, or only IOPanicPlatform matches.
		 * Catalogue is initialized by OSlibkernInit above. */
		RAVYN_REGISTER_DT_PLATFORM_PERSONALITY();
		RAVYN_LATE_PUTC(0x50);	/* 'P': personality registration returned */

		rootNub->registerService();
		RAVYN_LATE_PUTC(0x36);	/* '6': after registerService */

#if !NO_KEXTD
		/* Add a busy count to keep the registry busy until kextd has
		 * completely finished launching. This is decremented when kextd
		 * messages the kernel after the in-kernel linker has been
		 * removed and personalities have been sent.
		 */
		IOService::getServiceRoot()->adjustBusy(1);
#endif
	}
}

void
IORegistrySetOSBuildVersion(char * build_version)
{
	IORegistryEntry * root = IORegistryEntry::getRegistryRoot();

	if (root) {
		if (build_version) {
			root->setProperty(kOSBuildVersionKey, build_version);
		} else {
			root->removeProperty(kOSBuildVersionKey);
		}
	}

	return;
}

void
IORecordProgressBackbuffer(void * buffer, size_t size, uint32_t theme)
{
	IORegistryEntry * chosen;
	if ((chosen = IORegistryEntry::fromPath(kIODeviceTreePlane ":/chosen"))) {
		chosen->setProperty(kIOProgressBackbufferKey, buffer, size);
		chosen->setProperty(kIOProgressColorThemeKey, theme, 32);

		chosen->release();
	}
}
}; /* extern "C" */
