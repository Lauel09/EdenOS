/*
 * Portions Copyright (c) 1999-2003 Apple Computer, Inc. All Rights
 * Reserved.
 *
 * This file contains Original Code and/or Modifications of Original Code
 * as defined in and that are subject to the Apple Public Source License
 * Version 2.0 (the 'License'). You may not use this file except in
 * compliance with the License. Please obtain a copy of the License at
 * http://www.opensource.apple.com/apsl/ and read it before using this
 * file.
 *
 * The Original Code and all software distributed under the License are
 * distributed on an 'AS IS' basis, WITHOUT WARRANTY OF ANY KIND, EITHER
 * EXPRESS OR IMPLIED, AND APPLE HEREBY DISCLAIMS ALL SUCH WARRANTIES,
 * INCLUDING WITHOUT LIMITATION, ANY WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE, QUIET ENJOYMENT OR NON-INFRINGEMENT.
 * Please see the License for the specific language governing rights and
 * limitations under the License.
 *
 * This file was modified by William Kent in 2017 to support the PureDarwin
 * project. This notice is included in support of clause 2.2(b) of the License.
 */

#include "ACPICPU.h"
#include "ACPIPlatformExpert.h"
#include <i386/machine_routines.h>
#include <i386/mp.h>            /* MAX_CPUS */

#undef super
#define super IOCPU

uint32_t ncpus = 0;

/* Ravyn glue: register every ACPI CPU with Mach, then start the APs once all
 * have registered.  ml_processor_register() sorts CPU topology on the first
 * start call (machine_routines.c), so registration must finish first.  The
 * MADT nubs are created by parseAPIC (util.cpp) before any startCommon(), and
 * carry the apic-id we need for the LAPIC IPI. */
struct d3_cpu_rec {
	cpu_id_t        cpu_id;
	uint32_t        lapic;
	processor_t     proc;
	bool            boot;
};
static struct d3_cpu_rec d3_cpus[MAX_CPUS];
static uint32_t d3_registered = 0;

OSDefineMetaClassAndStructors(ACPICPU, IOCPU);

IOService *ACPICPU::probe(IOService *provider, SInt32 *score) {
	return this;
}

bool ACPICPU::startCommon() {
	if (startCommonCompleted) return true;

        cpuIC = new ACPICPUInterruptController;
	if (cpuIC == 0) return false;
	/* Ravyn-side regression (spec: Docs/specs/apic-max-cpus.md R4): the hard
	 * coded 1 was the first call to ml_init_max_cpus(), so max_cpus stayed 1
	 * even though the MADT parser counted every enabled CPU in ncpus.  IOCPU
	 * passes this argument straight to ml_init_max_cpus() (spec X5/X7), and
	 * the first call wins (X2).  ncpus is computed by parseAPIC in util.cpp
	 * before any ACPICPU::startCommon(). */
	if (cpuIC->initCPUInterruptController(ncpus) != kIOReturnSuccess) return false;

	cpuIC->attach(this);
        cpuIC->registerCPUInterruptController();

	setCPUState(kIOCPUStateUninitalized);
	initCPU(true);
	registerService();

	{
		const OSSymbol *apSym = OSSymbol::withCStringNoCopy("apic-id");
		OSNumber *ap = OSDynamicCast(OSNumber, getProperty(apSym));
		apSym->release();
		uint32_t lapic = ap ? ap->unsigned32BitValue() : 0;
		uint32_t slot = index < MAX_CPUS ? index : 0;
		bool boot = (lapic == 0);
		d3_cpus[slot].lapic = lapic;
		d3_cpus[slot].boot = boot;
		d3_cpus[slot].cpu_id = (cpu_id_t)(uintptr_t)this;
		kern_return_t kr = ml_processor_register(d3_cpus[slot].cpu_id,
		    lapic, &d3_cpus[slot].proc, boot, FALSE);
		if (kr == KERN_SUCCESS) {
			machProcessor = d3_cpus[slot].proc;
			d3_registered++;
		}
		if (d3_registered == ncpus && ncpus > 1) {
			for (uint32_t i = 0; i < ncpus && i < MAX_CPUS; i++) {
				if (d3_cpus[i].boot) continue;
				ml_processor_register(d3_cpus[i].cpu_id,
				    d3_cpus[i].lapic, &d3_cpus[i].proc,
				    FALSE, TRUE);
			}
		}
	}

	startCommonCompleted = true;
	return true;
}

bool ACPICPU::start(IOService *provider) {
        IOLog("ACPICPU::start(%p)\n", provider);
        const OSSymbol * cpuNumSym = OSSymbol::withCStringNoCopy("cpu-number");
        OSNumber *cpuNum = OSDynamicCast(OSNumber, getProperty(cpuNumSym));
        cpuNumSym->release();
        if (cpuNum)
            index = cpuNum->unsigned32BitValue();

	if (!super::start(provider)) return false;
	return startCommon();
}

void ACPICPU::initCPU(bool boot) {
	cpuIC->enableCPUInterrupt(this);
	setCPUState(kIOCPUStateRunning);
}

void ACPICPU::quiesceCPU() {
	// Not required.
}

kern_return_t ACPICPU::startCPU(vm_offset_t start_paddr, vm_offset_t arg_paddr) {
	// Not implemented.
	kprintf("ACPICPU::startCPU(%p, %p) is a stub! (KERN_FAILURE)\n",
	    (void*)start_paddr, (void*)arg_paddr);
	return KERN_FAILURE;
}

void ACPICPU::haltCPU() {
	// Not required.
}

const OSSymbol *ACPICPU::getCPUName() {
        char buf[32];
        snprintf(buf, sizeof(buf), "cpu%u", index);
	return OSSymbol::withCString(buf);
}

#pragma mark -
#undef super
#define super IOCPUInterruptController

OSDefineMetaClassAndStructors(ACPICPUInterruptController, IOCPUInterruptController);

IOReturn ACPICPUInterruptController::handleInterrupt(void *refCon,
        IOService *nub, int source) {
    return ((ACPIPlatformExpert *)getPlatform())->handleInterrupt(refCon, nub, source);
}
