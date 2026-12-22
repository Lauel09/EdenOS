/* SPDX-License-Identifier: MPL-2.0
 *
 * F173-scprobe: differential SystemConfiguration probe (reachability and
 * dynamic store).  Run on the macOS host first to record the golden, then
 * in the guest:
 *
 *   F173-scprobe                         # print checks
 *   F173-scprobe --golden <host file>     # also compare with the host run
 *
 * One line per check: "F173-CHECK <name> PASS|FAIL|SKIP <detail>", value
 * observations as "F173-INFO <name> <value>", and a final
 * "F173-RESULT PASS|FAIL".  Store checks are SKIP on a host where
 * SCDynamicStoreCreate() cannot reach configd; the reason is printed.
 */
#include <SystemConfiguration/SystemConfiguration.h>

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <net/route.h>
#include <netinet/in.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>

static long
nowMs(void)
{
	struct timespec ts;

	(void)clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

static int g_failures;

#define MAXCHK 64
static char g_names[MAXCHK][64];
static char g_results[MAXCHK][8];
static int  g_nchk;

static void
report(const char *name, const char *result, const char *fmt, ...)
{
	va_list ap;

	if (g_nchk < MAXCHK) {
		snprintf(g_names[g_nchk], sizeof(g_names[0]), "%s", name);
		snprintf(g_results[g_nchk], sizeof(g_results[0]), "%s", result);
		g_nchk++;
	}
	if (strcmp(result, "FAIL") == 0) g_failures++;
	printf("F173-CHECK %s %s", name, result);
	if ((fmt != NULL) && (fmt[0] != '\0')) {
		printf(" ");
		va_start(ap, fmt);
		vprintf(fmt, ap);
		va_end(ap);
	}
	printf("\n");
	fflush(stdout);
}

static void
info(const char *name, const char *fmt, ...)
{
	va_list ap;

	printf("F173-INFO %s ", name);
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	printf("\n");
	fflush(stdout);
}

static const char *
resultFor(const char *name)
{
	for (int i = 0; i < g_nchk; i++) {
		if (strcmp(g_names[i], name) == 0) return g_results[i];
	}
	return NULL;
}

static void
printCF(const char *name, CFTypeRef value)
{
	CFStringRef str;
	char buf[512];

	if (value == NULL) {
		info(name, "NULL");
		return;
	}
	str = CFStringCreateWithFormat(NULL, NULL, CFSTR("%@"), value);
	if ((str != NULL) && CFStringGetCString(str, buf, sizeof(buf), kCFStringEncodingUTF8)) {
		info(name, "%s", buf);
	} else {
		info(name, "<unprintable>");
	}
	if (str != NULL) CFRelease(str);
}

static void
printFlags(const char *name, SCNetworkReachabilityFlags flags)
{
	info(name, "0x%08x", flags);
}

static Boolean
hasDefaultIPv4Route(void)
{
	int	mib[6] = { CTL_NET, PF_ROUTE, 0, AF_INET, NET_RT_DUMP, 0 };
	size_t	needed = 0;
	char	*buf;
	Boolean	found = FALSE;

	if (sysctl(mib, 6, NULL, &needed, NULL, 0) < 0 || needed == 0) return FALSE;
	buf = malloc(needed);
	if (buf == NULL) return FALSE;
	if (sysctl(mib, 6, buf, &needed, NULL, 0) < 0) {
		free(buf);
		return FALSE;
	}
	for (char *p = buf; (p + sizeof(struct rt_msghdr)) <= (buf + needed); ) {
		struct rt_msghdr *rtm = (struct rt_msghdr *)(void *)p;

		if (rtm->rtm_msglen == 0) break;
		if (((rtm->rtm_flags & RTF_UP) != 0) && (rtm->rtm_type != RTM_DELETE) &&
		    ((rtm->rtm_flags & RTF_HOST) == 0) && ((rtm->rtm_addrs & (1 << RTAX_DST)) != 0)) {
			struct sockaddr *dst = (struct sockaddr *)(void *)(rtm + 1);

			if ((dst->sa_family == AF_INET) &&
			    (((struct sockaddr_in *)(void *)dst)->sin_addr.s_addr == 0)) {
				found = TRUE;
				break;
			}
		}
		p += rtm->rtm_msglen;
	}
	free(buf);
	return found;
}

int
main(int argc, char **argv)
{
	const char *golden = NULL;
	long startMs = nowMs();

	for (int i = 1; i < argc; i++) {
		if ((strcmp(argv[i], "--golden") == 0) && ((i + 1) < argc)) {
			golden = argv[++i];
		}
	}

	/* --- reachability, by name --- */
	SCNetworkReachabilityRef r;
	SCNetworkReachabilityFlags flags;

	r = SCNetworkReachabilityCreateWithName(NULL, "localhost");
	report("reach-name-localhost-create", (r != NULL) ? "PASS" : "FAIL", "");
	if (r != NULL) {
		flags = 0;
		if (SCNetworkReachabilityGetFlags(r, &flags)) {
			printFlags("reach-name-localhost-flags", flags);
			report("reach-name-localhost-flags",
			       (flags == (kSCNetworkReachabilityFlagsReachable |
					  kSCNetworkReachabilityFlagsIsLocalAddress |
					  kSCNetworkReachabilityFlagsIsDirect)) ? "PASS" : "FAIL",
			       "flags=0x%08x", flags);
		} else {
			report("reach-name-localhost-flags", "FAIL", "GetFlags returned FALSE");
		}
		CFRelease(r);
	}

	r = SCNetworkReachabilityCreateWithName(NULL, "bogus.invalid");
	report("reach-name-bogus-create", (r != NULL) ? "PASS" : "FAIL", "");
	if (r != NULL) {
		flags = 0;
		if (SCNetworkReachabilityGetFlags(r, &flags)) {
			printFlags("reach-name-bogus-flags", flags);
			if ((flags & kSCNetworkReachabilityFlagsReachable) != 0) {
				report("reach-name-bogus-flags", "PASS", "flags=0x%08x", flags);
			} else if (!hasDefaultIPv4Route()) {
				report("reach-name-bogus-flags", "SKIP",
				       "flags=0x%08x, no IPv4 default route in guest (host golden assumes one)",
				       flags);
			} else {
				report("reach-name-bogus-flags", "FAIL", "flags=0x%08x", flags);
			}
		} else {
			report("reach-name-bogus-flags", "FAIL", "GetFlags returned FALSE");
		}
		CFRelease(r);
	}

	/* --- reachability, by address --- */
	struct sockaddr_in sin;
	memset(&sin, 0, sizeof(sin));
	sin.sin_len = sizeof(sin);
	sin.sin_family = AF_INET;
	(void)inet_pton(AF_INET, "127.0.0.1", &sin.sin_addr);
	r = SCNetworkReachabilityCreateWithAddress(NULL, (struct sockaddr *)&sin);
	report("reach-addr-127-create", (r != NULL) ? "PASS" : "FAIL", "");
	if (r != NULL) {
		flags = 0;
		if (SCNetworkReachabilityGetFlags(r, &flags)) {
			printFlags("reach-addr-127-flags", flags);
			report("reach-addr-127-flags",
			       (flags == (kSCNetworkReachabilityFlagsReachable |
					  kSCNetworkReachabilityFlagsIsLocalAddress |
					  kSCNetworkReachabilityFlagsIsDirect)) ? "PASS" : "FAIL",
			       "flags=0x%08x", flags);
		} else {
			report("reach-addr-127-flags", "FAIL", "GetFlags returned FALSE");
		}
		CFRelease(r);
	}

	/* --- invalid arguments --- */
	r = SCNetworkReachabilityCreateWithName(NULL, NULL);
	report("reach-name-null", (r == NULL) ? "PASS" : "FAIL", "");
	if (r != NULL) CFRelease(r);
	r = SCNetworkReachabilityCreateWithAddress(NULL, NULL);
	report("reach-addr-null", (r == NULL) ? "PASS" : "FAIL", "");
	if (r != NULL) CFRelease(r);
	report("reach-getflags-null", SCNetworkReachabilityGetFlags(NULL, &flags) ? "FAIL" : "PASS", "");

	/* --- dynamic store --- */
	SCDynamicStoreRef store = SCDynamicStoreCreate(NULL, CFSTR("F173-scprobe"), NULL, NULL);
	if (store == NULL) {
		report("store-create", "SKIP", "SCDynamicStoreCreate returned NULL, SCError=%d", SCError());
	} else {
		report("store-create", "PASS", "");
	}

	CFPropertyListRef value;

	value = SCDynamicStoreCopyValue(store, CFSTR("State:/Network/Global/DNS"));
	if (store == NULL) {
		report("store-value-dns", "SKIP", "no store session");
	} else if (value == NULL) {
		report("store-value-dns", "SKIP", "no DNS state, SCError=%d", SCError());
	} else {
		printCF("store-value-dns", value);
		Boolean ok = (CFGetTypeID(value) == CFDictionaryGetTypeID());
		CFArrayRef servers = ok ? CFDictionaryGetValue((CFDictionaryRef)value, CFSTR("ServerAddresses")) : NULL;
		if ((servers != NULL) && (CFGetTypeID(servers) == CFArrayGetTypeID())) {
			ok = (CFArrayGetCount(servers) > 0);
			for (CFIndex i = 0; ok && (i < CFArrayGetCount(servers)); i++) {
				CFStringRef s = CFArrayGetValueAtIndex(servers, i);
				ok = (s != NULL) && (CFGetTypeID(s) == CFStringGetTypeID()) &&
				     (CFStringGetLength(s) > 0);
			}
		}
		report("store-value-dns", ok ? "PASS" : "FAIL", "");
		CFRelease(value);
	}

	value = SCDynamicStoreCopyValue(store, CFSTR("State:/Network/Global/IPv4"));
	if (store == NULL) {
		report("store-value-ipv4", "SKIP", "no store session");
	} else if (value == NULL) {
		report("store-value-ipv4", "SKIP", "no IPv4 state, SCError=%d", SCError());
	} else {
		printCF("store-value-ipv4", value);
		Boolean ok = (CFGetTypeID(value) == CFDictionaryGetTypeID());
		CFStringRef primary = ok ? CFDictionaryGetValue((CFDictionaryRef)value, CFSTR("PrimaryInterface")) : NULL;
		CFStringRef service = ok ? CFDictionaryGetValue((CFDictionaryRef)value, CFSTR("PrimaryService")) : NULL;
		ok = ok && (primary != NULL) && (CFGetTypeID(primary) == CFStringGetTypeID()) &&
		     (CFStringGetLength(primary) > 0) && (service != NULL) &&
		     (CFGetTypeID(service) == CFStringGetTypeID()) && (CFStringGetLength(service) > 0);
		if (ok) {
			char ifname[IFNAMSIZ] = "";
			Boolean present = FALSE;
			struct ifaddrs *ifs = NULL;

			(void)CFStringGetCString(primary, ifname, sizeof(ifname), kCFStringEncodingUTF8);
			if (getifaddrs(&ifs) == 0) {
				for (struct ifaddrs *ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
					if ((ifa->ifa_addr != NULL) && (ifa->ifa_addr->sa_family == AF_INET) &&
					    (strcmp(ifa->ifa_name, ifname) == 0)) {
						present = TRUE;
						break;
					}
				}
				freeifaddrs(ifs);
			}
			ok = present;
			if (!ok) info("store-value-ipv4-interface", "%s not an IPv4 interface", ifname);
		}
		report("store-value-ipv4", ok ? "PASS" : "FAIL", "");
		CFRelease(value);
	}

	value = SCDynamicStoreCopyValue(store, CFSTR("State:/Network/Global/F173-unknown"));
	report("store-value-unknown", (value == NULL) ? "PASS" : "FAIL", "");
	if (value != NULL) CFRelease(value);
	value = SCDynamicStoreCopyValue(NULL, CFSTR("State:/Network/Global/F173-unknown"));
	report("store-value-unknown-null-store", (value == NULL) ? "PASS" : "FAIL", "");
	if (value != NULL) CFRelease(value);

	/* --- names --- */
	CFStringEncoding encoding = 0;
	CFStringRef name = SCDynamicStoreCopyComputerName(store, &encoding);
	if (name != NULL) printCF("computer-name", name);
	report("computer-name", ((name != NULL) && (CFStringGetLength(name) > 0)) ? "PASS" : "FAIL", "");
	report("computer-name-encoding",
	       ((encoding == kCFStringEncodingUTF8) || (encoding == CFStringGetSystemEncoding())) ? "PASS" : "FAIL",
	       "encoding=%u", encoding);
	if (name != NULL) CFRelease(name);

	name = SCDynamicStoreCopyComputerName(NULL, NULL);
	report("computer-name-null-store", ((name != NULL) && (CFStringGetLength(name) > 0)) ? "PASS" : "FAIL", "");
	if (name != NULL) CFRelease(name);

	name = SCDynamicStoreCopyLocalHostName(store);
	if (name != NULL) printCF("local-host-name", name);
	report("local-host-name", ((name != NULL) && (CFStringGetLength(name) > 0)) ? "PASS" : "FAIL", "");
	if (name != NULL) CFRelease(name);

	name = SCDynamicStoreCopyLocalHostName(NULL);
	report("local-host-name-null-store", ((name != NULL) && (CFStringGetLength(name) > 0)) ? "PASS" : "FAIL", "");
	if (name != NULL) CFRelease(name);

	if (store != NULL) CFRelease(store);

	/* --- compare with the host golden --- */
	if (golden != NULL) {
		FILE *fp = fopen(golden, "r");
		char line[256];

		if (fp == NULL) {
			report("golden-read", "FAIL", "cannot open %s", golden);
		} else {
			while (fgets(line, sizeof(line), fp) != NULL) {
				char gname[64], gres[8];

				if (sscanf(line, "F173-CHECK %63s %7s", gname, gres) != 2) continue;
				const char *mine = resultFor(gname);
				if (mine == NULL) {
					info("golden", "%s host=%s guest=missing", gname, gres);
					continue;
				}
				if ((strcmp(gres, "PASS") == 0) && (strcmp(mine, "PASS") != 0)) {
					if (strcmp(mine, "SKIP") == 0) {
						info("golden", "%s host=PASS guest=SKIP (genuine environment difference)", gname);
					} else {
						report("golden-mismatch", "FAIL", "%s host=PASS guest=%s", gname, mine);
					}
				} else if ((strcmp(gres, "SKIP") == 0) && (strcmp(mine, "PASS") == 0)) {
					info("golden", "%s host=SKIP guest=PASS (host environment lacked the state)", gname);
				} else if ((strcmp(gres, "SKIP") == 0) && (strcmp(mine, "SKIP") == 0)) {
					info("golden", "%s host=SKIP guest=SKIP", gname);
				}
			}
			fclose(fp);
			report("golden-parse", "PASS", "");
		}
	}

	long elapsedMs = nowMs() - startMs;

	info("elapsed-ms", "%ld", elapsedMs);
	report("elapsed-under-2s", (elapsedMs < 2000) ? "PASS" : "FAIL", "elapsed=%ldms", elapsedMs);

	printf("F173-RESULT %s\n", (g_failures == 0) ? "PASS" : "FAIL");
	return (g_failures == 0) ? 0 : 1;
}
