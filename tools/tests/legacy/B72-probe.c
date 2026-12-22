/* SPDX-License-Identifier: MPL-2.0
 *
 * B72-probe: differential scutil --dns probe (CANON Phase 2, networking).
 *
 * Host:  B72-probe hostcheck
 * Guest: B72-probe guest [--check <host golden>]
 *
 * Shared checks (host and guest must agree): the Apple dnsinfo log printer
 * (dnsinfo_logging.h) run over two synthetic dns_config_t values, compared
 * line by line against the committed host golden.
 *
 * Guest-only checks: scutil --dns runs, prints the resolver sections from
 * /etc/resolv.conf, a scoped section and an if_index, dns_configuration_copy
 * agrees with /etc/resolv.conf, and scutil --get/--set round-trips a
 * preferences.plist value.
 *
 * One line per check: "B72-CHECK <name> PASS|FAIL|SKIP <detail>"; printer
 * output is "B72-PRINT <line>" and is part of the golden comparison.
 */
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

#include <CoreFoundation/CoreFoundation.h>
#include <dnsinfo.h>

#define _SCPRIVATE_H 1
void _SC_sockaddr_to_string(const struct sockaddr *address, char *buf, size_t bufLen);

static int g_pass, g_fail, g_skip;

#define MAXCHK 64
static char g_names[MAXCHK][64];
static int g_stats[MAXCHK];
static int g_nchk;

static char g_print[16384];
static size_t g_print_len;

static void
probe_log(int level, const char *fmt, ...)
{
	va_list		ap;
	CFStringRef	f, s;
	CFIndex		max;
	char		*buf;
	int		n;

	(void)level;
	va_start(ap, fmt);
	f = CFStringCreateWithCString(NULL, fmt, kCFStringEncodingUTF8);
	s = CFStringCreateWithFormatAndArguments(NULL, NULL, f, ap);
	va_end(ap);
	if (f != NULL) CFRelease(f);
	if (s == NULL) return;
	max = CFStringGetMaximumSizeForEncoding(CFStringGetLength(s), kCFStringEncodingUTF8) + 1;
	buf = malloc((size_t)max);
	if ((buf != NULL) && CFStringGetCString(s, buf, max, kCFStringEncodingUTF8)) {
		printf("B72-PRINT %s\n", buf);
		n = snprintf(g_print + g_print_len, sizeof(g_print) - g_print_len,
			     "B72-PRINT %s\n", buf);
		if ((n > 0) && ((size_t)n < sizeof(g_print) - g_print_len)) {
			g_print_len += (size_t)n;
		}
	}
	free(buf);
	CFRelease(s);
	return;
}
#define my_log probe_log
#include "dnsinfo_logging.h"

void
_SC_sockaddr_to_string(const struct sockaddr *address, char *buf, size_t bufLen)
{
	memset(buf, 0, bufLen);
	if (address == NULL) {
		snprintf(buf, bufLen, "?");
		return;
	}
	switch (address->sa_family) {
	case AF_INET :
		(void)inet_ntop(AF_INET,
				&((const struct sockaddr_in *)address)->sin_addr,
				buf, (socklen_t)bufLen);
		break;
	case AF_INET6 : {
		const struct sockaddr_in6	*sin6 = (const struct sockaddr_in6 *)address;
		size_t				n;

		(void)inet_ntop(AF_INET6, &sin6->sin6_addr, buf, (socklen_t)bufLen);
		n = strlen(buf);
		if ((sin6->sin6_scope_id != 0) && ((n + IF_NAMESIZE + 1) <= bufLen)) {
			buf[n++] = '%';
			(void)if_indextoname(sin6->sin6_scope_id, &buf[n]);
		}
		break;
	}
	default :
		snprintf(buf, bufLen, "unexpected address family %d", address->sa_family);
		break;
	}
	return;
}

static void
check(const char *name, int ok, const char *fmt, ...)
{
	va_list	ap;
	char	detail[400];

	va_start(ap, fmt);
	vsnprintf(detail, sizeof(detail), fmt, ap);
	va_end(ap);
	printf("B72-CHECK %s %s %s\n", name, ok ? "PASS" : "FAIL", detail);
	if (g_nchk < MAXCHK) {
		snprintf(g_names[g_nchk], sizeof(g_names[0]), "%s", name);
		g_stats[g_nchk++] = ok ? 1 : 0;
	}
	if (ok) g_pass++; else g_fail++;
}

