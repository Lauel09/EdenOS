/* SPDX-License-Identifier: MPL-2.0
 *
 * EdenSC: a self-contained subset of SystemConfiguration for ravynOS.
 *
 * Implements the APIs needed by unmodified macOS binaries that link
 * -framework SystemConfiguration and only use reachability and a few
 * dynamic-store lookups.  Values are computed from live system state
 * (getaddrinfo, getifaddrs, the routing table, /etc/resolv.conf,
 * gethostname) instead of talking to configd; SysApps/configd computes
 * the same State:/Network/Global values from the same sources.
 *
 * Semantics and NULL/error behaviour follow the Apple headers and the
 * observed behaviour of macOS (tools/tests/F173-scprobe.c).
 */

#include <SystemConfiguration/SystemConfiguration.h>

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <net/route.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#pragma mark -
#pragma mark SCError

static pthread_once_t	errorOnce = PTHREAD_ONCE_INIT;
static pthread_key_t	errorKey;

static void
errorKeyInit(void)
{
	(void)pthread_key_create(&errorKey, NULL);
	return;
}

static void
errorSet(int error)
{
	(void)pthread_once(&errorOnce, errorKeyInit);
	(void)pthread_setspecific(errorKey, (void *)(intptr_t)error);
	return;
}

int
SCError(void)
{
	int	error = 0;

	(void)pthread_once(&errorOnce, errorKeyInit);
	error = (int)(intptr_t)pthread_getspecific(errorKey);
	return error;
}

const char *
SCErrorString(int status)
{
	switch (status) {
	case kSCStatusOK :				return "Success";
	case kSCStatusFailed :				return "Non-specific failure";
	case kSCStatusInvalidArgument :			return "Invalid argument";
	case kSCStatusAccessError :			return "Permission denied";
	case kSCStatusNoKey :				return "No such key";
	case kSCStatusKeyExists :			return "Key already exists";
	case kSCStatusLocked :				return "Lock already held";
	case kSCStatusNeedLock :			return "Lock required";
	case kSCStatusNoStoreSession :			return "Configuration daemon session not active";
	case kSCStatusNoStoreServer :			return "Configuration daemon not available";
	case kSCStatusNotifierActive :			return "Notifier is active";
	case kSCStatusNoPrefsSession :			return "Preferences session not active";
	case kSCStatusPrefsBusy :			return "Preferences update in progress";
	case kSCStatusNoConfigFile :			return "Configuration file not found";
	case kSCStatusNoLink :				return "No such link";
	case kSCStatusStale :				return "Stale object";
	case kSCStatusMaxLink :				return "Maximum link count exceeded";
	case kSCStatusReachabilityUnknown :		return "Reachability unknown";
	default :					return "Unknown error";
	}
}

#pragma mark -
#pragma mark CF wrappers

/*
 * The public refs are CF objects to their callers (CFRetain/CFRelease), but
 * registering a private CF type needs CoreFoundation internals.  A mutable
 * CFString for the store and a CFDictionary for the reachability target are
 * real CF objects, so the casts keep that contract with public API only.
 */

static CFMutableStringRef
storeToken(SCDynamicStoreRef store)
{
	return (CFMutableStringRef)(void *)store;
}

static CFMutableDictionaryRef
reachToken(SCNetworkReachabilityRef target)
{
	return (CFMutableDictionaryRef)(void *)target;
}

#pragma mark -
#pragma mark Routing / interface state

static Boolean
isLoopbackAddress(const struct sockaddr *sa)
{
	if (sa == NULL) return FALSE;

	if (sa->sa_family == AF_INET) {
		const struct sockaddr_in *sin = (const struct sockaddr_in *)(const void *)sa;
		return (ntohl(sin->sin_addr.s_addr) >> 24) == 127;
	}
	if (sa->sa_family == AF_INET6) {
		const struct sockaddr_in6 *sin6 = (const struct sockaddr_in6 *)(const void *)sa;
		return IN6_IS_ADDR_LOOPBACK(&sin6->sin6_addr);
	}
	return FALSE;
}

