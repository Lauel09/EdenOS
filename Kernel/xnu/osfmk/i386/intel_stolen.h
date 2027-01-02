/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */
#ifndef _I386_INTEL_STOLEN_H_
#define _I386_INTEL_STOLEN_H_

#include <stdint.h>
#include <mach/boolean.h>

/* Physical range of the graphics stolen memory, if there is one. */
extern boolean_t intel_stolen_memory(uint64_t *base, uint64_t *size);

#endif /* _I386_INTEL_STOLEN_H_ */