static void
skip(const char *name, const char *why)
{
	printf("B72-CHECK %s SKIP %s\n", name, why);
	if (g_nchk < MAXCHK) {
		snprintf(g_names[g_nchk], sizeof(g_names[0]), "%s", name);
		g_stats[g_nchk++] = 2;
	}
	g_skip++;
}

static int
status_of(const char *name)
{
	int i;

	for (i = 0; i < g_nchk; i++) {
		if (strcmp(g_names[i], name) == 0) return g_stats[i];
	}
	return -1;
}

static struct sockaddr *
make_ns(int family, const char *addr)
{
	struct sockaddr_storage	*ss = calloc(1, sizeof(*ss));

	if (ss == NULL) return NULL;
	if (family == AF_INET) {
		struct sockaddr_in	*sin = (struct sockaddr_in *)ss;

		sin->sin_family = AF_INET;
		sin->sin_len = sizeof(*sin);
		sin->sin_port = htons(53);
		(void)inet_pton(AF_INET, addr, &sin->sin_addr);
	} else {
		struct sockaddr_in6	*sin6 = (struct sockaddr_in6 *)ss;

		sin6->sin6_family = AF_INET6;
		sin6->sin6_len = sizeof(*sin6);
		sin6->sin6_port = htons(53);
		(void)inet_pton(AF_INET6, addr, &sin6->sin6_addr);
	}
	return (struct sockaddr *)ss;
}

static dns_config_t *
make_config(int reachable)
{
	dns_config_t	*c = calloc(1, sizeof(*c));
	dns_resolver_t	*r = calloc(1, sizeof(*r));

	if ((c == NULL) || (r == NULL)) exit(2);
	c->version = DNSINFO_VERSION;
	c->generation = 42;
	c->n_resolver = 1;
	c->resolver = calloc(1, sizeof(dns_resolver_t *));
	c->resolver[0] = r;
	r->n_nameserver = 2;
	r->nameserver = calloc(2, sizeof(struct sockaddr *));
	r->nameserver[0] = make_ns(AF_INET, "192.0.2.53");
	r->nameserver[1] = make_ns(AF_INET6, "2001:db8::53");
	r->n_search = 2;
	r->search = calloc(2, sizeof(char *));
	r->search[0] = strdup("example.test");
	r->search[1] = strdup("sub.example.test");
	r->options = strdup("mdns");
	r->timeout = 5;
	r->search_order = 200000;
	r->flags = DNS_RESOLVER_FLAGS_REQUEST_A_RECORDS;
	if (reachable) {
		r->if_index = 7;
		r->if_name = strdup("en7");
		r->reach_flags = 0x00020002;
	}
	return c;
}

static void
print_config(dns_config_t *config)
{
	int i;

	_dns_configuration_log(config, FALSE, NULL);
	if ((config->n_resolver > 0) && (config->resolver != NULL)) {
		probe_log(6, "%s", "");
		probe_log(6, "%s", "DNS configuration (for scoped queries)");
		for (i = 0; i < config->n_resolver; i++) {
			dns_resolver_t	*r = config->resolver[i];
			uint32_t	flags = r->flags;

			r->flags |= DNS_RESOLVER_FLAGS_SCOPED;
			_dns_resolver_log(config->version, r, i + 1, FALSE, NULL);
			r->flags = flags;
		}
	}
}

static void
free_config(dns_config_t *config)
{
	int i, j;

	for (i = 0; i < config->n_resolver; i++) {
		dns_resolver_t	*r = config->resolver[i];

		free(r->domain);
		for (j = 0; j < r->n_nameserver; j++) free(r->nameserver[j]);
		free(r->nameserver);
		for (j = 0; j < r->n_search; j++) free(r->search[j]);
		free(r->search);
		free(r->options);
		free(r->if_name);
		free(r);
	}
	free(config->resolver);
	free(config);
}

