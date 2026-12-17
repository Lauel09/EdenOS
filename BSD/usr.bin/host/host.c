/* SPDX-License-Identifier: MPL-2.0 */
/*
 * host(1) - DNS lookup utility.
 *
 * CLI-compatible reimplementation of the macOS BIND9 host(1) command
 * (host 9.10.6) on top of the system resolver, libresolv's res_nsend.
 * Queries, output formats, exit codes and error texts follow the host
 * binary's observed behaviour; no BIND source was used.
 */

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <netdb.h>
#include <resolv.h>

#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define VERSION "9.10.6"

static const char *progname;
static int verbose;

/* Exit codes: 0 success, 1 query/usage failure, 2 bad query type or class. */
static void
usage(void)
{
	fprintf(stderr,
	    "Usage: host [-aCdilrTvVw] [-c class] [-N ndots] [-t type] [-W time]\n"
	    "            [-R number] [-m flag] hostname [server]\n"
	    "       -a is equivalent to -v -t ANY\n"
	    "       -c specifies query class for non-IN data\n"
	    "       -C compares SOA records on authoritative nameservers\n"
	    "       -d is equivalent to -v\n"
	    "       -i IP6.INT reverse lookups\n"
	    "       -l lists all hosts in a domain, using AXFR\n"
	    "       -m set memory debugging flag (trace|record|usage)\n"
	    "       -N changes the number of dots allowed before root lookup is done\n"
	    "       -r disables recursive processing\n"
	    "       -R specifies number of retries for UDP packets\n"
	    "       -s a SERVFAIL response should stop query\n"
	    "       -t specifies the query type\n"
	    "       -T enables TCP/IP mode\n"
	    "       -v enables verbose output\n"
	    "       -V print version number and exit\n"
	    "       -w specifies to wait forever for a reply\n"
	    "       -W specifies how long to wait for a reply\n"
	    "       -4 use IPv4 query transport only\n"
	    "       -6 use IPv6 query transport only\n");
}

struct namemap {
	const char *name;
	int value;
};

/* Query types accepted by host 9.10.6 (-t), in nameser.h spelling. */
static const struct namemap type_map[] = {
	{ "A", 1 }, { "NS", 2 }, { "MD", 3 }, { "MF", 4 }, { "CNAME", 5 },
	{ "SOA", 6 }, { "MB", 7 }, { "MG", 8 }, { "MR", 9 }, { "NULL", 10 },
	{ "WKS", 11 }, { "PTR", 12 }, { "HINFO", 13 }, { "MINFO", 14 },
	{ "MX", 15 }, { "TXT", 16 }, { "RP", 17 }, { "AFSDB", 18 },
	{ "X25", 19 }, { "ISDN", 20 }, { "RT", 21 }, { "NSAP", 22 },
	{ "NSAP-PTR", 23 }, { "SIG", 24 }, { "KEY", 25 }, { "PX", 26 },
	{ "GPOS", 27 }, { "AAAA", 28 }, { "LOC", 29 }, { "NXT", 30 },
	{ "SRV", 33 }, { "NAPTR", 35 }, { "KX", 36 }, { "CERT", 37 },
	{ "A6", 38 }, { "DNAME", 39 }, { "SINK", 40 }, { "OPT", 41 },
	{ "APL", 42 }, { "DS", 43 }, { "SSHFP", 44 }, { "IPSECKEY", 45 },
	{ "RRSIG", 46 }, { "NSEC", 47 }, { "DNSKEY", 48 }, { "DHCID", 49 },
	{ "NSEC3", 50 }, { "NSEC3PARAM", 51 }, { "TLSA", 52 }, { "HIP", 55 },
	{ "NINFO", 56 }, { "RKEY", 57 }, { "TALINK", 58 }, { "CDS", 59 },
	{ "CDNSKEY", 60 }, { "OPENPGPKEY", 61 }, { "CSYNC", 62 },
	{ "SPF", 99 }, { "NID", 104 }, { "L32", 105 }, { "L64", 106 },
	{ "LP", 107 }, { "EUI48", 108 }, { "EUI64", 109 }, { "TKEY", 249 },
	{ "TSIG", 250 }, { "IXFR", 251 }, { "AXFR", 252 }, { "MAILB", 253 },
	{ "MAILA", 254 }, { "ANY", 255 }, { "URI", 256 }, { "CAA", 257 },
	{ "AVC", 258 }, { "TA", 32768 }, { "DLV", 32769 },
	{ NULL, 0 }
};

