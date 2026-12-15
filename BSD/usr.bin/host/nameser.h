/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Compat shim: Apple's <resolv.h> includes <nameser.h>, whose declarations
 * live in <arpa/nameser.h> on ravynOS.  The macOS SDK ships the same wrapper.
 */
#ifndef _B86_NAMESER_H_
#define _B86_NAMESER_H_
#include <arpa/nameser.h>
#include <arpa/nameser_compat.h>
#endif
