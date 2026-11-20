/*-
 * Copyright (c) 2004 Ted Unangst <ted.unangst@gmail.com>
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
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 * X1 port note: Apple macOS Libsystem does not export FreeBSD's strtonum(3).
 * Provide a local, behaviour-identical copy rather than bending the
 * Apple-derived uniq source.  Apple: shell_cmds/text_cmds; SDK: no strtonum.
 */

#include <errno.h>
#include <stdlib.h>

long long
strtonum(const char *numstr, long long minval, long long maxval,
    const char **errstrp)
{
	char *ep;
	long long v;

	errno = 0;
	v = strtoll(numstr, &ep, 10);
	if (numstr == ep || *ep != '\0' || errno == EINVAL) {
		if (errstrp != NULL)
			*errstrp = "invalid";
		return (0);
	}
	if (errno == ERANGE || v < minval) {
		if (errstrp != NULL)
			*errstrp = "too small";
		return (0);
	}
	if (v > maxval) {
		if (errstrp != NULL)
			*errstrp = "too large";
		return (0);
	}
	if (errstrp != NULL)
		*errstrp = NULL;
	return (v);
}