/* Runs argv with stdout captured; returns the exit status or -1 on timeout. */
static int
run_cmd(char *const argv[], char *out, size_t outlen)
{
	int		pipefd[2], status = -1;
	pid_t		pid;
	size_t		used = 0;
	struct timespec	start, now;

	if (pipe(pipefd) != 0) return -1;
	pid = fork();
	if (pid == 0) {
		dup2(pipefd[1], STDOUT_FILENO);
		dup2(pipefd[1], STDERR_FILENO);
		close(pipefd[0]);
		close(pipefd[1]);
		execv(argv[0], argv);
		_exit(127);
	}
	close(pipefd[1]);
	clock_gettime(CLOCK_MONOTONIC, &start);
	for (;;) {
		struct pollfd	p = { pipefd[0], POLLIN, 0 };
		long		elapsed;
		int		pr, n;
		char		buf[512];

		clock_gettime(CLOCK_MONOTONIC, &now);
		elapsed = (now.tv_sec - start.tv_sec) * 1000L +
			  (now.tv_nsec - start.tv_nsec) / 1000000L;
		if (elapsed > 10000) {
			kill(pid, SIGKILL);
			break;
		}
		pr = poll(&p, 1, 100);
		if (pr < 0) break;
		if (pr == 0) continue;
		n = (int)read(pipefd[0], buf, sizeof(buf));
		if (n <= 0) break;
		if (used + (size_t)n < outlen) {
			memcpy(out + used, buf, (size_t)n);
			used += (size_t)n;
		}
	}
	out[used < outlen ? used : outlen - 1] = '\0';
	close(pipefd[0]);
	if (waitpid(pid, &status, 0) < 0) return -1;
	if (WIFEXITED(status)) return WEXITSTATUS(status);
	return -1;
}

static int
read_resolv_nameservers(char ns[][64], int max)
{
	FILE	*f = fopen("/etc/resolv.conf", "r");
	char	line[512];
	int	n = 0;

	if (f == NULL) return 0;
	while ((fgets(line, sizeof(line), f) != NULL) && (n < max)) {
		char	*p = line;

		while ((*p == ' ') || (*p == '\t')) p++;
		if (strncmp(p, "nameserver", 10) != 0) continue;
		p += 10;
		while ((*p == ' ') || (*p == '\t')) p++;
		p[strcspn(p, " \t\r\n")] = '\0';
		if (*p != '\0') snprintf(ns[n++], 64, "%s", p);
	}
	fclose(f);
	return n;
}

static int
output_has(const char *out, const char *needle)
{
	return strstr(out, needle) != NULL;
}

#define PREFS_DIR "/Library/Preferences/SystemConfiguration"
#define PREFS_FILE PREFS_DIR "/preferences.plist"

static int
mkdir_p(const char *path)
{
	char		tmp[512];
	char		*p;
	struct stat	st;

	snprintf(tmp, sizeof(tmp), "%s", path);
	for (p = tmp + 1; *p != '\0'; p++) {
		if (*p != '/') continue;
		*p = '\0';
		if ((stat(tmp, &st) != 0) && (mkdir(tmp, 0755) != 0) && (errno != EEXIST)) return -1;
		*p = '/';
	}
	if ((stat(tmp, &st) != 0) && (mkdir(tmp, 0755) != 0) && (errno != EEXIST)) return -1;
	return 0;
}

/* Creates a minimal preferences.plist when the guest has none, so --get/--set
 * have the same file SCPreferences would use. Returns 1 if created. */
static int
ensure_prefs(void)
{
	CFMutableDictionaryRef	root, sys, sys2;
	CFDataRef		data;
	const UInt8		*buf;
	CFIndex			len;
	int			fd;

	if (access(PREFS_FILE, R_OK) == 0) return 0;
	if (geteuid() != 0) return -1;
	if (mkdir_p(PREFS_DIR) != 0) return -1;
	root = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
					 &kCFTypeDictionaryValueCallBacks);
	sys = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
					&kCFTypeDictionaryValueCallBacks);
	sys2 = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
					 &kCFTypeDictionaryValueCallBacks);
	CFDictionarySetValue(sys, CFSTR("System"), sys2);
	CFDictionarySetValue(root, CFSTR("System"), sys);
	data = CFPropertyListCreateData(NULL, root, kCFPropertyListXMLFormat_v1_0, 0, NULL);
	CFRelease(sys2);
	CFRelease(sys);
	CFRelease(root);
	if (data == NULL) return -1;
	fd = open(PREFS_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) {
		CFRelease(data);
		return -1;
	}
	buf = CFDataGetBytePtr(data);
	len = CFDataGetLength(data);
	if (write(fd, buf, (size_t)len) != len) {
		close(fd);
		CFRelease(data);
		return -1;
	}
	close(fd);
	CFRelease(data);
	return 1;
}