static Boolean
sameAddress(const struct sockaddr *a, const struct sockaddr *b)
{
	if ((a == NULL) || (b == NULL) || (a->sa_family != b->sa_family)) return FALSE;

	if (a->sa_family == AF_INET) {
		const struct sockaddr_in *x = (const struct sockaddr_in *)(const void *)a;
		const struct sockaddr_in *y = (const struct sockaddr_in *)(const void *)b;
		return x->sin_addr.s_addr == y->sin_addr.s_addr;
	}
	if (a->sa_family == AF_INET6) {
		const struct sockaddr_in6 *x = (const struct sockaddr_in6 *)(const void *)a;
		const struct sockaddr_in6 *y = (const struct sockaddr_in6 *)(const void *)b;
		return IN6_ARE_ADDR_EQUAL(&x->sin6_addr, &y->sin6_addr);
	}
	return FALSE;
}

static Boolean
onLinkAddress(const struct sockaddr *dest, struct ifaddrs *ifs)
{
	for (struct ifaddrs *ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
		const struct sockaddr *addr = ifa->ifa_addr;
		const struct sockaddr *mask = ifa->ifa_netmask;

		if ((addr == NULL) || (mask == NULL) || (addr->sa_family != dest->sa_family)) continue;
		if ((ifa->ifa_flags & IFF_UP) == 0) continue;

		if (dest->sa_family == AF_INET) {
			const struct sockaddr_in *a = (const struct sockaddr_in *)(const void *)addr;
			const struct sockaddr_in *m = (const struct sockaddr_in *)(const void *)mask;
			const struct sockaddr_in *d = (const struct sockaddr_in *)(const void *)dest;
			if ((d->sin_addr.s_addr & m->sin_addr.s_addr) ==
			    (a->sin_addr.s_addr & m->sin_addr.s_addr)) {
				return TRUE;
			}
		} else if (dest->sa_family == AF_INET6) {
			const struct sockaddr_in6 *a = (const struct sockaddr_in6 *)(const void *)addr;
			const struct sockaddr_in6 *m = (const struct sockaddr_in6 *)(const void *)mask;
			const struct sockaddr_in6 *d = (const struct sockaddr_in6 *)(const void *)dest;
			Boolean match = TRUE;

			for (int i = 0; i < 16; i++) {
				if ((d->sin6_addr.s6_addr[i] & m->sin6_addr.s6_addr[i]) !=
				    (a->sin6_addr.s6_addr[i] & m->sin6_addr.s6_addr[i])) {
					match = FALSE;
					break;
				}
			}
			if (match) return TRUE;
		}
	}
	return FALSE;
}

#define ROUNDUP(a) ((a) > 0 ? (1 + (((a) - 1) | (sizeof(uint32_t) - 1))) : sizeof(uint32_t))

/*
 * Walk the routing table.  Returns TRUE when a default route exists; also
 * reports its interface and gateway when the caller asks.
 */
static Boolean
defaultRoute(int family, char *ifname, size_t ifnameLen, void *gateway, size_t gatewayLen)
{
	int	mib[6] = { CTL_NET, PF_ROUTE, 0, family, NET_RT_DUMP, 0 };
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
		struct rt_msghdr	*rtm = (struct rt_msghdr *)(void *)p;
		struct sockaddr		*dst = NULL;
		struct sockaddr		*gw = NULL;

		if (rtm->rtm_msglen == 0) break;
		if (((rtm->rtm_flags & RTF_UP) != 0) &&
		    (rtm->rtm_type != RTM_DELETE) &&
		    ((rtm->rtm_flags & RTF_HOST) == 0)) {
			struct sockaddr *sa = (struct sockaddr *)(void *)(rtm + 1);

			for (int i = 0; i < RTAX_MAX; i++) {
				if ((rtm->rtm_addrs & (1 << i)) == 0) continue;
				if (i == RTAX_DST) dst = sa;
				if (i == RTAX_GATEWAY) gw = sa;
				sa = (struct sockaddr *)(void *)((char *)sa + ROUNDUP(sa->sa_len));
			}

			if ((dst != NULL) && (dst->sa_family == family)) {
				Boolean isDefault = FALSE;

				if (family == AF_INET) {
					isDefault = (((struct sockaddr_in *)(void *)dst)->sin_addr.s_addr == 0);
				} else if (family == AF_INET6) {
					isDefault = IN6_IS_ADDR_UNSPECIFIED(&((struct sockaddr_in6 *)(void *)dst)->sin6_addr);
				}
				if (isDefault && ((rtm->rtm_flags & RTF_GATEWAY) || (rtm->rtm_index != 0))) {
					found = TRUE;
					if (ifname != NULL) {
						(void)if_indextoname(rtm->rtm_index, ifname);
					}
					if ((gateway != NULL) && (gw != NULL) && (gw->sa_family == family)) {
						if (family == AF_INET) {
							memcpy(gateway, &((struct sockaddr_in *)(void *)gw)->sin_addr,
							       (gatewayLen < sizeof(struct in_addr)) ? gatewayLen : sizeof(struct in_addr));
						}
					}
					break;
				}
			}
		}
		p += rtm->rtm_msglen;
	}
	free(buf);
	return found;
}

