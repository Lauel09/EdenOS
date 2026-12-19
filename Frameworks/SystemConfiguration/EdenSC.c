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
#include <pwd.h>
#include <regex.h>
#include <utmpx.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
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

static CFMutableDictionaryRef
storeToken(SCDynamicStoreRef store)
{
	return (CFMutableDictionaryRef)(void *)store;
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
#pragma mark SCDynamicStore (Shared Cross-Process Store + Notifications + DNS)

#define EDEN_SC_DEFAULT_STORE   "/var/run/eden_sc_store.plist"
#define EDEN_SC_FALLBACK_STORE  "/tmp/eden_sc_store.plist"
#define EDEN_SC_DEFAULT_RESOLV  "/etc/resolv.conf"
#define EDEN_SC_GEN_MAGIC       0x45445343U /* 'EDSC' */

typedef struct {
	uint32_t         magic;
	uint32_t         reserved;
	_Atomic uint64_t generation;
} eden_sc_gen_t;

static eden_sc_gen_t  g_sc_gen_fallback;
static eden_sc_gen_t *g_sc_gen_shm = NULL;
static char           g_sc_store_path[256];
static char           g_sc_lock_path[280];
static char           g_sc_gen_path[280];
static pthread_once_t g_sc_paths_once = PTHREAD_ONCE_INIT;

static const char *
scResolvPath(void)
{
	const char *p = getenv("EDEN_SC_RESOLV_CONF");
	if ((p != NULL) && (p[0] != '\0')) return p;
	return EDEN_SC_DEFAULT_RESOLV;
}

static void
scPathsInit(void)
{
	const char *env = getenv("EDEN_SC_STORE_PATH");
	const char *candidates[3] = {
		(env != NULL && env[0] != '\0') ? env : NULL,
		EDEN_SC_DEFAULT_STORE,
		EDEN_SC_FALLBACK_STORE
	};
	const char *chosen = EDEN_SC_FALLBACK_STORE;
	for (int i = 0; i < 3; i++) {
		if (candidates[i] == NULL) continue;
		char lpath[280];
		snprintf(lpath, sizeof(lpath), "%s.lock", candidates[i]);
		int fd = open(lpath, O_RDWR | O_CREAT, 0666);
		if (fd >= 0) {
			(void)fchmod(fd, 0666);
			close(fd);
			chosen = candidates[i];
			break;
		}
	}
	strlcpy(g_sc_store_path, chosen, sizeof(g_sc_store_path));
	snprintf(g_sc_lock_path, sizeof(g_sc_lock_path), "%s.lock", g_sc_store_path);
	snprintf(g_sc_gen_path, sizeof(g_sc_gen_path), "%s.gen", g_sc_store_path);

	int gfd = open(g_sc_gen_path, O_RDWR | O_CREAT, 0666);
	if (gfd >= 0) {
		struct stat st;
		(void)fchmod(gfd, 0666);
		if ((fstat(gfd, &st) == 0) && (st.st_size < 4096)) {
			(void)ftruncate(gfd, 4096);
		}
		void *p = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, gfd, 0);
		close(gfd);
		if (p != MAP_FAILED) {
			g_sc_gen_shm = (eden_sc_gen_t *)p;
		}
	}
	if (g_sc_gen_shm == NULL) {
		g_sc_gen_shm = &g_sc_gen_fallback;
	}
	if (g_sc_gen_shm->magic != EDEN_SC_GEN_MAGIC) {
		g_sc_gen_shm->magic = EDEN_SC_GEN_MAGIC;
		atomic_store_explicit(&g_sc_gen_shm->generation, 1ULL, memory_order_release);
	}
}

static void
scEnsureInit(void)
{
	pthread_once(&g_sc_paths_once, scPathsInit);
}

static uint64_t
scReadGen(void)
{
	scEnsureInit();
	return atomic_load_explicit(&g_sc_gen_shm->generation, memory_order_acquire);
}

static void
scBumpGen(void)
{
	scEnsureInit();
	(void)atomic_fetch_add_explicit(&g_sc_gen_shm->generation, 1ULL, memory_order_acq_rel);
	if (g_sc_gen_shm != &g_sc_gen_fallback) {
		(void)msync(g_sc_gen_shm, 4096, MS_ASYNC);
	}
}

static int
scLockAcquire(Boolean exclusive)
{
	scEnsureInit();
	int fd = open(g_sc_lock_path, O_RDWR | O_CREAT, 0666);
	if (fd < 0) return -1;
	(void)flock(fd, exclusive ? LOCK_EX : LOCK_SH);
	return fd;
}

static void
scLockRelease(int fd)
{
	if (fd >= 0) {
		(void)flock(fd, LOCK_UN);
		close(fd);
	}
}

static CFMutableDictionaryRef
scLoadStoreLocked(void)
{
	scEnsureInit();
	int fd = open(g_sc_store_path, O_RDONLY);
	if (fd >= 0) {
		struct stat st;
		if ((fstat(fd, &st) == 0) && (st.st_size > 0) && (st.st_size < 4 * 1024 * 1024)) {
			uint8_t *buf = malloc((size_t)st.st_size);
			if (buf != NULL) {
				ssize_t n = read(fd, buf, (size_t)st.st_size);
				close(fd);
				if (n == st.st_size) {
					CFDataRef d = CFDataCreate(NULL, buf, (CFIndex)n);
					free(buf);
					if (d != NULL) {
						CFPropertyListRef pl = CFPropertyListCreateWithData(
							NULL, d, kCFPropertyListMutableContainersAndLeaves, NULL, NULL);
						CFRelease(d);
						if ((pl != NULL) && (CFGetTypeID(pl) == CFDictionaryGetTypeID())) {
							return (CFMutableDictionaryRef)pl;
						}
						if (pl != NULL) CFRelease(pl);
					}
				} else {
					free(buf);
				}
			} else {
				close(fd);
			}
		} else {
			close(fd);
		}
	}
	return CFDictionaryCreateMutable(NULL, 0,
					 &kCFTypeDictionaryKeyCallBacks,
					 &kCFTypeDictionaryValueCallBacks);
}