static const struct namemap class_map[] = {
	{ "IN", ns_c_in }, { "CH", ns_c_chaos }, { "CHAOS", ns_c_chaos },
	{ "HS", ns_c_hs }, { "HESIOD", ns_c_hs }, { "NONE", ns_c_none },
	{ "ANY", ns_c_any }, { NULL, 0 }
};

static int
name_to_value(const struct namemap *map, const char *name, int numeric_prefix)
{
	char *end;
	long v;

	for (; map->name != NULL; map++)
		if (strcasecmp(map->name, name) == 0)
			return (map->value);

	/* TYPE1234 form is accepted; a bare number is not. */
	if (numeric_prefix && strncasecmp(name, "TYPE", 4) == 0 &&
	    name[4] != '\0') {
		v = strtol(name + 4, &end, 10);
		if (*end == '\0' && v >= 0 && v <= 65535)
			return ((int)v);
	}
	return (-1);
}

static const char *
type_to_name(int type)
{
	static char buf[16];
	const struct namemap *map;

	for (map = type_map; map->name != NULL; map++)
		if (map->value == type)
			return (map->name);
	snprintf(buf, sizeof(buf), "TYPE%d", type);
	return (buf);
}

static const char *
class_to_name(int class_)
{
	const struct namemap *map;

	for (map = class_map; map->name != NULL; map++)
		if (map->value == class_)
			return (map->name);
	return ("CLASS?");
}

static const char *
rcode_to_name(int rcode)
{
	switch (rcode) {
	case 0: return ("NOERROR");
	case 1: return ("FORMERR");
	case 2: return ("SERVFAIL");
	case 3: return ("NXDOMAIN");
	case 4: return ("NOTIMP");
	case 5: return ("REFUSED");
	case 6: return ("YXDOMAIN");
	case 7: return ("YXRRSET");
	case 8: return ("NXRRSET");
	case 9: return ("NOTAUTH");
	case 10: return ("NOTZONE");
	default: return ("UNKNOWN");
	}
}

static const char *
opcode_to_name(int opcode)
{
	switch (opcode) {
	case ns_o_query: return ("QUERY");
	case ns_o_iquery: return ("IQUERY");
	case ns_o_status: return ("STATUS");
	case ns_o_notify: return ("NOTIFY");
	case ns_o_update: return ("UPDATE");
	default: return ("UNKNOWN");
	}
}

/*
 * Reverse name for an address, without the trailing dot (the caller makes
 * it absolute).  Returns NULL if the text is not a numeric address.
 */
static char *
reverse_name(const char *text, int ip6_int)
{
	static char buf[256];
	unsigned char addr[sizeof(struct in6_addr)];
	int i, n;

	if (inet_pton(AF_INET, text, addr) == 1) {
		snprintf(buf, sizeof(buf), "%u.%u.%u.%u.in-addr.arpa",
		    addr[3], addr[2], addr[1], addr[0]);
		return (buf);
	}
	if (inet_pton(AF_INET6, text, addr) == 1) {
		char *p = buf;
		for (i = 15; i >= 0; i--) {
			n = snprintf(p, (size_t)(buf + sizeof(buf) - p),
			    "%x.%x.", addr[i] & 0xf, addr[i] >> 4);
			if (n < 0)
				return (NULL);
			p += n;
		}
		snprintf(p, (size_t)(buf + sizeof(buf) - p), "%s",
		    ip6_int ? "ip6.int" : "ip6.arpa");
		return (buf);
	}
	return (NULL);
}