#pragma mark -
#pragma mark SCNetworkReachability

#define REACH_KIND	CFSTR("kind")
#define REACH_NAME	CFSTR("name")
#define REACH_ADDR	CFSTR("addr")
#define REACH_LEN	CFSTR("len")

enum {
	reachKindName = 0,
	reachKindAddress = 1
};

struct resolveJob {
	pthread_mutex_t	lock;
	pthread_cond_t	cond;
	char		name[256];
	struct addrinfo	*res;
	int		rc;
	Boolean		done;
	Boolean		abandoned;
};

static void *
resolveThread(void *arg)
{
	struct resolveJob	*job = (struct resolveJob *)arg;
	struct addrinfo		*res = NULL;
	int			rc = getaddrinfo(job->name, NULL, NULL, &res);

	pthread_mutex_lock(&job->lock);
	if (job->abandoned) {
		pthread_mutex_unlock(&job->lock);
		if (res != NULL) freeaddrinfo(res);
		pthread_mutex_destroy(&job->lock);
		pthread_cond_destroy(&job->cond);
		free(job);
		return NULL;
	}
	job->res = res;
	job->rc = rc;
	job->done = TRUE;
	pthread_cond_signal(&job->cond);
	pthread_mutex_unlock(&job->lock);
	return NULL;
}

/*
 * Reachability must not block on a slow resolver: a name server that
 * cannot be reached costs getaddrinfo about a minute.  The lookup runs in
 * a helper thread and the caller gives up after timeoutMs.
 */
static int
resolveBounded(const char *name, int timeoutMs, struct addrinfo **res)
{
	struct resolveJob	*job;
	struct timespec		deadline;
	pthread_t		thread;
	int			rc = EAI_AGAIN;

	*res = NULL;
	job = calloc(1, sizeof(*job));
	if (job == NULL) return EAI_MEMORY;
	pthread_mutex_init(&job->lock, NULL);
	pthread_cond_init(&job->cond, NULL);
	snprintf(job->name, sizeof(job->name), "%s", name);
	if (pthread_create(&thread, NULL, resolveThread, job) != 0) {
		pthread_mutex_destroy(&job->lock);
		pthread_cond_destroy(&job->cond);
		free(job);
		return EAI_FAIL;
	}
	clock_gettime(CLOCK_REALTIME, &deadline);
	deadline.tv_sec += timeoutMs / 1000;
	deadline.tv_nsec += (long)(timeoutMs % 1000) * 1000000L;
	if (deadline.tv_nsec >= 1000000000L) {
		deadline.tv_sec++;
		deadline.tv_nsec -= 1000000000L;
	}
	pthread_mutex_lock(&job->lock);
	while (!job->done) {
		if (pthread_cond_timedwait(&job->cond, &job->lock, &deadline) == ETIMEDOUT) break;
	}
	if (job->done) {
		rc = job->rc;
		*res = job->res;
		pthread_mutex_unlock(&job->lock);
		pthread_join(thread, NULL);
		pthread_mutex_destroy(&job->lock);
		pthread_cond_destroy(&job->cond);
		free(job);
	} else {
		job->abandoned = TRUE;
		pthread_mutex_unlock(&job->lock);
	}
	return rc;
}