static void
prefs_checks(void)
{
	char	out[512], orig[256] = "";
	int	created, rc;
	char	*argv_get[] = { "/usr/sbin/scutil", "--get", "ComputerName", NULL };
	char	*argv_get_host[] = { "/usr/sbin/scutil", "--get", "HostName", NULL };
	char	*argv_set[] = { "/usr/sbin/scutil", "--set", "HostName", "b72probe", NULL };

	created = ensure_prefs();
	if (created < 0) {
		skip("scutil.get", "no preferences.plist");
		skip("scutil.set", "no preferences.plist");
		return;
	}
	rc = run_cmd(argv_get, out, sizeof(out));
	check("scutil.get", (rc == 0 && out[0] != '\n') ||
	      (rc == 1 && output_has(out, "not set")), "rc=%d", rc);
	rc = run_cmd(argv_get_host, orig, sizeof(orig));
	if (rc != 0) orig[0] = '\0';
	orig[strcspn(orig, "\n")] = '\0';
	if (run_cmd(argv_set, out, sizeof(out)) == 0) {
		char	again[512];

		if ((run_cmd(argv_get_host, again, sizeof(again)) == 0) &&
		    (strcmp(again, "b72probe\n") == 0)) {
			check("scutil.set", 1, "roundtrip");
		} else {
			check("scutil.set", 0, "get after set = %s", again);
		}
		if (orig[0] != '\0') {
			char	*argv_restore[] = { "/usr/sbin/scutil", "--set", "HostName", orig, NULL };

			(void)run_cmd(argv_restore, out, sizeof(out));
		}
	} else {
		check("scutil.set", 0, "set failed");
	}
	if (created == 1) unlink(PREFS_FILE);
}

/* Mirrors what scutil can determine: is there a route to the nameserver
 * (UDP connect) from a local interface address? */
static int
ns_routable(const char *server)
{
	struct sockaddr_in	dst;
	struct sockaddr_storage	local;
	socklen_t		len = sizeof(local);
	int			s, ok;

	memset(&dst, 0, sizeof(dst));
	dst.sin_family = AF_INET;
	dst.sin_port = htons(53);
	if (inet_pton(AF_INET, server, &dst.sin_addr) != 1) return 0;
	s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s < 0) return 0;
	ok = connect(s, (struct sockaddr *)&dst, sizeof(dst)) == 0 &&
	     getsockname(s, (struct sockaddr *)&local, &len) == 0 &&
	     ((struct sockaddr_in *)&local)->sin_addr.s_addr != 0;
	close(s);
	return ok;
}