/*
 * Rdata presentation used by the verbose section dump, dig style.
 */
static void
print_rdata(FILE *fp, ns_msg *msg, ns_rr *rr)
{
	const u_char *base = ns_msg_base(*msg);
	const u_char *end = ns_msg_end(*msg);
	const u_char *rd = ns_rr_rdata(*rr);
	int rdlen = ns_rr_rdlen(*rr);
	char namebuf[NS_MAXDNAME];
	char addr[INET6_ADDRSTRLEN];
	int i, len;

	switch (ns_rr_type(*rr)) {
	case ns_t_a:
		if (rdlen == 4)
			fprintf(fp, "%s", inet_ntop(AF_INET, rd, addr,
			    sizeof(addr)));
		else
			goto generic;
		break;
	case ns_t_aaaa:
		if (rdlen == 16)
			fprintf(fp, "%s", inet_ntop(AF_INET6, rd, addr,
			    sizeof(addr)));
		else
			goto generic;
		break;
	case ns_t_ns:
	case ns_t_cname:
	case ns_t_ptr:
	case ns_t_mb:
	case ns_t_md:
	case ns_t_mf:
	case ns_t_mg:
	case ns_t_mr:
		if (dn_expand(base, end, rd, namebuf, sizeof(namebuf)) >= 0)
			fprintf(fp, "%s", namebuf);
		else
			goto generic;
		break;
	case ns_t_mx:
		if (rdlen > 2 && dn_expand(base, end, rd + 2, namebuf,
		    sizeof(namebuf)) >= 0)
			fprintf(fp, "%u %s", ns_get16(rd), namebuf);
		else
			goto generic;
		break;
	case ns_t_txt: {
		int q = 0;
		while (q < rdlen) {
			len = rd[q++];
			if (len > rdlen - q)
				break;
			if (q > 1)
				fputc(' ', fp);
			fputc('"', fp);
			for (i = 0; i < len; i++) {
				unsigned char c = rd[q + i];
				if (c == '"' || c == '\\')
					fprintf(fp, "\\%c", c);
				else if (c >= 0x20 && c < 0x7f)
					fputc(c, fp);
				else
					fprintf(fp, "\\%03u", c);
			}
			fputc('"', fp);
			q += len;
		}
		break;
	}
	case ns_t_soa: {
		const u_char *p = rd;
		char rname[NS_MAXDNAME];
		if (dn_expand(base, end, p, namebuf, sizeof(namebuf)) < 0)
			goto generic;
		if (ns_name_skip(&p, end) < 0)
			goto generic;
		if (dn_expand(base, end, p, rname, sizeof(rname)) < 0)
			goto generic;
		if (ns_name_skip(&p, end) < 0 || end - p < 20)
			goto generic;
		fprintf(fp, "%s %s %u %u %u %u %u", namebuf, rname,
		    ns_get32(p), ns_get32(p + 4), ns_get32(p + 8),
		    ns_get32(p + 12), ns_get32(p + 16));
		break;
	}
	case ns_t_srv:
		if (rdlen > 6 && dn_expand(base, end, rd + 6, namebuf,
		    sizeof(namebuf)) >= 0)
			fprintf(fp, "%u %u %u %s", ns_get16(rd),
			    ns_get16(rd + 2), ns_get16(rd + 4), namebuf);
		else
			goto generic;
		break;
	default:
	generic:
		fprintf(fp, "\\# %d", rdlen);
		for (i = 0; i < rdlen; i++)
			fprintf(fp, " %02x", rd[i]);
		break;
	}
}

