/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (C) 2019 Jan Sucan <jansucan@FreeBSD.org>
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
 */

#ifndef MAIN_H
#define MAIN_H 1

#ifdef IPSEC
#include <netipsec/ipsec.h>
#endif /*IPSEC*/

#if defined(INET) && defined(IPSEC) && defined(IPSEC_POLICY_IPSEC)
 #define PING4ADDOPTS "P:"
#else
 #define PING4ADDOPTS
#endif
#define PING4OPTS ".::4AaC:c:DdfG:g:Hh:I:i:Ll:M:m:nop:QqRrS:s:T:t:vW:z:" PING4ADDOPTS

#if defined(INET6) && defined(IPSEC) && defined(IPSEC_POLICY_IPSEC)
 #define PING6ADDOPTS "P:"
#elif defined(INET6) && defined(IPSEC) && !defined(IPSEC_POLICY_IPSEC)
 #define PING6ADDOPTS "ZE"
#else
 #define PING6ADDOPTS
#endif
#define PING6OPTS ".::6Aab:C:c:Dde:fHI:i:k:l:m:nNoOp:qS:s:t:uvyYW:z:" PING6ADDOPTS

#ifdef __APPLE__
/*
 * Apple's ping/ping6 option sets (SDK man pages ping(8), ping6(8)).
 * ping is IPv4-only and ping6 IPv6-only; neither accepts -4/-6.
 */
#include <getopt.h>
#undef PING4OPTS
#undef PING6OPTS
#define PING4OPTS "AaCDdfLnoQqRrvb:c:G:g:h:i:k:K:l:M:m:p:P:S:s:T:t:W:z:I:"
#define PING6OPTS "CDdfHmnNoqrRtvwWa:b:B:c:g:h:I:i:l:p:P:S:s:z:k:K:"

#define OPT_APPLE_CONNECT	0x1000
#define OPT_APPLE_TIME		0x1001
#define OPT_APPLE_PRINT_ID	0x1002
#define OPT_APPLE_PRINT_REQ	0x1003
#define APPLE_LONGOPTS \
	{ "apple-connect", no_argument, NULL, OPT_APPLE_CONNECT }, \
	{ "apple-time", no_argument, NULL, OPT_APPLE_TIME }, \
	{ "apple-print-id", no_argument, NULL, OPT_APPLE_PRINT_ID }, \
	{ "apple-print-req", no_argument, NULL, OPT_APPLE_PRINT_REQ }
#endif /* __APPLE__ */

/* various options */
extern u_int options;
#define	F_HOSTNAME	0x0004

extern char *hostname;

/* counters */
extern long nreceived;		/* # of packets we got back */
extern long nrepeats;		/* number of duplicates */
extern long ntransmitted;	/* sequence # for outbound packets = #sent */
extern long nrcvtimeout;	/* # of packets we got back after waittime */

/* nonzero if we've been told to finish up */
extern volatile sig_atomic_t seenint;
extern volatile sig_atomic_t seeninfo;

/* timing */
extern int timing;		/* flag to do timing */
extern double tmin;		/* minimum round trip time */
extern double tmax;		/* maximum round trip time */
extern double tsum;		/* sum of all times, for doing average */
extern double tsumsq;		/* sum of all times squared, for std. dev. */

void onsignal(int);
void pr_summary(FILE * __restrict);
void usage(void) __dead2;
#ifdef __APPLE__
int apple_traffic_class(const char *, int *);
int apple_net_service_type(const char *, int *);
#endif

#endif