SCNetworkReachabilityRef
SCNetworkReachabilityCreateWithName(CFAllocatorRef allocator, const char *nodename)
{
	CFMutableDictionaryRef	dict;
	CFStringRef		name;
	CFNumberRef		kind;
	int			k = reachKindName;

	if (nodename == NULL) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}
	name = CFStringCreateWithCString(allocator, nodename, kCFStringEncodingUTF8);
	if (name == NULL) {
		errorSet(kSCStatusFailed);
		return NULL;
	}
	dict = CFDictionaryCreateMutable(allocator, 0,
					 &kCFTypeDictionaryKeyCallBacks,
					 &kCFTypeDictionaryValueCallBacks);
	if (dict == NULL) {
		CFRelease(name);
		errorSet(kSCStatusFailed);
		return NULL;
	}
	kind = CFNumberCreate(allocator, kCFNumberIntType, &k);
	CFDictionarySetValue(dict, REACH_KIND, kind);
	CFDictionarySetValue(dict, REACH_NAME, name);
	CFRelease(kind);
	CFRelease(name);
	errorSet(kSCStatusOK);
	return (SCNetworkReachabilityRef)(void *)dict;
}

SCNetworkReachabilityRef
SCNetworkReachabilityCreateWithAddress(CFAllocatorRef allocator, const struct sockaddr *address)
{
	CFMutableDictionaryRef	dict;
	CFDataRef		data;
	CFNumberRef		kind, len;
	int			k = reachKindAddress;
	int			addrLen;

	if ((address == NULL) ||
	    ((address->sa_family != AF_INET) && (address->sa_family != AF_INET6))) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}
	addrLen = (address->sa_family == AF_INET) ? (int)sizeof(struct sockaddr_in) : (int)sizeof(struct sockaddr_in6);
	data = CFDataCreate(allocator, (const UInt8 *)address, addrLen);
	if (data == NULL) {
		errorSet(kSCStatusFailed);
		return NULL;
	}
	dict = CFDictionaryCreateMutable(allocator, 0,
					 &kCFTypeDictionaryKeyCallBacks,
					 &kCFTypeDictionaryValueCallBacks);
	if (dict == NULL) {
		CFRelease(data);
		errorSet(kSCStatusFailed);
		return NULL;
	}
	kind = CFNumberCreate(allocator, kCFNumberIntType, &k);
	len = CFNumberCreate(allocator, kCFNumberIntType, &addrLen);
	CFDictionarySetValue(dict, REACH_KIND, kind);
	CFDictionarySetValue(dict, REACH_ADDR, data);
	CFDictionarySetValue(dict, REACH_LEN, len);
	CFRelease(kind);
	CFRelease(len);
	CFRelease(data);
	errorSet(kSCStatusOK);
	return (SCNetworkReachabilityRef)(void *)dict;
}

static SCNetworkReachabilityFlags
flagsForAddress(const struct sockaddr *address)
{
	struct ifaddrs	*ifs = NULL;
	SCNetworkReachabilityFlags flags = 0;
	Boolean		isLocal = FALSE;

	if (isLoopbackAddress(address)) {
		return (kSCNetworkReachabilityFlagsReachable |
			kSCNetworkReachabilityFlagsIsLocalAddress |
			kSCNetworkReachabilityFlagsIsDirect);
	}
	if (getifaddrs(&ifs) == 0) {
		for (struct ifaddrs *ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
			if ((ifa->ifa_addr != NULL) && sameAddress(address, ifa->ifa_addr)) {
				isLocal = TRUE;
				break;
			}
		}
	}
	if (isLocal) {
		flags = (kSCNetworkReachabilityFlagsReachable |
			 kSCNetworkReachabilityFlagsIsLocalAddress |
			 kSCNetworkReachabilityFlagsIsDirect);
	} else if (onLinkAddress(address, ifs)) {
		flags = (kSCNetworkReachabilityFlagsReachable |
			 kSCNetworkReachabilityFlagsIsDirect);
	} else if (defaultRoute(address->sa_family, NULL, 0, NULL, 0)) {
		flags = kSCNetworkReachabilityFlagsReachable;
	} else {
		Boolean haveInterface = FALSE;

		for (struct ifaddrs *ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
			if ((ifa->ifa_addr == NULL) || ((ifa->ifa_flags & IFF_UP) == 0) ||
			    ((ifa->ifa_flags & IFF_LOOPBACK) != 0)) continue;
			haveInterface = TRUE;
			break;
		}
		if (haveInterface) {
			flags = (kSCNetworkReachabilityFlagsReachable |
				 kSCNetworkReachabilityFlagsConnectionRequired |
				 kSCNetworkReachabilityFlagsTransientConnection);
		}
	}
	if (ifs != NULL) freeifaddrs(ifs);
	return flags;
}