static Boolean
scSaveStoreLocked(CFDictionaryRef dict)
{
	scEnsureInit();
	CFDataRef xml = CFPropertyListCreateData(NULL, dict, kCFPropertyListXMLFormat_v1_0, 0, NULL);
	if (xml == NULL) return FALSE;

	char tmp[320];
	snprintf(tmp, sizeof(tmp), "%s.tmp.%d.%lu", g_sc_store_path, (int)getpid(), (unsigned long)pthread_self());
	int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0666);
	if (fd < 0) {
		CFRelease(xml);
		return FALSE;
	}
	(void)fchmod(fd, 0666);
	const UInt8 *p = CFDataGetBytePtr(xml);
	CFIndex rem = CFDataGetLength(xml);
	Boolean ok = TRUE;
	while (rem > 0) {
		ssize_t w = write(fd, p, (size_t)rem);
		if (w <= 0) { ok = FALSE; break; }
		p += w;
		rem -= w;
	}
	if (ok) (void)fsync(fd);
	close(fd);
	CFRelease(xml);
	if (ok) {
		if (rename(tmp, g_sc_store_path) != 0) {
			(void)unlink(tmp);
			return FALSE;
		}
		scBumpGen();
		return TRUE;
	}
	(void)unlink(tmp);
	return FALSE;
}

static void
scResolvBackupPath(char *out, size_t outLen)
{
	scEnsureInit();
	snprintf(out, outLen, "%s.resolv.orig", g_sc_store_path);
}

static Boolean
scAtomicWriteFile(const char *path, const void *bytes, size_t len, mode_t mode, uid_t uid, gid_t gid, Boolean setOwner)
{
	char tmp[384];
	snprintf(tmp, sizeof(tmp), "%s.eden.tmp.%d", path, (int)getpid());
	int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, mode ? mode : 0644);
	if (fd < 0) return FALSE;
	const uint8_t *p = (const uint8_t *)bytes;
	size_t rem = len;
	Boolean ok = TRUE;
	while (rem > 0) {
		ssize_t w = write(fd, p, rem);
		if (w <= 0) { ok = FALSE; break; }
		p += w;
		rem -= (size_t)w;
	}
	if (ok) {
		(void)fchmod(fd, mode ? mode : 0644);
		if (setOwner) (void)fchown(fd, uid, gid);
		(void)fsync(fd);
	}
	close(fd);
	if (ok) {
		if (rename(tmp, path) != 0) {
			(void)unlink(tmp);
			return FALSE;
		}
		return TRUE;
	}
	(void)unlink(tmp);
	return FALSE;
}

static void
scEnsureResolvBackup(void)
{
	const char *rpath = scResolvPath();
	char bpath[320];
	scResolvBackupPath(bpath, sizeof(bpath));
	struct stat bst;
	if (stat(bpath, &bst) == 0) return; /* backup already saved */

	int fd = open(rpath, O_RDONLY);
	if (fd < 0) return;
	struct stat st;
	if ((fstat(fd, &st) == 0) && (st.st_size >= 0) && (st.st_size < 262144)) {
		char *buf = malloc((size_t)st.st_size + 1);
		if (buf != NULL) {
			ssize_t n = (st.st_size > 0) ? read(fd, buf, (size_t)st.st_size) : 0;
			if (n == st.st_size) {
				(void)scAtomicWriteFile(bpath, buf, (size_t)n, st.st_mode & 07777, st.st_uid, st.st_gid, FALSE);
			}
			free(buf);
		}
	}
	close(fd);
}

static void
scSyncResolvConfFromDict(CFDictionaryRef dnsDict)
{
	if ((dnsDict == NULL) || (CFGetTypeID(dnsDict) != CFDictionaryGetTypeID())) return;
	const char *rpath = scResolvPath();
	struct stat origSt;
	Boolean haveOrig = (stat(rpath, &origSt) == 0);
	scEnsureResolvBackup();

	char out[4096];
	size_t pos = 0;
	pos += (size_t)snprintf(out + pos, sizeof(out) - pos, "# Generated by EdenOS SystemConfiguration\n");

	CFTypeRef domains = CFDictionaryGetValue(dnsDict, CFSTR("SearchDomains"));
	if ((domains != NULL) && (CFGetTypeID(domains) == CFArrayGetTypeID()) && (CFArrayGetCount((CFArrayRef)domains) > 0)) {
		CFIndex cnt = CFArrayGetCount((CFArrayRef)domains);
		Boolean wroteHeader = FALSE;
		for (CFIndex i = 0; i < cnt; i++) {
			CFTypeRef item = CFArrayGetValueAtIndex((CFArrayRef)domains, i);
			if ((item == NULL) || (CFGetTypeID(item) != CFStringGetTypeID())) continue;
			char d[256];
			if (!CFStringGetCString((CFStringRef)item, d, sizeof(d), kCFStringEncodingUTF8) || d[0] == '\0') continue;
			if (!wroteHeader) {
				pos += (size_t)snprintf(out + pos, sizeof(out) - pos, "search");
				wroteHeader = TRUE;
			}
			if (pos + strlen(d) + 4 < sizeof(out)) {
				pos += (size_t)snprintf(out + pos, sizeof(out) - pos, " %s", d);
			}
		}
		if (wroteHeader && (pos + 2 < sizeof(out))) {
			pos += (size_t)snprintf(out + pos, sizeof(out) - pos, "\n");
		}
	}

	CFTypeRef servers = CFDictionaryGetValue(dnsDict, CFSTR("ServerAddresses"));
	if ((servers != NULL) && (CFGetTypeID(servers) == CFArrayGetTypeID())) {
		CFIndex cnt = CFArrayGetCount((CFArrayRef)servers);
		for (CFIndex i = 0; i < cnt; i++) {
			CFTypeRef item = CFArrayGetValueAtIndex((CFArrayRef)servers, i);
			if ((item == NULL) || (CFGetTypeID(item) != CFStringGetTypeID())) continue;
			char s[256];
			if (!CFStringGetCString((CFStringRef)item, s, sizeof(s), kCFStringEncodingUTF8) || s[0] == '\0') continue;
			if (pos + strlen(s) + 16 < sizeof(out)) {
				pos += (size_t)snprintf(out + pos, sizeof(out) - pos, "nameserver %s\n", s);
			}
		}
	}

	mode_t mode = haveOrig ? (origSt.st_mode & 07777) : 0644;
	(void)scAtomicWriteFile(rpath, out, pos, mode,
				haveOrig ? origSt.st_uid : 0,
				haveOrig ? origSt.st_gid : 0,
				haveOrig && (geteuid() == 0));
}

