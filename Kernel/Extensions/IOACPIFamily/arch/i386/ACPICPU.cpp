/*
 * Copyright (c) 2000-2003 Apple Computer, Inc. All rights reserved.
 *
 * @APPLE_LICENSE_HEADER_START@
 * 
 * The contents of this file constitute Original Code as defined in and
 * are subject to the Apple Public Source License Version 1.1 (the
 * "License").  You may not use this file except in compliance with the
 * License.  Please obtain a copy of the License at
 * http://www.apple.com/publicsource and read it before using this file.
 * 
 * This Original Code and all software distributed under the License are
 * distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, EITHER
 * EXPRESS OR IMPLIED, AND APPLE HEREBY DISCLAIMS ALL SUCH WARRANTIES,
 * INCLUDING WITHOUT LIMITATION, ANY WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE OR NON-INFRINGEMENT.  Please see the
 * License for the specific language governing rights and limitations
 * under the License.
 * 
 * @APPLE_LICENSE_HEADER_END@
 */
/*
 * Copyright (c) 2000-2003 Apple Computer, Inc.  All rights reserved.
 *
 * AppleI386CPU.cpp
 * 
 * March 6, 2000 jliu
 *    Created based on AppleCPU.
 */
/*
 * Modified by the EdenOS project, 2027: ported to the ACPI platform expert as
 * ACPICPU.cpp. Each MADT processor is registered with Mach, the application
 * processors are started after the last registration, and interrupts are
 * dispatched through the platform expert.
 */

#include <i386/machine_routines.h>
#include <i386/mp.h>            /* MAX_CPUS */

#include "ACPICPU.h"
#include "ACPIPlatformExpert.h"

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#undef super
#define super IOCPU

OSDefineMetaClassAndStructors(ACPICPU, IOCPU);

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/*
 * ACPIPlatformExpert::start() calls this for one processor after the other on
 * one thread, which serializes the registrations. A kernel may boot every
 * processor from inside the last one, so all of this processor's set-up comes
 * before its registration, and the boot processor comes first.
 */
bool ACPICPU::start(IOService * provider)
{
    OSArray *  cpus;
    OSNumber * number;
    OSNumber * apic;

    /* Only the platform expert may start a processor: never register twice. */
    ACPIPlatformExpert * platform = OSDynamicCast(ACPIPlatformExpert, provider);
    if (platform == 0 || registered) return false;

    IOLog("ACPICPU::start(%p)\n", provider);

    /* IOCPU hides the getProperty() that takes a string. */
    IORegistryEntry * entry = this;
    number = OSDynamicCast(OSNumber, entry->getProperty("cpu-number"));
    apic   = OSDynamicCast(OSNumber, entry->getProperty("apic-id"));
    cpus   = platform->getCPUArray();
    if (number == 0 || apic == 0 || cpus == 0) return false;
    cpuIndex = number->unsigned32BitValue();
    apicID   = apic->unsigned32BitValue();

    if (!super::start(provider)) return false;

    cpuIC = new ACPICPUInterruptController;
    if (cpuIC == 0) return false;

    /*
     * The first argument tells Mach how many processors to expect; each
     * controller serves only its own one.
     */
    if (cpuIC->initCPUInterruptController(cpus->getCount(), 1) != kIOReturnSuccess)
        return false;

    cpuIC->attach(this);

    cpuIC->registerCPUInterruptController();

    setCPUNumber(cpuIndex);
    setCPUState(kIOCPUStateUninitalized);

    // Hack. Call initCPU() ourself since no one else will.
    initCPU(cpuIndex == 0);

    // Register this CPU with mach.
    if (ml_processor_register((cpu_id_t)this, apicID, &machProcessor,
                              cpuIndex == 0, FALSE) != KERN_SUCCESS) {
        IOLog("ACPICPU: registration of APIC id %u failed\n", apicID);
        return false;
    }
    registered = true;

    registerService();

    return true;
}

void ACPICPU::startProcessors(OSArray * cpus)
{
    boolean_t istate;
    bool      first = true;

    /*
     * The first start call sorts the processor topology and initializes the
     * Mach processors, and returns with the interrupt state it was entered
     * with. Interrupts must be off for all of it: a processor is visible to
     * the scheduler before its slot is filled in, and an AST on the boot
     * processor in that window panics.
     */
    istate = ml_set_interrupts_enabled(FALSE);
    for (unsigned int i = 0; i < cpus->getCount(); i++) {
        ACPICPU * cpu = OSDynamicCast(ACPICPU, cpus->getObject(i));

        if (cpu == 0 || !cpu->registered || cpu->cpuIndex == 0) continue;

        /*
         * Mach refuses processors beyond the cpus= boot argument, and
         * reports a processor that does not answer by itself.
         */
        ml_processor_register((cpu_id_t)cpu, cpu->apicID, &cpu->machProcessor,
                              FALSE, TRUE);
        if (first) {
            ml_set_interrupts_enabled(istate);
            first = false;
        }
    }
    if (first) ml_set_interrupts_enabled(istate);
}

void ACPICPU::initCPU(bool /*boot*/)
{
    cpuIC->enableCPUInterrupt(this);

    setCPUState(kIOCPUStateRunning);
}

void ACPICPU::quiesceCPU(void)
{
}

kern_return_t ACPICPU::startCPU(vm_offset_t /*start_paddr*/,
				     vm_offset_t /*arg_paddr*/)
{
  return KERN_FAILURE;
}

void ACPICPU::haltCPU(void)
{
}

const OSSymbol * ACPICPU::getCPUName(void)
{
    char name[16];

    snprintf(name, sizeof(name), "cpu%u", cpuIndex);
    return OSSymbol::withCString(name);
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#undef super
#define super IOCPUInterruptController

OSDefineMetaClassAndStructors(ACPICPUInterruptController, 
                              IOCPUInterruptController);

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/*
 * Runs in interrupt context: no locks, allocation or registry access. The
 * platform expert routes the vector to the interrupt controller that owns it.
 */
IOReturn ACPICPUInterruptController::handleInterrupt(void * refCon,
                                                     IOService * nub,
                                                     int source)
{
    ACPIPlatformExpert * platform =
        static_cast<ACPIPlatformExpert *>(getPlatform());

    if (platform == 0) return kIOReturnNotFound;

    return platform->handleInterrupt(refCon, nub, source);
}
