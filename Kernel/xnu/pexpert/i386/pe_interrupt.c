/*
 * Copyright (c) 2000-2006 Apple Computer, Inc. All rights reserved.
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
#include <pexpert/pexpert.h>
#include <pexpert/protos.h>
#include <machine/machine_routines.h>

#if CONFIG_DTRACE && DEVELOPMENT
#include <mach/sdt.h>
#endif

void PE_incoming_interrupt(int);
extern void lapic_end_of_interrupt(void);


struct i386_interrupt_handler {
        int                     source;
	IOInterruptHandler      handler;
	void                    *nub;
	void                    *target;
	void                    *refCon;
};

typedef struct i386_interrupt_handler i386_interrupt_handler_t;

i386_interrupt_handler_t        PE_interrupt_handler;

/*
 * Per-vector dispatch.  xnu's x86 PE_incoming_interrupt path (this file) has
 * historically kept a single global IOInterruptHandler, which means only one
 * device in the whole system can own an interrupt source.  ravynOS needs the
 * polled i8042 driver (bsd/dev/ps2.c) to observe IRQ1/IRQ12 as well as the
 * ApplePS2Controller kext, so keep a per-vector table in addition to the
 * legacy global handler.  A vector with a registered handler is dispatched
 * there first; the global handler still runs for every other vector.
 * Apple: xnu pexpert/i386/pe_interrupt.c (PE_incoming_interrupt).
 */
#define PE_NUM_VECTORS 256
static i386_interrupt_handler_t PE_pervector_handlers[PE_NUM_VECTORS];

void
PE_install_pervector_handler(int vector, void *nub,
    void *target, IOInterruptHandler handler, void *refCon)
{
	i386_interrupt_handler_t *v;

	vector &= 0xff;
	v = &PE_pervector_handlers[vector];
	v->source = vector;
	v->handler = handler;
	v->nub = nub;
	v->target = target;
	v->refCon = refCon;
}

void
PE_incoming_interrupt(int interrupt)
{
	i386_interrupt_handler_t        *vector;
	i386_interrupt_handler_t        *pv;

	pv = &PE_pervector_handlers[interrupt & 0xff];
	if (pv->handler != NULL) {
		pv->handler(pv->target, NULL, pv->nub, interrupt);
		/*
		 * Do not also run the legacy global handler for this vector:
		 * for IRQ1/IRQ12 it wakes the ApplePS2Controller workloop,
		 * which reads port 0x60 again.  QEMU's ps2_read_data() returns
		 * the *last* byte when the queue is empty (EMM386 workaround),
		 * so every key is echoed twice on the console ("iid" for "id").
		 * The per-vector owner has consumed the byte; the kext must not
		 * see the vector.
		 */
		return;
	}

	vector = &PE_interrupt_handler;

	/* An interrupt can arrive before IOKit has installed a handler; ack it at
	 * the LAPIC rather than dereferencing NULL. */
	if (vector->handler == NULL) {
		lapic_end_of_interrupt();
		return;
	}

#if CONFIG_DTRACE && DEVELOPMENT
	DTRACE_INT5(interrupt_start, void *, vector->nub, int, 0,
	    void *, vector->target, IOInterruptHandler, vector->handler,
	    void *, vector->refCon);
#endif

	vector->handler(vector->target, NULL, vector->nub, interrupt);

#if CONFIG_DTRACE && DEVELOPMENT
	DTRACE_INT5(interrupt_complete, void *, vector->nub, int, 0,
	    void *, vector->target, IOInterruptHandler, vector->handler,
	    void *, vector->refCon);
#endif
}

void
PE_install_interrupt_handler(void *nub,
    int source,
    void *target,
    IOInterruptHandler handler,
    void *refCon)
{
	i386_interrupt_handler_t        *vector;

	vector = &PE_interrupt_handler;
	vector->source = source;
	vector->handler = handler;
	vector->nub = nub;
	vector->target = target;
	vector->refCon = refCon;
}