static void
scRestoreResolvConf(void)
{
	const char *rpath = scResolvPath();
	char bpath[320];
	scResolvBackupPath(bpath, sizeof(bpath));
	int fd = open(bpath, O_RDONLY);
	if (fd < 0) return;
	struct stat st;
	if ((fstat(fd, &st) == 0) && (st.st_size >= 0) && (st.st_size < 262144)) {
		char *buf = malloc((size_t)st.st_size + 1);
		if (buf != NULL) {
			ssize_t n = (st.st_size > 0) ? read(fd, buf, (size_t)st.st_size) : 0;
			if (n == st.st_size) {
				struct stat curSt;
				Boolean haveCur = (stat(rpath, &curSt) == 0);
				mode_t mode = haveCur ? (curSt.st_mode & 07777) : (st.st_mode & 07777);
				(void)scAtomicWriteFile(rpath, buf, (size_t)n, mode,
							haveCur ? curSt.st_uid : 0,
							haveCur ? curSt.st_gid : 0,
							haveCur && (geteuid() == 0));
			}
			free(buf);
		}
	}
	close(fd);
	(void)unlink(bpath);
}

#define SC_STORE_SESSION_KEY CFSTR("__eden_sc_session__")

typedef struct {
	pthread_mutex_t        lock;
	SCDynamicStoreRef      storeRef; /* non-owning */
	SCDynamicStoreCallBack callout;
	SCDynamicStoreContext  context;
	CFArrayRef             watchKeys;
	CFArrayRef             watchPatterns;
	CFMutableDictionaryRef snapshot;
	CFMutableArrayRef      pendingKeys;
	CFRunLoopSourceRef     rls;
	CFRunLoopRef           rl;
	uint64_t               lastGen;
	pthread_t              watcher;
	Boolean                watcherRunning;
	Boolean                watcherStop;
} eden_sc_session_t;

static eden_sc_session_t *
scSessionFromStore(SCDynamicStoreRef store)
{
	if (store == NULL) return NULL;
	CFDictionaryRef dict = storeToken(store);
	if (CFGetTypeID(dict) != CFDictionaryGetTypeID()) return NULL;
	CFDataRef d = (CFDataRef)CFDictionaryGetValue(dict, SC_STORE_SESSION_KEY);
	if ((d == NULL) || (CFDataGetLength(d) != (CFIndex)sizeof(eden_sc_session_t *))) return NULL;
	eden_sc_session_t *sess = NULL;
	memcpy(&sess, CFDataGetBytePtr(d), sizeof(sess));
	return sess;
}

SCDynamicStoreRef
SCDynamicStoreCreate(CFAllocatorRef allocator,
		     CFStringRef name,
		     SCDynamicStoreCallBack callout,
		     SCDynamicStoreContext *context)
{
	CFMutableDictionaryRef	store;
	eden_sc_session_t	*sess;
	CFDataRef		ptrData;

	if (name == NULL) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}
	store = CFDictionaryCreateMutable(allocator, 0,
					  &kCFTypeDictionaryKeyCallBacks,
					  &kCFTypeDictionaryValueCallBacks);
	if (store == NULL) {
		errorSet(kSCStatusFailed);
		return NULL;
	}
	sess = calloc(1, sizeof(*sess));
	if (sess == NULL) {
		CFRelease(store);
		errorSet(kSCStatusFailed);
		return NULL;
	}
	pthread_mutex_init(&sess->lock, NULL);
	sess->storeRef = (SCDynamicStoreRef)(void *)store;
	sess->callout  = callout;
	if (context != NULL) {
		sess->context = *context;
		if ((context->retain != NULL) && (context->info != NULL)) {
			sess->context.info = (void *)context->retain(context->info);
		}
	}
	sess->lastGen = scReadGen();
	ptrData = CFDataCreate(allocator, (const UInt8 *)&sess, (CFIndex)sizeof(sess));
	if (ptrData == NULL) {
		pthread_mutex_destroy(&sess->lock);
		free(sess);
		CFRelease(store);
		errorSet(kSCStatusFailed);
		return NULL;
	}
	CFDictionarySetValue(store, CFSTR("name"), name);
	CFDictionarySetValue(store, SC_STORE_SESSION_KEY, ptrData);
	CFRelease(ptrData);
	errorSet(kSCStatusOK);
	return (SCDynamicStoreRef)(void *)store;
}

