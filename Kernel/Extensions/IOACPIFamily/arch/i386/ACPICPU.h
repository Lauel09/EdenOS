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
 * AppleI386CPU.h
 * 
 * March 6, 2000 jliu
 *    Created based on AppleCPU.
 */
/*
 * Modified by the EdenOS project, 2027: ported to the ACPI platform expert as
 * ACPICPU.h, with one object for each processor listed in the MADT.
 */

#ifndef _IOKIT_ACPICPU_H
#define _IOKIT_ACPICPU_H

#include <IOKit/IOCPU.h>

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

class ACPICPU : public IOCPU
{
    OSDeclareDefaultStructors(ACPICPU);

private:
    IOCPUInterruptController * cpuIC;
    uint32_t                   cpuIndex;    /* 0 is the boot processor */
    uint32_t                   apicID;
    bool                       registered;

public:
    virtual bool             start(IOService * provider) APPLE_KEXT_OVERRIDE;
    virtual void             initCPU(bool boot) APPLE_KEXT_OVERRIDE;
    virtual void             quiesceCPU(void) APPLE_KEXT_OVERRIDE;
    virtual kern_return_t    startCPU(vm_offset_t start_paddr,
				      vm_offset_t arg_paddr) APPLE_KEXT_OVERRIDE;
    virtual void             haltCPU(void) APPLE_KEXT_OVERRIDE;
    virtual const OSSymbol * getCPUName(void) APPLE_KEXT_OVERRIDE;

    /*
     * Start the application processors among cpus. Call once, after start()
     * has returned for every processor.
     */
    static void              startProcessors(OSArray * cpus);
};

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

class ACPICPUInterruptController : public IOCPUInterruptController
{
    OSDeclareDefaultStructors(ACPICPUInterruptController);

public:
    virtual IOReturn handleInterrupt(void *      refCon,
                                     IOService * nub,
                                     int         source) APPLE_KEXT_OVERRIDE;
};

#endif /* ! _IOKIT_ACPICPU_H */