/* Tabs after a name, matching host's column layout. */
static void
print_tabs(FILE *fp, const char *name, int fixed)
{
	int i, len = (int)strlen(name);

	if (fixed)
		for (i = len; i < 24; i += 8)
			fputc('\t', fp);
	else
		for (i = len; i < 32; i += 8)
			fputc('\t', fp);
}

static void
print_header(FILE *fp, ns_msg *msg)
{
	HEADER *hp = (HEADER *)ns_msg_base(*msg);

	fprintf(fp, ";; ->>HEADER<<- opcode: %s, status: %s, id: %d\n",
	    opcode_to_name(hp->opcode), rcode_to_name(hp->rcode),
	    ns_msg_id(*msg));
	fprintf(fp, ";; flags:");
	if (hp->qr) fprintf(fp, " qr");
	if (hp->aa) fprintf(fp, " aa");
	if (hp->tc) fprintf(fp, " tc");
	if (hp->rd) fprintf(fp, " rd");
	if (hp->ra) fprintf(fp, " ra");
	if (hp->ad) fprintf(fp, " ad");
	if (hp->cd) fprintf(fp, " cd");
	fprintf(fp, "; QUERY: %d, ANSWER: %d, AUTHORITY: %d, ADDITIONAL: %d\n",
	    ns_msg_count(*msg, ns_s_qd), ns_msg_count(*msg, ns_s_an),
	    ns_msg_count(*msg, ns_s_ns), ns_msg_count(*msg, ns_s_ar));
}

static void
print_sections(FILE *fp, ns_msg *msg)
{
	static const struct { ns_sect sect; const char *label; } sections[] = {
		{ ns_s_qd, "QUESTION" },
		{ ns_s_an, "ANSWER" },
		{ ns_s_ns, "AUTHORITY" },
		{ ns_s_ar, "ADDITIONAL" },
	};
	unsigned s;
	int i, count;
	ns_rr rr;

	for (s = 0; s < sizeof(sections) / sizeof(sections[0]); s++) {
		count = ns_msg_count(*msg, sections[s].sect);
		if (count == 0)
			continue;
		fprintf(fp, "\n;; %s SECTION:\n", sections[s].label);
		for (i = 0; i < count; i++) {
			if (ns_parserr(msg, sections[s].sect, i, &rr) < 0)
				continue;
			if (sections[s].sect == ns_s_qd) {
				fprintf(fp, ";%s", ns_rr_name(rr));
				print_tabs(fp, ns_rr_name(rr), 0);
				fprintf(fp, "%s\t%s\n",
				    class_to_name(ns_rr_class(rr)),
				    type_to_name(ns_rr_type(rr)));
			} else {
				fprintf(fp, "%s", ns_rr_name(rr));
				print_tabs(fp, ns_rr_name(rr), 1);
				fprintf(fp, "%u\t%s\t%s\t",
				    ns_rr_ttl(rr),
				    class_to_name(ns_rr_class(rr)),
				    type_to_name(ns_rr_type(rr)));
				print_rdata(fp, msg, &rr);
				fputc('\n', fp);
			}
		}
	}
}

