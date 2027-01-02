/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */

/*
 * XNU's private headers include this file, which Apple does not publish, for the
 * availability marks of private interfaces. EdenOS does not limit those.
 */
#ifndef EDEN_AVAILABILITY_INTERNAL_PRIVATE_H
#define EDEN_AVAILABILITY_INTERNAL_PRIVATE_H

#ifndef SPI_AVAILABLE
#define SPI_AVAILABLE(...)
#endif
#ifndef __SPI_AVAILABLE
#define __SPI_AVAILABLE(...)
#endif

#endif