static CFDictionaryRef
copyDNS(void)
{
	FILE			*fp;
	CFMutableArrayRef	servers, domains;
	CFMutableDictionaryRef	dict;

	fp = fopen(scResolvPath(), "r");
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
		char *p = line;
		while (*p == ' ' || *p == '\t') p++;
		if (*p == '#' || *p == ';' || *p == '\0' || *p == '\n') continue;
		char *save = NULL;
		char *kw = strtok_r(p, " \t\r\n", &save);
		if (kw == NULL) continue;
		if (strcmp(kw, "nameserver") == 0) {
			char *val = strtok_r(NULL, " \t\r\n", &save);
			if (val != NULL) {
				CFStringRef str = CFStringCreateWithCString(NULL, val, kCFStringEncodingUTF8);
				if (str != NULL) { CFArrayAppendValue(servers, str); CFRelease(str); }
			}
		} else if ((strcmp(kw, "search") == 0) || (strcmp(kw, "domain") == 0)) {
			char *val;
			while ((val = strtok_r(NULL, " \t\r\n", &save)) != NULL) {
				CFStringRef str = CFStringCreateWithCString(NULL, val, kCFStringEncodingUTF8);
				if (str != NULL) { CFArrayAppendValue(domains, str); CFRelease(str); }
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
	struct in_addr		gw;
	Boolean			haveRoute = FALSE;
	CFMutableDictionaryRef	dict;
	CFStringRef		str;

	memset(&gw, 0, sizeof(gw));
	haveRoute = defaultRoute(AF_INET, ifname, sizeof(ifname), &gw, sizeof(gw));
	if (!haveRoute) {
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
	if (haveRoute && (gw.s_addr != 0)) {
		char gwBuf[INET_ADDRSTRLEN];
		if (inet_ntop(AF_INET, &gw, gwBuf, sizeof(gwBuf)) != NULL) {
			CFStringRef r = CFStringCreateWithCString(NULL, gwBuf, kCFStringEncodingUTF8);
			if (r != NULL) {
				CFDictionarySetValue(dict, CFSTR("Router"), r);
				CFRelease(r);
			}
		}
	}
	return dict;
}

static CFDictionaryRef
copyInterfaceIPv4(const char *ifname)
{
	struct ifaddrs *ifs = NULL;
	if ((ifname == NULL) || (ifname[0] == '\0') || (getifaddrs(&ifs) != 0)) return NULL;

	CFMutableArrayRef addrs = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
	CFMutableArrayRef masks = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
	CFMutableArrayRef bcasts = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
	for (struct ifaddrs *ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
		if ((ifa->ifa_name == NULL) || (strcmp(ifa->ifa_name, ifname) != 0)) continue;
		if ((ifa->ifa_addr == NULL) || (ifa->ifa_addr->sa_family != AF_INET)) continue;
		char abuf[INET_ADDRSTRLEN];
		const struct sockaddr_in *sin = (const struct sockaddr_in *)(const void *)ifa->ifa_addr;
		if (inet_ntop(AF_INET, &sin->sin_addr, abuf, sizeof(abuf)) != NULL) {
			CFStringRef s = CFStringCreateWithCString(NULL, abuf, kCFStringEncodingUTF8);
			if (s != NULL) { CFArrayAppendValue(addrs, s); CFRelease(s); }
		}
		if ((ifa->ifa_netmask != NULL) && (ifa->ifa_netmask->sa_family == AF_INET)) {
			const struct sockaddr_in *msin = (const struct sockaddr_in *)(const void *)ifa->ifa_netmask;
			if (inet_ntop(AF_INET, &msin->sin_addr, abuf, sizeof(abuf)) != NULL) {
				CFStringRef s = CFStringCreateWithCString(NULL, abuf, kCFStringEncodingUTF8);
				if (s != NULL) { CFArrayAppendValue(masks, s); CFRelease(s); }
			}
		}
		if ((ifa->ifa_dstaddr != NULL) && (ifa->ifa_dstaddr->sa_family == AF_INET) && ((ifa->ifa_flags & IFF_BROADCAST) != 0)) {
			const struct sockaddr_in *bsin = (const struct sockaddr_in *)(const void *)ifa->ifa_dstaddr;
			if (inet_ntop(AF_INET, &bsin->sin_addr, abuf, sizeof(abuf)) != NULL) {
				CFStringRef s = CFStringCreateWithCString(NULL, abuf, kCFStringEncodingUTF8);
				if (s != NULL) { CFArrayAppendValue(bcasts, s); CFRelease(s); }
			}
		}
	}
	freeifaddrs(ifs);

	if (CFArrayGetCount(addrs) == 0) {
		CFRelease(addrs); CFRelease(masks); CFRelease(bcasts);
		return NULL;
	}
	CFMutableDictionaryRef dict = CFDictionaryCreateMutable(NULL, 0,
					 &kCFTypeDictionaryKeyCallBacks,
					 &kCFTypeDictionaryValueCallBacks);
	CFDictionarySetValue(dict, CFSTR("Addresses"), addrs);
	if (CFArrayGetCount(masks) > 0) CFDictionarySetValue(dict, CFSTR("SubnetMasks"), masks);
	if (CFArrayGetCount(bcasts) > 0) CFDictionarySetValue(dict, CFSTR("BroadcastAddresses"), bcasts);
	CFRelease(addrs); CFRelease(masks); CFRelease(bcasts);
	return dict;
}

static CFDictionaryRef
mergeDicts(CFDictionaryRef base, CFDictionaryRef override)
{
	if ((base == NULL) && (override == NULL)) return NULL;
	if (base == NULL) return (CFDictionaryRef)CFRetain(override);
	if (override == NULL) return (CFDictionaryRef)CFRetain(base);
	CFMutableDictionaryRef m = CFDictionaryCreateMutableCopy(NULL, 0, base);
	CFIndex n = CFDictionaryGetCount(override);
	if (n > 0) {
		const void **keys = malloc((size_t)n * sizeof(void *));
		const void **vals = malloc((size_t)n * sizeof(void *));
		if ((keys != NULL) && (vals != NULL)) {
			CFDictionaryGetKeysAndValues(override, keys, vals);
			for (CFIndex i = 0; i < n; i++) {
				CFDictionarySetValue(m, keys[i], vals[i]);
			}
		}
		free(keys); free(vals);
	}
	return m;
}

static CFPropertyListRef
scCopyEffectiveValue(CFDictionaryRef stored, CFStringRef key)
{
	CFPropertyListRef ov = (stored != NULL) ? CFDictionaryGetValue(stored, key) : NULL;
	char kbuf[256];
	if (CFStringGetCString(key, kbuf, sizeof(kbuf), kCFStringEncodingUTF8)) {
		if (strcmp(kbuf, "State:/Network/Global/DNS") == 0) {
			if (ov != NULL) return CFRetain(ov);
			CFPropertyListRef setupDns = (stored != NULL) ? CFDictionaryGetValue(stored, CFSTR("Setup:/Network/Global/DNS")) : NULL;
			if (setupDns != NULL) return CFRetain(setupDns);
			return copyDNS();
		}
		if (strcmp(kbuf, "State:/Network/Global/IPv4") == 0) {
			CFDictionaryRef live = copyGlobalIPv4();
			if ((ov != NULL) && (CFGetTypeID(ov) == CFDictionaryGetTypeID())) {
				CFDictionaryRef merged = mergeDicts(live, (CFDictionaryRef)ov);
				if (live != NULL) CFRelease(live);
				return merged;
			}
			return (live != NULL) ? live : ((ov != NULL) ? CFRetain(ov) : NULL);
		}
		const char *pfx = "State:/Network/Interface/";
		size_t pfxLen = strlen(pfx);
		if (strncmp(kbuf, pfx, pfxLen) == 0) {
			const char *rest = kbuf + pfxLen;
			const char *slash = strchr(rest, '/');
			if ((slash != NULL) && (strcmp(slash, "/IPv4") == 0)) {
				char ifn[IFNAMSIZ];
				size_t nlen = (size_t)(slash - rest);
				if ((nlen > 0) && (nlen < sizeof(ifn))) {
					memcpy(ifn, rest, nlen);
					ifn[nlen] = '\0';
					CFDictionaryRef live = copyInterfaceIPv4(ifn);
					if ((ov != NULL) && (CFGetTypeID(ov) == CFDictionaryGetTypeID())) {
						CFDictionaryRef merged = mergeDicts(live, (CFDictionaryRef)ov);
						if (live != NULL) CFRelease(live);
						return merged;
					}
					return (live != NULL) ? live : ((ov != NULL) ? CFRetain(ov) : NULL);
				}
			}
		}
	}
	if (ov != NULL) return CFRetain(ov);
	return NULL;
}

CFPropertyListRef
SCDynamicStoreCopyValue(SCDynamicStoreRef store, CFStringRef key)
{
	CFPropertyListRef	value = NULL;

	if (store == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return NULL;
	}
	if ((key == NULL) || (CFGetTypeID(key) != CFStringGetTypeID())) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}
	int lfd = scLockAcquire(FALSE);
	CFMutableDictionaryRef stored = scLoadStoreLocked();
	scLockRelease(lfd);
	value = scCopyEffectiveValue(stored, key);
	if (stored != NULL) CFRelease(stored);
	errorSet((value != NULL) ? kSCStatusOK : kSCStatusNoKey);
	return value;
}

Boolean
SCDynamicStoreSetValue(SCDynamicStoreRef store, CFStringRef key, CFPropertyListRef value)
{
	if (store == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return FALSE;
	}
	if ((key == NULL) || (CFGetTypeID(key) != CFStringGetTypeID()) || (value == NULL)) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	int lfd = scLockAcquire(TRUE);
	CFMutableDictionaryRef stored = scLoadStoreLocked();
	if (stored == NULL) {
		scLockRelease(lfd);
		errorSet(kSCStatusFailed);
		return FALSE;
	}
	CFDictionarySetValue(stored, key, value);
	Boolean ok = scSaveStoreLocked(stored);
	if (ok && (CFEqual(key, CFSTR("Setup:/Network/Global/DNS")) ||
		   CFEqual(key, CFSTR("State:/Network/Global/DNS")))) {
		if (CFGetTypeID(value) == CFDictionaryGetTypeID()) {
			scSyncResolvConfFromDict((CFDictionaryRef)value);
		}
	}
	CFRelease(stored);
	scLockRelease(lfd);
	errorSet(ok ? kSCStatusOK : kSCStatusFailed);
	return ok;
}

Boolean
SCDynamicStoreAddValue(SCDynamicStoreRef store, CFStringRef key, CFPropertyListRef value)
{
	if (store == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return FALSE;
	}
	if ((key == NULL) || (CFGetTypeID(key) != CFStringGetTypeID()) || (value == NULL)) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	int lfd = scLockAcquire(TRUE);
	CFMutableDictionaryRef stored = scLoadStoreLocked();
	if (stored == NULL) {
		scLockRelease(lfd);
		errorSet(kSCStatusFailed);
		return FALSE;
	}
	if (CFDictionaryContainsKey(stored, key)) {
		CFRelease(stored);
		scLockRelease(lfd);
		errorSet(kSCStatusKeyExists);
		return FALSE;
	}
	CFDictionarySetValue(stored, key, value);
	Boolean ok = scSaveStoreLocked(stored);
	if (ok && (CFEqual(key, CFSTR("Setup:/Network/Global/DNS")) ||
		   CFEqual(key, CFSTR("State:/Network/Global/DNS")))) {
		if (CFGetTypeID(value) == CFDictionaryGetTypeID()) {
			scSyncResolvConfFromDict((CFDictionaryRef)value);
		}
	}
	CFRelease(stored);
	scLockRelease(lfd);
	errorSet(ok ? kSCStatusOK : kSCStatusFailed);
	return ok;
}

Boolean
SCDynamicStoreRemoveValue(SCDynamicStoreRef store, CFStringRef key)
{
	if (store == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return FALSE;
	}
	if ((key == NULL) || (CFGetTypeID(key) != CFStringGetTypeID())) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	int lfd = scLockAcquire(TRUE);
	CFMutableDictionaryRef stored = scLoadStoreLocked();
	if ((stored == NULL) || !CFDictionaryContainsKey(stored, key)) {
		if (stored != NULL) CFRelease(stored);
		scLockRelease(lfd);
		errorSet(kSCStatusNoKey);
		return FALSE;
	}
	CFDictionaryRemoveValue(stored, key);
	Boolean ok = scSaveStoreLocked(stored);
	if (ok && (CFEqual(key, CFSTR("Setup:/Network/Global/DNS")) ||
		   CFEqual(key, CFSTR("State:/Network/Global/DNS")))) {
		CFTypeRef remDns = CFDictionaryGetValue(stored, CFSTR("State:/Network/Global/DNS"));
		if (remDns == NULL) remDns = CFDictionaryGetValue(stored, CFSTR("Setup:/Network/Global/DNS"));
		if ((remDns != NULL) && (CFGetTypeID(remDns) == CFDictionaryGetTypeID())) {
			scSyncResolvConfFromDict((CFDictionaryRef)remDns);
		} else {
			scRestoreResolvConf();
		}
	}
	CFRelease(stored);
	scLockRelease(lfd);
	errorSet(ok ? kSCStatusOK : kSCStatusFailed);
	return ok;
}

static void
scCollectAllKeys(CFDictionaryRef stored, CFMutableSetRef keySet)
{
	if (stored != NULL) {
		CFIndex n = CFDictionaryGetCount(stored);
		if (n > 0) {
			const void **keys = malloc((size_t)n * sizeof(void *));
			if (keys != NULL) {
				CFDictionaryGetKeysAndValues(stored, keys, NULL);
				for (CFIndex i = 0; i < n; i++) {
					CFSetAddValue(keySet, keys[i]);
				}
				free(keys);
			}
		}
	}
	CFDictionaryRef dns = copyDNS();
	if (dns != NULL) {
		CFSetAddValue(keySet, CFSTR("State:/Network/Global/DNS"));
		CFRelease(dns);
	}
	CFDictionaryRef ipv4 = copyGlobalIPv4();
	if (ipv4 != NULL) {
		CFSetAddValue(keySet, CFSTR("State:/Network/Global/IPv4"));
		CFRelease(ipv4);
	}
	struct ifaddrs *ifs = NULL;
	if (getifaddrs(&ifs) == 0) {
		for (struct ifaddrs *ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
			if ((ifa->ifa_addr == NULL) || (ifa->ifa_addr->sa_family != AF_INET)) continue;
			if ((ifa->ifa_flags & IFF_UP) == 0) continue;
			char kbuf[128];
			snprintf(kbuf, sizeof(kbuf), "State:/Network/Interface/%s/IPv4", ifa->ifa_name);
			CFStringRef ks = CFStringCreateWithCString(NULL, kbuf, kCFStringEncodingUTF8);
			if (ks != NULL) { CFSetAddValue(keySet, ks); CFRelease(ks); }
		}
		freeifaddrs(ifs);
	}
}

CFArrayRef
SCDynamicStoreCopyKeyList(SCDynamicStoreRef store, CFStringRef pattern)
{
	if (store == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return NULL;
	}
	regex_t rx;
	Boolean haveRx = FALSE;
	if (pattern != NULL) {
		if (CFGetTypeID(pattern) != CFStringGetTypeID()) {
			errorSet(kSCStatusInvalidArgument);
			return NULL;
		}
		char pbuf[256];
		if (CFStringGetCString(pattern, pbuf, sizeof(pbuf), kCFStringEncodingUTF8) && pbuf[0] != '\0') {
			if (regcomp(&rx, pbuf, REG_EXTENDED | REG_NOSUB) != 0) {
				errorSet(kSCStatusInvalidArgument);
				return NULL;
			}
			haveRx = TRUE;
		}
	}

	int lfd = scLockAcquire(FALSE);
	CFMutableDictionaryRef stored = scLoadStoreLocked();
	scLockRelease(lfd);

	CFMutableSetRef keySet = CFSetCreateMutable(NULL, 0, &kCFTypeSetCallBacks);
	scCollectAllKeys(stored, keySet);
	if (stored != NULL) CFRelease(stored);

	CFMutableArrayRef out = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
	CFIndex n = CFSetGetCount(keySet);
	if (n > 0) {
		const void **keys = malloc((size_t)n * sizeof(void *));
		if (keys != NULL) {
			CFSetGetValues(keySet, keys);
			for (CFIndex i = 0; i < n; i++) {
				CFStringRef ks = (CFStringRef)keys[i];
				if (!haveRx) {
					CFArrayAppendValue(out, ks);
				} else {
					char kb[256];
					if (CFStringGetCString(ks, kb, sizeof(kb), kCFStringEncodingUTF8) &&
					    (regexec(&rx, kb, 0, NULL, 0) == 0)) {
						CFArrayAppendValue(out, ks);
					}
				}
			}
			free(keys);
		}
	}
	CFRelease(keySet);
	if (haveRx) regfree(&rx);
	errorSet(kSCStatusOK);
	return out;
}

static Boolean
scKeyMatchesWatch(eden_sc_session_t *sess, CFStringRef key)
{
	if (sess->watchKeys != NULL) {
		CFIndex n = CFArrayGetCount(sess->watchKeys);
		for (CFIndex i = 0; i < n; i++) {
			CFStringRef wk = (CFStringRef)CFArrayGetValueAtIndex(sess->watchKeys, i);
			if ((wk != NULL) && CFEqual(wk, key)) return TRUE;
		}
	}
	if (sess->watchPatterns != NULL) {
		char kb[256];
		if (!CFStringGetCString(key, kb, sizeof(kb), kCFStringEncodingUTF8)) return FALSE;
		CFIndex n = CFArrayGetCount(sess->watchPatterns);
		for (CFIndex i = 0; i < n; i++) {
			CFStringRef pat = (CFStringRef)CFArrayGetValueAtIndex(sess->watchPatterns, i);
			char pb[256];
			if ((pat != NULL) && CFStringGetCString(pat, pb, sizeof(pb), kCFStringEncodingUTF8)) {
				regex_t rx;
				if (regcomp(&rx, pb, REG_EXTENDED | REG_NOSUB) == 0) {
					Boolean hit = (regexec(&rx, kb, 0, NULL, 0) == 0);
					regfree(&rx);
					if (hit) return TRUE;
				}
			}
		}
	}
	return FALSE;
}

static CFMutableDictionaryRef
scBuildWatchedSnapshotLocked(eden_sc_session_t *sess)
{
	int lfd = scLockAcquire(FALSE);
	CFMutableDictionaryRef stored = scLoadStoreLocked();
	scLockRelease(lfd);

	CFMutableSetRef keySet = CFSetCreateMutable(NULL, 0, &kCFTypeSetCallBacks);
	scCollectAllKeys(stored, keySet);
	if (sess->watchKeys != NULL) {
		CFIndex wn = CFArrayGetCount(sess->watchKeys);
		for (CFIndex i = 0; i < wn; i++) {
			CFSetAddValue(keySet, CFArrayGetValueAtIndex(sess->watchKeys, i));
		}
	}
	CFMutableDictionaryRef snap = CFDictionaryCreateMutable(NULL, 0,
					 &kCFTypeDictionaryKeyCallBacks,
					 &kCFTypeDictionaryValueCallBacks);
	CFIndex n = CFSetGetCount(keySet);
	if (n > 0) {
		const void **keys = malloc((size_t)n * sizeof(void *));
		if (keys != NULL) {
			CFSetGetValues(keySet, keys);
			for (CFIndex i = 0; i < n; i++) {
				CFStringRef ks = (CFStringRef)keys[i];
				if (!scKeyMatchesWatch(sess, ks)) continue;
				CFPropertyListRef v = scCopyEffectiveValue(stored, ks);
				if (v != NULL) {
					CFDictionarySetValue(snap, ks, v);
					CFRelease(v);
				}
			}
			free(keys);
		}
	}
	CFRelease(keySet);
	if (stored != NULL) CFRelease(stored);
	return snap;
}

Boolean
SCDynamicStoreSetNotificationKeys(SCDynamicStoreRef store, CFArrayRef keys, CFArrayRef patterns)
{
	eden_sc_session_t *sess = scSessionFromStore(store);
	if (sess == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return FALSE;
	}
	pthread_mutex_lock(&sess->lock);
	if (sess->watchKeys != NULL) { CFRelease(sess->watchKeys); sess->watchKeys = NULL; }
	if (sess->watchPatterns != NULL) { CFRelease(sess->watchPatterns); sess->watchPatterns = NULL; }
	if (keys != NULL) sess->watchKeys = CFArrayCreateCopy(NULL, keys);
	if (patterns != NULL) sess->watchPatterns = CFArrayCreateCopy(NULL, patterns);
	if (sess->snapshot != NULL) { CFRelease(sess->snapshot); sess->snapshot = NULL; }
	sess->snapshot = scBuildWatchedSnapshotLocked(sess);
	sess->lastGen = scReadGen();
	pthread_mutex_unlock(&sess->lock);
	errorSet(kSCStatusOK);
	return TRUE;
}

static void *
scWatcherThread(void *arg)
{
	eden_sc_session_t *sess = (eden_sc_session_t *)arg;
	for (;;) {
		usleep(20000);
		pthread_mutex_lock(&sess->lock);
		if (sess->watcherStop) {
			pthread_mutex_unlock(&sess->lock);
			break;
		}
		uint64_t gen = scReadGen();
		if (gen == sess->lastGen) {
			pthread_mutex_unlock(&sess->lock);
			continue;
		}
		sess->lastGen = gen;
		CFMutableDictionaryRef nextSnap = scBuildWatchedSnapshotLocked(sess);
		CFMutableArrayRef changed = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);

		CFMutableSetRef all = CFSetCreateMutable(NULL, 0, &kCFTypeSetCallBacks);
		if (sess->snapshot != NULL) {
			CFIndex n = CFDictionaryGetCount(sess->snapshot);
			if (n > 0) {
				const void **ks = malloc((size_t)n * sizeof(void *));
				if (ks != NULL) {
					CFDictionaryGetKeysAndValues(sess->snapshot, ks, NULL);
					for (CFIndex i = 0; i < n; i++) CFSetAddValue(all, ks[i]);
					free(ks);
				}
			}
		}
		if (nextSnap != NULL) {
			CFIndex n = CFDictionaryGetCount(nextSnap);
			if (n > 0) {
				const void **ks = malloc((size_t)n * sizeof(void *));
				if (ks != NULL) {
					CFDictionaryGetKeysAndValues(nextSnap, ks, NULL);
					for (CFIndex i = 0; i < n; i++) CFSetAddValue(all, ks[i]);
					free(ks);
				}
			}
		}
		CFIndex total = CFSetGetCount(all);
		if (total > 0) {
			const void **ks = malloc((size_t)total * sizeof(void *));
			if (ks != NULL) {
				CFSetGetValues(all, ks);
				for (CFIndex i = 0; i < total; i++) {
					CFTypeRef oldV = (sess->snapshot != NULL) ? CFDictionaryGetValue(sess->snapshot, ks[i]) : NULL;
					CFTypeRef newV = (nextSnap != NULL) ? CFDictionaryGetValue(nextSnap, ks[i]) : NULL;
					Boolean same = ((oldV == NULL && newV == NULL) ||
							(oldV != NULL && newV != NULL && CFEqual(oldV, newV)));
					if (!same) {
						CFArrayAppendValue(changed, ks[i]);
					}
				}
				free(ks);
			}
		}
		CFRelease(all);
		if (sess->snapshot != NULL) CFRelease(sess->snapshot);
		sess->snapshot = nextSnap;

		CFRunLoopSourceRef rls = NULL;
		CFRunLoopRef rl = NULL;
		if (CFArrayGetCount(changed) > 0) {
			if (sess->pendingKeys == NULL) {
				sess->pendingKeys = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
			}
			CFIndex cn = CFArrayGetCount(changed);
			for (CFIndex i = 0; i < cn; i++) {
				CFTypeRef k = CFArrayGetValueAtIndex(changed, i);
				if (!CFArrayContainsValue(sess->pendingKeys, CFRangeMake(0, CFArrayGetCount(sess->pendingKeys)), k)) {
					CFArrayAppendValue(sess->pendingKeys, k);
				}
			}
			rls = sess->rls;
			rl  = sess->rl;
		}
		CFRelease(changed);
		pthread_mutex_unlock(&sess->lock);

		if (rls != NULL) {
			CFRunLoopSourceSignal(rls);
			if (rl != NULL) CFRunLoopWakeUp(rl);
		}
	}
	return NULL;
}

static void
scRlsSchedule(void *info, CFRunLoopRef rl, CFStringRef mode)
{
	(void)mode;
	eden_sc_session_t *sess = (eden_sc_session_t *)info;
	pthread_mutex_lock(&sess->lock);
	sess->rl = rl;
	if (!sess->watcherRunning) {
		sess->watcherStop = FALSE;
		if (pthread_create(&sess->watcher, NULL, scWatcherThread, sess) == 0) {
			sess->watcherRunning = TRUE;
		}
	}
	pthread_mutex_unlock(&sess->lock);
}

static void
scRlsCancel(void *info, CFRunLoopRef rl, CFStringRef mode)
{
	(void)rl;
	(void)mode;
	eden_sc_session_t *sess = (eden_sc_session_t *)info;
	pthread_t tid;
	Boolean needJoin = FALSE;
	pthread_mutex_lock(&sess->lock);
	if (sess->watcherRunning) {
		sess->watcherStop = TRUE;
		tid = sess->watcher;
		sess->watcherRunning = FALSE;
		needJoin = TRUE;
	}
	sess->rl = NULL;
	pthread_mutex_unlock(&sess->lock);
	if (needJoin) pthread_join(tid, NULL);
}

static void
scRlsPerform(void *info)
{
	eden_sc_session_t *sess = (eden_sc_session_t *)info;
	CFArrayRef toDeliver = NULL;
	SCDynamicStoreCallBack cb = NULL;
	SCDynamicStoreRef store = NULL;
	void *cbInfo = NULL;

	pthread_mutex_lock(&sess->lock);
	if ((sess->pendingKeys != NULL) && (CFArrayGetCount(sess->pendingKeys) > 0)) {
		toDeliver = sess->pendingKeys;
		sess->pendingKeys = NULL;
		cb = sess->callout;
		store = sess->storeRef;
		cbInfo = sess->context.info;
	}
	pthread_mutex_unlock(&sess->lock);

	if ((toDeliver != NULL) && (cb != NULL)) {
		cb(store, toDeliver, cbInfo);
	}
	if (toDeliver != NULL) CFRelease(toDeliver);
}

CFRunLoopSourceRef
SCDynamicStoreCreateRunLoopSource(CFAllocatorRef allocator, SCDynamicStoreRef store, CFIndex order)
{
	eden_sc_session_t *sess = scSessionFromStore(store);
	if (sess == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return NULL;
	}
	CFRunLoopSourceContext ctx;
	memset(&ctx, 0, sizeof(ctx));
	ctx.version  = 0;
	ctx.info     = sess;
	ctx.schedule = scRlsSchedule;
	ctx.cancel   = scRlsCancel;
	ctx.perform  = scRlsPerform;

	CFRunLoopSourceRef rls = CFRunLoopSourceCreate(allocator, order, &ctx);
	if (rls == NULL) {
		errorSet(kSCStatusFailed);
		return NULL;
	}
	pthread_mutex_lock(&sess->lock);
	sess->rls = rls;
	pthread_mutex_unlock(&sess->lock);
	errorSet(kSCStatusOK);
	return rls;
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

CFStringRef
SCDynamicStoreCopyConsoleUser(SCDynamicStoreRef store, uid_t *uid, gid_t *gid)
{
	/* 1. Check dynamic store State:/Users/ConsoleUser if present */
	int lfd = scLockAcquire(FALSE);
	CFMutableDictionaryRef stored = scLoadStoreLocked();
	scLockRelease(lfd);
	if (stored != NULL) {
		CFTypeRef val = CFDictionaryGetValue(stored, CFSTR("State:/Users/ConsoleUser"));
		if ((val != NULL) && (CFGetTypeID(val) == CFDictionaryGetTypeID())) {
			CFDictionaryRef dict = (CFDictionaryRef)val;
			CFTypeRef nameObj = CFDictionaryGetValue(dict, CFSTR("Name"));
			if ((nameObj != NULL) && (CFGetTypeID(nameObj) == CFStringGetTypeID())) {
				CFStringRef res = (CFStringRef)CFRetain(nameObj);
				if (uid != NULL) {
					CFTypeRef u = CFDictionaryGetValue(dict, CFSTR("UID"));
					int32_t u32 = 0;
					if ((u != NULL) && (CFGetTypeID(u) == CFNumberGetTypeID()) &&
					    CFNumberGetValue((CFNumberRef)u, kCFNumberSInt32Type, &u32)) {
						*uid = (uid_t)u32;
					}
				}
				if (gid != NULL) {
					CFTypeRef g = CFDictionaryGetValue(dict, CFSTR("GID"));
					int32_t g32 = 0;
					if ((g != NULL) && (CFGetTypeID(g) == CFNumberGetTypeID()) &&
					    CFNumberGetValue((CFNumberRef)g, kCFNumberSInt32Type, &g32)) {
						*gid = (gid_t)g32;
					}
				}
				CFRelease(stored);
				errorSet(kSCStatusOK);
				return res;
			}
		}
		CFRelease(stored);
	}
	(void)store;

	uid_t resolvedUid = getuid();
	gid_t resolvedGid = getgid();
	char resolvedName[256] = "";

	/* 2. Check /tmp/loginwindow.ready (may contain username or be owned by active console user) */
	struct stat lwSt;
	if (stat("/tmp/loginwindow.ready", &lwSt) == 0) {
		FILE *fp = fopen("/tmp/loginwindow.ready", "r");
		if (fp != NULL) {
			char line[256];
			if (fgets(line, sizeof(line), fp) != NULL) {
				char *nl = strpbrk(line, "\r\n \t");
				if (nl != NULL) *nl = '\0';
				if (line[0] != '\0') {
					struct passwd pw, *pwp = NULL;
					char pwbuf[1024];
					if (getpwnam_r(line, &pw, pwbuf, sizeof(pwbuf), &pwp) == 0 && pwp != NULL) {
						strlcpy(resolvedName, pwp->pw_name, sizeof(resolvedName));
						resolvedUid = pwp->pw_uid;
						resolvedGid = pwp->pw_gid;
					}
				}
			}
			fclose(fp);
		}
		if (resolvedName[0] == '\0' && lwSt.st_uid != 0) {
			resolvedUid = lwSt.st_uid;
		}
	}

	/* 3. Check utmpx for an active console USER_PROCESS */
	if (resolvedName[0] == '\0') {
		setutxent();
		struct utmpx *ut;
		while ((ut = getutxent()) != NULL) {
			if (ut->ut_type == USER_PROCESS && ut->ut_user[0] != '\0' &&
			    (strcmp(ut->ut_line, "console") == 0 || strncmp(ut->ut_line, "tty", 3) == 0)) {
				struct passwd pw, *pwp = NULL;
				char pwbuf[1024];
				if (getpwnam_r(ut->ut_user, &pw, pwbuf, sizeof(pwbuf), &pwp) == 0 && pwp != NULL) {
					strlcpy(resolvedName, pwp->pw_name, sizeof(resolvedName));
					resolvedUid = pwp->pw_uid;
					resolvedGid = pwp->pw_gid;
					break;
				}
			}
		}
		endutxent();
	}

	/* 4. Check /dev/console owner if non-root, otherwise fall back to current uid */
	if (resolvedName[0] == '\0') {
		struct stat conSt;
		if (stat("/dev/console", &conSt) == 0 && conSt.st_uid != 0) {
			resolvedUid = conSt.st_uid;
		}
		struct passwd pw, *pwp = NULL;
		char pwbuf[1024];
		if (getpwuid_r(resolvedUid, &pw, pwbuf, sizeof(pwbuf), &pwp) == 0 && pwp != NULL) {
			strlcpy(resolvedName, pwp->pw_name, sizeof(resolvedName));
			resolvedUid = pwp->pw_uid;
			resolvedGid = pwp->pw_gid;
		} else {
			const char *envUser = getenv("USER");
			if (envUser != NULL && envUser[0] != '\0') {
				strlcpy(resolvedName, envUser, sizeof(resolvedName));
			} else {
				strlcpy(resolvedName, (resolvedUid == 0) ? "root" : "loginwindow", sizeof(resolvedName));
			}
		}
	}

	if (uid != NULL) *uid = resolvedUid;
	if (gid != NULL) *gid = resolvedGid;
	CFStringRef name = CFStringCreateWithCString(NULL, resolvedName, kCFStringEncodingUTF8);
	errorSet((name != NULL) ? kSCStatusOK : kSCStatusFailed);
	return name;
}