/* One-line summaries printed when not verbose. */
static void
show_summary(FILE *fp, ns_msg *msg)
{
	const u_char *base = ns_msg_base(*msg);
	const u_char *end = ns_msg_end(*msg);
	ns_rr rr;
	int i, count = ns_msg_count(*msg, ns_s_an);
	char namebuf[NS_MAXDNAME], addr[INET6_ADDRSTRLEN];

	for (i = 0; i < count; i++) {
		if (ns_parserr(msg, ns_s_an, i, &rr) < 0)
			continue;
		switch (ns_rr_type(rr)) {
		case ns_t_a:
			fprintf(fp, "%s has address %s\n", ns_rr_name(rr),
			    inet_ntop(AF_INET, ns_rr_rdata(rr), addr,
			    sizeof(addr)));
			break;
		case ns_t_aaaa:
			fprintf(fp, "%s has IPv6 address %s\n", ns_rr_name(rr),
			    inet_ntop(AF_INET6, ns_rr_rdata(rr), addr,
			    sizeof(addr)));
			break;
		case ns_t_mx:
			if (dn_expand(base, end, ns_rr_rdata(rr) + 2, namebuf,
			    sizeof(namebuf)) >= 0)
				fprintf(fp, "%s mail is handled by %u %s\n",
				    ns_rr_name(rr), ns_get16(ns_rr_rdata(rr)),
				    namebuf);
			break;
		case ns_t_ns:
			if (dn_expand(base, end, ns_rr_rdata(rr), namebuf,
			    sizeof(namebuf)) >= 0)
				fprintf(fp, "%s name server %s\n",
				    ns_rr_name(rr), namebuf);
			break;
		case ns_t_cname:
			if (dn_expand(base, end, ns_rr_rdata(rr), namebuf,
			    sizeof(namebuf)) >= 0)
				fprintf(fp, "%s is an alias for %s\n",
				    ns_rr_name(rr), namebuf);
			break;
		case ns_t_ptr:
			if (dn_expand(base, end, ns_rr_rdata(rr), namebuf,
			    sizeof(namebuf)) >= 0)
				fprintf(fp, "%s domain name pointer %s\n",
				    ns_rr_name(rr), namebuf);
			break;
		case ns_t_txt: {
			const u_char *rd = ns_rr_rdata(rr);
			int rdlen = ns_rr_rdlen(rr), q = 0, len, k;
			fprintf(fp, "%s descriptive text", ns_rr_name(rr));
			while (q < rdlen) {
				len = rd[q++];
				if (len > rdlen - q)
					break;
				fprintf(fp, " \"");
				for (k = 0; k < len; k++) {
					unsigned char c = rd[q + k];
					if (c == '"' || c == '\\')
						fprintf(fp, "\\%c", c);
					else if (c >= 0x20 && c < 0x7f)
						fputc(c, fp);
					else
						fprintf(fp, "\\%03u", c);
				}
				fputc('"', fp);
				q += len;
			}
			fputc('\n', fp);
			break;
		}
		case ns_t_soa: {
			const u_char *p = ns_rr_rdata(rr);
			char mname[NS_MAXDNAME], rname[NS_MAXDNAME];
			if (dn_expand(base, end, p, mname,
			    sizeof(mname)) < 0)
				break;
			if (ns_name_skip(&p, end) < 0)
				break;
			if (dn_expand(base, end, p, rname,
			    sizeof(rname)) < 0)
				break;
			if (ns_name_skip(&p, end) < 0 || end - p < 20)
				break;
			fprintf(fp, "%s has SOA record %s %s %u %u %u %u %u\n",
			    ns_rr_name(rr), mname, rname, ns_get32(p),
			    ns_get32(p + 4), ns_get32(p + 8),
			    ns_get32(p + 12), ns_get32(p + 16));
			break;
		}
		case ns_t_srv:
			if (dn_expand(base, end, ns_rr_rdata(rr) + 6, namebuf,
			    sizeof(namebuf)) >= 0)
				fprintf(fp, "%s has SRV record %u %u %u %s\n",
				    ns_rr_name(rr),
				    ns_get16(ns_rr_rdata(rr)),
				    ns_get16(ns_rr_rdata(rr) + 2),
				    ns_get16(ns_rr_rdata(rr) + 4), namebuf);
			break;
		default: {
			const u_char *rd = ns_rr_rdata(rr);
			int rdlen = ns_rr_rdlen(rr), k;
			fprintf(fp, "%s has %s record \\# %d",
			    ns_rr_name(rr), type_to_name(ns_rr_type(rr)),
			    rdlen);
			for (k = 0; k < rdlen; k++)
				fprintf(fp, " %02x", rd[k]);
			fputc('\n', fp);
			break;
		}
		}
	}
}

