/*-
 * Copyright (c) 2002, 2003 Ian Dowse <iedowse@maths.tcd.ie>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES ARE DISCLAIMED.  IN NO EVENT SHALL THE
 * AUTHOR OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 * X1 port note: FreeBSD libutil expand_number(3), absent from Apple
 * Libsystem.  Local copy keeps the Apple-derived split source unchanged.
 */

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>

int
expand_number(const char *buf, uint64_t *num)
{
	char *end;
	uintmax_t value;
	unsigned shift;

	*num = 0;
	if (buf[0] == '-' || buf[0] == '+')
		return (-1);
	errno = 0;
	value = strtoumax(buf, &end, 0);
	if (errno != 0 || end == buf)
		return (-1);

	switch (tolower((unsigned char)*end)) {
	case 'b':			/* bytes */
		shift = 0;
		end++;
		break;
	case 'k':			/* kilobytes */
		shift = 10;
		end++;
		break;
	case 'm':			/* megabytes */
		shift = 20;
		end++;
		break;
	case 'g':			/* gigabytes */
		shift = 30;
		end++;
		break;
	case 't':			/* terabytes */
		shift = 40;
		end++;
		break;
	case 'p':			/* petabytes */
		shift = 50;
		end++;
		break;
	case '\0':
		shift = 0;
		break;
	default:
		return (-1);
	}
	if (*end == 'B' || *end == 'b')
		end++;
	if (*end != '\0')
		return (-1);
	if (shift >= 64 || value > (UINTMAX_MAX >> shift))
		return (-1);
	*num = (uint64_t)(value << shift);
	return (0);
}