Boolean
SCNetworkReachabilityGetFlags(SCNetworkReachabilityRef target, SCNetworkReachabilityFlags *flags)
{
	CFDictionaryRef		dict;
	CFNumberRef		num;
	CFStringRef		name = NULL;
	CFDataRef		data = NULL;
	int			kind = -1;
	SCNetworkReachabilityFlags	value = 0;

	if ((target == NULL) || (flags == NULL)) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	dict = reachToken(target);
	num = CFDictionaryGetValue(dict, REACH_KIND);
	if ((num == NULL) || !CFNumberGetValue(num, kCFNumberIntType, &kind)) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	if (kind == reachKindAddress) {
		data = CFDictionaryGetValue(dict, REACH_ADDR);
		if (data != NULL) {
			struct sockaddr_storage	ss;
			CFIndex			len = CFDataGetLength(data);

			if ((len > 0) && ((size_t)len <= sizeof(ss))) {
				memcpy(&ss, CFDataGetBytePtr(data), (size_t)len);
				value = flagsForAddress((const struct sockaddr *)&ss);
			}
		}
	} else {
		name = CFDictionaryGetValue(dict, REACH_NAME);
		if (name != NULL) {
			char		nodename[256];
			struct addrinfo	*res = NULL;

			if (CFStringGetCString(name, nodename, sizeof(nodename), kCFStringEncodingUTF8)) {
				if ((resolveBounded(nodename, 250, &res) == 0) && (res != NULL)) {
					value = flagsForAddress(res->ai_addr);
					freeaddrinfo(res);
				} else {
					/* Unscheduled reachability is optimistic when a
					 * default route exists (SCNetworkReachability.h). */
					value = defaultRoute(AF_INET, NULL, 0, NULL, 0)
						? kSCNetworkReachabilityFlagsReachable : 0;
				}
			}
		}
	}
	*flags = value;
	errorSet(kSCStatusOK);
	return TRUE;
}

#pragma mark -
#pragma mark SCDynamicStore

SCDynamicStoreRef
SCDynamicStoreCreate(CFAllocatorRef allocator,
		     CFStringRef name,
		     SCDynamicStoreCallBack callout,
		     SCDynamicStoreContext *context)
{
	CFMutableStringRef	store;

	(void)callout;
	(void)context;
	if (name == NULL) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}
	store = CFStringCreateMutable(allocator, 0);
	if (store == NULL) {
		errorSet(kSCStatusFailed);
		return NULL;
	}
	CFStringAppend(store, name);
	errorSet(kSCStatusOK);
	return (SCDynamicStoreRef)(void *)store;
}

static CFDictionaryRef
copyDNS(void)
{
	FILE			*fp;
	CFMutableArrayRef	servers, domains;
	CFMutableDictionaryRef	dict;

	fp = fopen("/etc/resolv.conf", "r");
	if (fp == NULL) return NULL;

	servers = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
	domains = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
	if ((servers == NULL) || (domains == NULL)) {
		if (servers != NULL) CFRelease(servers);
		if (domains != NULL) CFRelease(domains);
		fclose(fp);
		return NULL;
	}

	char line[512];
	while (fgets(line, sizeof(line), fp) != NULL) {
		char keyword[32], value[256];
		CFStringRef str;

		if (sscanf(line, "%31s %255s", keyword, value) != 2) continue;
		if (strcmp(keyword, "nameserver") == 0) {
			str = CFStringCreateWithCString(NULL, value, kCFStringEncodingUTF8);
			if (str != NULL) {
				CFArrayAppendValue(servers, str);
				CFRelease(str);
			}
		} else if ((strcmp(keyword, "search") == 0) || (strcmp(keyword, "domain") == 0)) {
			str = CFStringCreateWithCString(NULL, value, kCFStringEncodingUTF8);
			if (str != NULL) {
				CFArrayAppendValue(domains, str);
				CFRelease(str);
			}
		}
	}
	fclose(fp);

	dict = CFDictionaryCreateMutable(NULL, 0,
					 &kCFTypeDictionaryKeyCallBacks,
					 &kCFTypeDictionaryValueCallBacks);
	if (CFArrayGetCount(servers) > 0) {
		CFDictionarySetValue(dict, CFSTR("ServerAddresses"), servers);
	}
	if (CFArrayGetCount(domains) > 0) {
		CFDictionarySetValue(dict, CFSTR("SearchDomains"), domains);
	}
	CFRelease(servers);
	CFRelease(domains);
	if (CFDictionaryGetCount(dict) == 0) {
		CFRelease(dict);
		return NULL;
	}
	return dict;
}