static void
server_text(res_state st, char *buf, size_t len)
{
	union res_sockaddr_union u[MAXNS];
	int n = res_getservers(st, u, MAXNS);

	if (n < 1) {
		snprintf(buf, len, "?");
		return;
	}
	if (u[0].sin.sin_family == AF_INET6)
		inet_ntop(AF_INET6, &u[0].sin6.sin6_addr, buf, len);
	else
		inet_ntop(AF_INET, &u[0].sin.sin_addr, buf, len);
}

/*
 * Send one query (with the resolver search list for relative names) and
 * print the outcome.
 * absolute: the name is fully qualified (reverse names).
 * check_nodata: print "has no <type> record" when NOERROR has no answers.
 * Returns 0 on success, 1 on failure.
 */
static int
lookup(res_state st, const char *name, const char *display,
    const char *msgname, int class_, int type, int absolute,
    int check_nodata)
{
	u_char answer[NS_PACKETSZ];
	u_char query[NS_PACKETSZ];
	struct timeval tv0, tv1;
	char server[INET6_ADDRSTRLEN];
	char cand[MAXDNSRCH + 2][NS_MAXDNAME];
	const char *candp[MAXDNSRCH + 2];
	int ncand = 0, ci, qlen, n = -1, rcode = -1, ancount = 0, ms = 0;
	int i, dots = 0, asis = 0, saved_errno = 0;
	const char *p;
	ns_msg msg;
	HEADER *hp;

	if (verbose)
		printf("Trying \"%s\"\n", display);

	if (absolute || (name[0] != '\0' &&
	    name[strlen(name) - 1] == '.')) {
		snprintf(cand[0], sizeof(cand[0]), "%s", name);
		candp[ncand++] = cand[0];
	} else {
		for (p = name; *p != '\0'; p++)
			if (*p == '.')
				dots++;
		if (dots >= (int)st->ndots) {
			snprintf(cand[ncand], sizeof(cand[ncand]), "%s.", name);
			candp[ncand] = cand[ncand];
			ncand++;
			asis = 1;
		}
		for (i = 0; i < MAXDNSRCH && st->dnsrch[i] != NULL; i++) {
			if (st->dnsrch[i][0] == '\0')
				continue;
			snprintf(cand[ncand], sizeof(cand[ncand]), "%s.%s.",
			    name, st->dnsrch[i]);
			candp[ncand] = cand[ncand];
			ncand++;
		}
		if (!asis) {
			snprintf(cand[ncand], sizeof(cand[ncand]), "%s.", name);
			candp[ncand] = cand[ncand];
			ncand++;
		}
	}

	for (ci = 0; ci < ncand; ci++) {
		qlen = res_mkquery(ns_o_query, candp[ci], class_, type,
		    NULL, 0, NULL, query, sizeof(query));
		if (qlen < 0) {
			printf(";; couldn't make query: %s\n",
			    strerror(errno));
			return (1);
		}
		gettimeofday(&tv0, NULL);
		n = res_nsend(st, query, qlen, answer, sizeof(answer));
		saved_errno = errno;
		gettimeofday(&tv1, NULL);
		ms = (int)((tv1.tv_sec - tv0.tv_sec) * 1000 +
		    (tv1.tv_usec - tv0.tv_usec) / 1000);
		if (n <= 0)
			break;
		hp = (HEADER *)answer;
		rcode = hp->rcode;
		ancount = ntohs(hp->ancount);
		/* NXDOMAIN moves on to the next search candidate. */
		if (rcode != 3 || ci + 1 >= ncand)
			break;
	}

	if (n <= 0) {
		union res_sockaddr_union u;
		char num[INET6_ADDRSTRLEN];

		num[0] = '\0';
		if ((st->options & RES_USEVC) && saved_errno == ECONNREFUSED &&
		    res_getservers(st, &u, 1) > 0) {
			if (u.sin.sin_family == AF_INET)
				inet_ntop(AF_INET, &u.sin.sin_addr, num,
				    sizeof(num));
			else if (u.sin.sin_family == AF_INET6)
				inet_ntop(AF_INET6, &u.sin6.sin6_addr, num,
				    sizeof(num));
		}
		if (num[0] != '\0')
			printf(";; Connection to %s#53(%s) for %s failed: "
			    "connection refused.\n", num, num, display);
		else
			printf(";; connection timed out; no servers could "
			    "be reached\n");
		return (1);
	}

	server_text(st, server, sizeof(server));

	if (rcode != 0) {
		printf("Host %s not found: %d(%s)\n", msgname, rcode,
		    rcode_to_name(rcode));
		if (verbose)
			printf("Received %d bytes from %s#53 in %d ms\n", n,
			    server, ms);
		return (1);
	}

	if (ns_initparse(answer, n, &msg) < 0) {
		printf(";; couldn't parse reply: %s\n", strerror(errno));
		return (1);
	}

	if (verbose) {
		if (ancount > 0) {
			print_header(stdout, &msg);
			print_sections(stdout, &msg);
			fputc('\n', stdout);
		}
		printf("Received %d bytes from %s#53 in %d ms\n", n, server,
		    ms);
	} else {
		show_summary(stdout, &msg);
		if (ancount == 0 && check_nodata)
			printf("%s has no %s record\n", display,
			    type_to_name(type));
	}
	return (0);
}