static void
guest_checks(void)
{
	char	ns[8][64], out[8192];
	int	nns, i, rc, fails = g_fail;
	char	*argv_dns[] = { "/usr/sbin/scutil", "--dns", NULL };

	nns = read_resolv_nameservers(ns, 8);
	rc = run_cmd(argv_dns, out, sizeof(out));
	check("scutil.dns.run", rc == 0 && output_has(out, "DNS configuration"),
	      "rc=%d", rc);
	{
		int found = 1;

		for (i = 0; i < nns; i++) {
			char want[96];

			snprintf(want, sizeof(want), "nameserver[%d] : %s", i, ns[i]);
			if (!output_has(out, want)) found = 0;
		}
		check("scutil.dns.ns", nns > 0 && found, "resolv=%d", nns);
	}
	check("scutil.dns.scoped",
	      output_has(out, "DNS configuration (for scoped queries)") &&
	      output_has(out, "flags    : Scoped, Request A records"),
	      "scoped-section");
	{
		int routable = (nns > 0) && ns_routable(ns[0]);
		int has_if = output_has(out, "if_index : ");

		check("scutil.dns.ifindex", has_if == routable &&
		      output_has(out, "flags    : Request A records"),
		      "routable=%d ifindex=%d", routable, has_if);
	}
	{
		dns_config_t	*c = dns_configuration_copy();
		int		match = 0;

		if ((c != NULL) && (c->n_resolver > 0) && (c->resolver[0]->n_nameserver == nns)) {
			match = 1;
			for (i = 0; i < nns; i++) {
				char	buf[64];

				_SC_sockaddr_to_string(c->resolver[0]->nameserver[i], buf, sizeof(buf));
				if (strcmp(buf, ns[i]) != 0) match = 0;
			}
		}
		check("dnsinfo.ns", match, "copy=%s resolv=%d", c ? "non-NULL" : "NULL", nns);
		if (c != NULL) dns_configuration_free(c);
	}
	if (g_fail != fails) {
		char	*p = out;

		printf("B72-DIAG scutil --dns output follows\n");
		while (*p != '\0') {
			char	*nl = strchr(p, '\n');

			if (nl != NULL) *nl = '\0';
			printf("B72-DIAG %s\n", p);
			if (nl == NULL) break;
			p = nl + 1;
		}
	}
	prefs_checks();
}

int
main(int argc, char **argv)
{
	int	host = (argc > 1) && (strcmp(argv[1], "hostcheck") == 0);
	const char	*golden = NULL;
	int		i;

	for (i = 1; i + 1 < argc; i++) {
		if (strcmp(argv[i], "--check") == 0) golden = argv[i + 1];
	}

	dns_config_t	*reachable = make_config(1);
	dns_config_t	*unreachable = make_config(0);

	print_config(reachable);
	print_config(unreachable);
	free_config(reachable);
	free_config(unreachable);
	check("printer.lines", g_print_len > 0, "bytes=%zu", g_print_len);

	if (host) {
		skip("scutil.dns.run", "hostcheck has no guest scutil");
		skip("scutil.dns.ns", "hostcheck has no guest resolver");
		skip("scutil.dns.scoped", "hostcheck has no guest resolver");
		skip("scutil.dns.ifindex", "hostcheck has no guest resolver");
		skip("dnsinfo.ns", "hostcheck follows configd, not /etc/resolv.conf");
		skip("scutil.get", "hostcheck does not test the guest prefs");
		skip("scutil.set", "hostcheck does not write the host prefs");
	} else {
		guest_checks();
	}

	printf("B72-SUMMARY pass=%d fail=%d skip=%d\n", g_pass, g_fail, g_skip);

	if (golden != NULL) {
		FILE	*f = fopen(golden, "r");
		char	line[1024];
		int	diffs = 0, compared = 0;
		size_t	off = 0;

		if (f == NULL) {
			printf("B72-DIFF golden unreadable %s\n", golden);
			diffs++;
		} else {
			while (fgets(line, sizeof(line), f) != NULL) {
				char	name[64], status[16];

				if (strncmp(line, "B72-PRINT ", 10) == 0) {
					size_t	len = strlen(line);

					compared++;
					if ((off + len > g_print_len) ||
					    (strncmp(g_print + off, line, len) != 0)) {
						printf("B72-DIFF print line %d\n", compared);
						diffs++;
					}
					off += len;
					continue;
				}
				if (sscanf(line, "B72-CHECK %63s %15s", name, status) != 2) continue;
				if (strcmp(status, "PASS") != 0) continue;
				compared++;
				if (status_of(name) != 1) {
					int st = status_of(name);

					printf("B72-DIFF %s host=PASS guest=%s\n", name,
					       st == 0 ? "FAIL" : st == 2 ? "SKIP" : "MISSING");
					diffs++;
				}
			}
			fclose(f);
		}
		printf("B72-GOLDEN %s compared=%d diffs=%d\n",
		       diffs == 0 ? "PASS" : "FAIL", compared, diffs);
		if (diffs != 0) g_fail++;
	}

	printf("B72-GATE %s\n", g_fail == 0 ? "PASS" : "FAIL");
	return g_fail ? 1 : 0;
}