static CFDictionaryRef
copyGlobalIPv4(void)
{
	struct ifaddrs		*ifs = NULL;
	char			ifname[IFNAMSIZ] = "";
	CFMutableDictionaryRef	dict;
	CFStringRef		str;

	if (!defaultRoute(AF_INET, ifname, sizeof(ifname), NULL, 0)) {
		/* No default route: fall back to the first configured IPv4
		 * interface so the key still describes the usable primary. */
		if (getifaddrs(&ifs) == 0) {
			for (struct ifaddrs *ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
				if ((ifa->ifa_addr == NULL) || (ifa->ifa_addr->sa_family != AF_INET) ||
				    ((ifa->ifa_flags & IFF_LOOPBACK) != 0) ||
				    ((ifa->ifa_flags & IFF_UP) == 0)) continue;
				strlcpy(ifname, ifa->ifa_name, sizeof(ifname));
				break;
			}
			freeifaddrs(ifs);
		}
	}
	if (ifname[0] == '\0') return NULL;

	dict = CFDictionaryCreateMutable(NULL, 0,
					 &kCFTypeDictionaryKeyCallBacks,
					 &kCFTypeDictionaryValueCallBacks);
	str = CFStringCreateWithCString(NULL, ifname, kCFStringEncodingUTF8);
	if (str != NULL) {
		CFDictionarySetValue(dict, CFSTR("PrimaryInterface"), str);
		CFRelease(str);
	}
	CFDictionarySetValue(dict, CFSTR("PrimaryService"), CFSTR("eden-primary"));
	return dict;
}

CFPropertyListRef
SCDynamicStoreCopyValue(SCDynamicStoreRef store, CFStringRef key)
{
	CFPropertyListRef	value = NULL;

	if (store == NULL) {
		/* SCDGet.c: no session means no value, even for known keys. */
		errorSet(kSCStatusNoStoreSession);
		return NULL;
	}
	if ((key == NULL) || (CFGetTypeID(key) != CFStringGetTypeID())) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}
	if (CFEqual(key, CFSTR("State:/Network/Global/DNS"))) {
		value = copyDNS();
	} else if (CFEqual(key, CFSTR("State:/Network/Global/IPv4"))) {
		value = copyGlobalIPv4();
	}
	errorSet((value != NULL) ? kSCStatusOK : kSCStatusNoKey);
	return value;
}

#pragma mark -
#pragma mark SCDynamicStoreCopySpecific

static CFPropertyListRef
copyPreferences(void)
{
	static const char	path[] = "/Library/Preferences/SystemConfiguration/preferences.plist";
	int			fd;
	struct stat		st;
	char			*buf;
	CFDataRef		data;
	CFPropertyListRef	plist;

	fd = open(path, O_RDONLY);
	if (fd < 0) return NULL;
	if ((fstat(fd, &st) != 0) || (st.st_size <= 0)) {
		close(fd);
		return NULL;
	}
	buf = malloc((size_t)st.st_size);
	if (buf == NULL) {
		close(fd);
		return NULL;
	}
	ssize_t n = read(fd, buf, (size_t)st.st_size);
	close(fd);
	if (n != st.st_size) {
		free(buf);
		return NULL;
	}
	data = CFDataCreate(NULL, (const UInt8 *)buf, (CFIndex)n);
	free(buf);
	if (data == NULL) return NULL;
	plist = CFPropertyListCreateWithData(NULL, data, kCFPropertyListImmutable, NULL, NULL);
	CFRelease(data);
	return plist;
}

static CFTypeRef
preferencesValue(CFDictionaryRef prefs, const char * const *components, int count)
{
	CFTypeRef value = prefs;

	for (int i = 0; (i < count) && (value != NULL); i++) {
		CFStringRef key;
		CFTypeRef next;

		if (CFGetTypeID(value) != CFDictionaryGetTypeID()) return NULL;
		key = CFStringCreateWithCString(NULL, components[i], kCFStringEncodingUTF8);
		if (key == NULL) return NULL;
		next = CFDictionaryGetValue((CFDictionaryRef)value, key);
		CFRelease(key);
		value = next;
	}
	return value;
}