int
main(int argc, char **argv)
{
	struct __res_state state;
	const char *name, *server = NULL;
	char *rev, qname[NS_MAXDNAME], display[NS_MAXDNAME];
	int ch, type = 0, class_ = ns_c_in, family = AF_UNSPEC;
	int ip6_int = 0, recurse = 1, tcp = 0, ndots = -1, retries = -1;
	int wait = -1, rc = 0, n, i;
	int do_compare = 0, do_list = 0;
	int default_types[3] = { ns_t_a, ns_t_aaaa, ns_t_mx };
	union res_sockaddr_union srv[1];
	struct addrinfo hints, *ai;

	progname = argv[0];
	verbose = 0;

	/* host's -W and -R take a decimal number; -w waits forever. */
	while ((ch = getopt(argc, argv, "ac:Cdilm:nN:rR:st:TvVwW:46")) != -1) {
		switch (ch) {
		case 'a':
			verbose = 1;
			type = ns_t_any;
			break;
		case 'c':
			class_ = name_to_value(class_map, optarg, 0);
			if (class_ < 0) {
				fprintf(stderr, "%s: invalid class: %s\n\n",
				    progname, optarg);
				exit(2);
			}
			break;
		case 'C':
			do_compare = 1;
			break;
		case 'd':
			verbose = 1;
			break;
		case 'i':
			ip6_int = 1;
			break;
		case 'l':
			do_list = 1;
			break;
		case 'm':
			/* Apple's release host has no memory debugging. */
			usage();
			exit(1);
		case 'N':
			ndots = atoi(optarg);
			break;
		case 'n':
			/* Accepted like Apple's host; no observable effect
			 * could be pinned (see Docs/compat/B86.md). */
			break;
		case 'r':
			recurse = 0;
			break;
		case 'R':
			retries = atoi(optarg);
			break;
		case 's':
			break;
		case 't':
			type = name_to_value(type_map, optarg, 1);
			if (type < 0) {
				fprintf(stderr, "%s: invalid type: %s\n\n",
				    progname, optarg);
				exit(2);
			}
			break;
		case 'T':
			tcp = 1;
			break;
		case 'v':
			verbose = 1;
			break;
		case 'V':
			fprintf(stderr, "host %s\n", VERSION);
			exit(0);
		case 'w':
			wait = 0;
			break;
		case 'W':
			wait = atoi(optarg);
			break;
		case '4':
			family = AF_INET;
			break;
		case '6':
			family = AF_INET6;
			break;
		default:
			usage();
			exit(1);
		}
	}
	argc -= optind;
	argv += optind;

	if (argc < 1) {
		usage();
		exit(1);
	}
	name = argv[0];
	if (argc > 1)
		server = argv[1];

	if (*name == '\0') {
		fprintf(stderr,
		    "%s: '' is not a legal name (unexpected end of input)\n",
		    progname);
		exit(1);
	}
	if (name[0] == '.' || strstr(name, "..") != NULL) {
		fprintf(stderr, "%s: '%s' is not a legal name (empty label)\n",
		    progname, name);
		exit(1);
	}
	if (do_compare) {
		fprintf(stderr, "%s: -C not implemented\n", progname);
		exit(1);
	}
	if (do_list) {
		fprintf(stderr, "%s: -l not implemented\n", progname);
		exit(1);
	}

	if (res_ninit(&state) != 0) {
		fprintf(stderr, "%s: can't initialize resolver\n", progname);
		exit(1);
	}

	if (ndots >= 0)
		state.ndots = (unsigned)ndots;
	if (retries > 0)
		state.retry = retries;
	if (wait > 0)
		state.retrans = wait;
	if (wait == 0)
		state.retrans = 0;
	if (!recurse)
		state.options &= ~RES_RECURSE;
	if (tcp)
		state.options |= RES_USEVC;

	if (server != NULL) {
		memset(&hints, 0, sizeof(hints));
		hints.ai_family = family;
		hints.ai_socktype = SOCK_DGRAM;
		if (getaddrinfo(server, "domain", &hints, &ai) != 0) {
			fprintf(stderr,
			    "%s: couldn't get address for '%s': not found\n",
			    progname, server);
			exit(1);
		}
		memset(srv, 0, sizeof(srv));
		if (ai->ai_family == AF_INET6) {
			memcpy(&srv[0].sin6, ai->ai_addr,
			    sizeof(struct sockaddr_in6));
		} else {
			memcpy(&srv[0].sin, ai->ai_addr,
			    sizeof(struct sockaddr_in));
		}
		res_setservers(&state, srv, 1);
		freeaddrinfo(ai);
	}

	/* Drop name servers whose transport family was excluded. */
	if (family != AF_UNSPEC && state.nscount > 0) {
		union res_sockaddr_union all[MAXNS], keep[MAXNS];
		int total = res_getservers(&state, all, MAXNS);
		int kept = 0;

		for (i = 0; i < total; i++) {
			if (family == AF_INET &&
			    all[i].sin.sin_family != AF_INET)
				continue;
			if (family == AF_INET6 &&
			    all[i].sin.sin_family != AF_INET6)
				continue;
			keep[kept++] = all[i];
		}
		res_setservers(&state, keep, kept);
	}

	rev = reverse_name(name, ip6_int);
	if (rev != NULL) {
		char msgname[NS_MAXDNAME];

		snprintf(display, sizeof(display), "%s", rev);
		snprintf(msgname, sizeof(msgname), "%s", rev);
		snprintf(qname, sizeof(qname), "%s.", rev);
		if (type == 0)
			type = ns_t_ptr;
		/* Apple's host shows the IPv4 reverse name with a dot. */
		if (strstr(rev, ".in-addr.arpa") != NULL)
			strlcat(msgname, ".", sizeof(msgname));
		rc = lookup(&state, qname, display, msgname, class_, type,
		    1, 1);
	} else {
		int types[3], ntypes = 0;

		snprintf(display, sizeof(display), "%s", name);
		if (type != 0) {
			types[ntypes++] = type;
		} else {
			for (i = 0; i < 3; i++)
				types[ntypes++] = default_types[i];
		}
		for (i = 0; i < ntypes; i++) {
			snprintf(qname, sizeof(qname), "%s", name);
			n = lookup(&state, qname, display, display,
			    class_, types[i], 0, type != 0);
			if (n != 0)
				break;
		}
		rc = n;
	}

	res_nclose(&state);
	return (rc);
}