CFStringRef
SCDynamicStoreCopyComputerName(SCDynamicStoreRef store, CFStringEncoding *nameEncoding)
{
	static const char * const path[] = { "System", "System" };
	CFStringRef		name = NULL;
	CFPropertyListRef	prefs;

	(void)store;
	prefs = copyPreferences();
	if ((prefs != NULL) && (CFGetTypeID(prefs) == CFDictionaryGetTypeID())) {
		CFTypeRef dict = preferencesValue((CFDictionaryRef)prefs, path, 2);

		if ((dict != NULL) && (CFGetTypeID(dict) == CFDictionaryGetTypeID())) {
			CFTypeRef value = CFDictionaryGetValue((CFDictionaryRef)dict, CFSTR("ComputerName"));

			if ((value != NULL) && (CFGetTypeID(value) == CFStringGetTypeID())) {
				name = CFRetain(value);
			}
			if (nameEncoding != NULL) {
				CFNumberRef num = CFDictionaryGetValue((CFDictionaryRef)dict,
								       CFSTR("ComputerNameEncoding"));
				CFStringEncoding encoding;

				if ((num != NULL) && (CFGetTypeID(num) == CFNumberGetTypeID()) &&
				    CFNumberGetValue(num, kCFNumberSInt32Type, &encoding)) {
					*nameEncoding = encoding;
				} else {
					*nameEncoding = CFStringGetSystemEncoding();
				}
			}
		}
	}
	if (prefs != NULL) CFRelease(prefs);

	if (name == NULL) {
		char host[256];

		if ((gethostname(host, sizeof(host)) == 0) && (host[0] != '\0')) {
			name = CFStringCreateWithCString(NULL, host, kCFStringEncodingUTF8);
			if (nameEncoding != NULL) *nameEncoding = CFStringGetSystemEncoding();
		}
	}
	errorSet((name != NULL) ? kSCStatusOK : kSCStatusNoKey);
	return name;
}

CFStringRef
SCDynamicStoreCopyLocalHostName(SCDynamicStoreRef store)
{
	static const char * const path[] = { "System", "Network", "HostNames" };
	CFStringRef		name = NULL;
	CFPropertyListRef	prefs;

	(void)store;
	prefs = copyPreferences();
	if ((prefs != NULL) && (CFGetTypeID(prefs) == CFDictionaryGetTypeID())) {
		CFTypeRef dict = preferencesValue((CFDictionaryRef)prefs, path, 3);

		if ((dict != NULL) && (CFGetTypeID(dict) == CFDictionaryGetTypeID())) {
			CFTypeRef value = CFDictionaryGetValue((CFDictionaryRef)dict, CFSTR("LocalHostName"));

			if ((value != NULL) && (CFGetTypeID(value) == CFStringGetTypeID())) {
				name = CFRetain(value);
			}
		}
	}
	if (prefs != NULL) CFRelease(prefs);

	if (name == NULL) {
		char	host[256];
		size_t	len;

		if ((gethostname(host, sizeof(host)) == 0) && (host[0] != '\0')) {
			/* The LocalHostName is the single-label Bonjour name. */
			host[sizeof(host) - 1] = '\0';
			char *dot = strchr(host, '.');
			if (dot != NULL) *dot = '\0';
			len = strlen(host);
			if (len > 0) name = CFStringCreateWithCString(NULL, host, kCFStringEncodingUTF8);
		}
	}
	errorSet((name != NULL) ? kSCStatusOK : kSCStatusNoKey);
	return name;
}

CFDictionaryRef
SCDynamicStoreCopyProxies(SCDynamicStoreRef store)
{
	CFMutableDictionaryRef	dict;

	(void)store;
	dict = CFDictionaryCreateMutable(NULL, 0,
					 &kCFTypeDictionaryKeyCallBacks,
					 &kCFTypeDictionaryValueCallBacks);
	if (dict == NULL) {
		errorSet(kSCStatusFailed);
		return NULL;
	}
	errorSet(kSCStatusOK);
	return dict;
}
