/* SPDX-License-Identifier: MPL-2.0
 *
 * EdenSC: SystemConfiguration.framework for EdenOS.
 *
 * Implements:
 *   - SCError / SCErrorString
 *   - SCDynamicStore via Mach MIG RPCs to configd (com.apple.SystemConfiguration.configd)
 *     with event-driven Mach port notifications (dispatch queue + CFRunLoopSource)
 *   - SCNetworkReachability with live PF_ROUTE + SCDynamicStore callbacks (zero polling)
 *   - SCPreferences backed by atomic XML plist persistence under
 *     /Library/Preferences/SystemConfiguration/
 *   - SCDynamicStoreKey helpers and SCDynamicStoreCopySpecific helpers
 */

#include <SystemConfiguration/SystemConfiguration.h>

#include <arpa/inet.h>
#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <mach/mach.h>
#include <net/if.h>
#include <net/route.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#include <pwd.h>
#include <regex.h>
#include <servers/bootstrap.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#include <utmpx.h>

#include "config.h"

/* CoreFoundation runtime SPI (matches CoreFoundation/CFRuntime.h ABI) */
typedef struct __CFRuntimeBase {
	uintptr_t	_cfisa;
	uint8_t		_cfinfo[4];
#if __LP64__
	uint32_t	_rc;
#endif
} CFRuntimeBase;

typedef struct __CFRuntimeClass {
	CFIndex		version;
	const char	*className;
	void		(*init)(CFTypeRef cf);
	CFTypeRef	(*copy)(CFAllocatorRef allocator, CFTypeRef cf);
	void		(*finalize)(CFTypeRef cf);
	Boolean		(*equal)(CFTypeRef cf1, CFTypeRef cf2);
	CFHashCode	(*hash)(CFTypeRef cf);
	CFStringRef	(*copyFormattingDesc)(CFTypeRef cf, CFDictionaryRef formatOptions);
	CFStringRef	(*copyDebugDesc)(CFTypeRef cf);
	void		(*reclaim)(CFTypeRef cf);
	uint32_t	(*refcount)(intptr_t op, CFTypeRef cf);
	uintptr_t	requiredAlignment;
} CFRuntimeClass;

extern CFTypeID _CFRuntimeRegisterClass(const CFRuntimeClass * const cls);
extern CFTypeRef _CFRuntimeCreateInstance(CFAllocatorRef allocator, CFTypeID typeID,
					  CFIndex extraBytes, unsigned char *category);

#pragma mark -
#pragma mark SCError

static pthread_once_t	errorOnce = PTHREAD_ONCE_INIT;
static pthread_key_t	errorKey;

static void
errorKeyInit(void)
{
	(void)pthread_key_create(&errorKey, NULL);
}

static void
errorSet(int error)
{
	(void)pthread_once(&errorOnce, errorKeyInit);
	(void)pthread_setspecific(errorKey, (void *)(intptr_t)error);
}

/* Compatibility entry point used by the Apple SCLocation.c source. */
void
_SCErrorSet(int error)
{
	errorSet(error);
}

int
SCError(void)
{
	(void)pthread_once(&errorOnce, errorKeyInit);
	return (int)(intptr_t)pthread_getspecific(errorKey);
}

const char *
SCErrorString(int status)
{
	switch (status) {
	case kSCStatusOK:				return "Success!";
	case kSCStatusFailed:				return "Non-specific failure";
	case kSCStatusInvalidArgument:			return "Invalid argument";
	case kSCStatusAccessError:			return "Permission denied";
	case kSCStatusNoKey:				return "No such key";
	case kSCStatusKeyExists:			return "Key already exists";
	case kSCStatusLocked:				return "Lock already held";
	case kSCStatusNeedLock:				return "Lock required";
	case kSCStatusNoStoreSession:			return "Configuration daemon session not active";
	case kSCStatusNoStoreServer:			return "Configuration daemon not available";
	case kSCStatusNotifierActive:			return "Notifier is active";
	case kSCStatusNoPrefsSession:			return "Preferences session not active";
	case kSCStatusPrefsBusy:			return "Preferences update in progress";
	case kSCStatusNoConfigFile:			return "Configuration file not found";
	case kSCStatusNoLink:				return "No such link";
	case kSCStatusStale:				return "Stale object";
	case kSCStatusMaxLink:				return "Maximum link count exceeded";
	case kSCStatusReachabilityUnknown:		return "Reachability unknown";
	default:					return "Unknown error";
	}
}

#pragma mark -
#pragma mark Serialization & Atomic File Helpers

static CFDataRef
scSerializePlist(CFPropertyListRef obj)
{
	if (obj == NULL) return NULL;
	return CFPropertyListCreateData(NULL, obj, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
}

static CFPropertyListRef
scUnserializePlist(const void *bytes, mach_msg_type_number_t len)
{
	CFDataRef		d;
	CFPropertyListRef	plist;

	if ((bytes == NULL) || (len == 0)) return NULL;
	d = CFDataCreateWithBytesNoCopy(NULL, (const UInt8 *)bytes, (CFIndex)len, kCFAllocatorNull);
	if (d == NULL) return NULL;
	plist = CFPropertyListCreateWithData(NULL, d, kCFPropertyListImmutable, NULL, NULL);
	CFRelease(d);
	return plist;
}

static CFDataRef
scSerializeStringUTF8(CFStringRef str)
{
	if (str == NULL) return NULL;
	return CFStringCreateExternalRepresentation(NULL, str, kCFStringEncodingUTF8, 0);
}

static void
scDeallocOOL(const void *ptr, mach_msg_type_number_t cnt)
{
	if ((ptr != NULL) && (cnt > 0)) {
		(void)vm_deallocate(mach_task_self(), (vm_address_t)ptr, (vm_size_t)cnt);
	}
}

static void
scMkdirP(const char *path, mode_t mode)
{
	char	tmp[512];
	size_t	len;

	if ((path == NULL) || (path[0] == '\0')) return;
	strlcpy(tmp, path, sizeof(tmp));
	len = strlen(tmp);
	if ((len > 1) && (tmp[len - 1] == '/')) tmp[len - 1] = '\0';
	for (char *p = tmp + 1; *p != '\0'; p++) {
		if (*p == '/') {
			*p = '\0';
			(void)mkdir(tmp, mode);
			*p = '/';
		}
	}
	(void)mkdir(tmp, mode);
}

static Boolean
scAtomicWriteFile(const char *path, const void *bytes, size_t len, mode_t mode)
{
	char	dir[512];
	char	tmp[560];
	char	*slash;

	strlcpy(dir, path, sizeof(dir));
	slash = strrchr(dir, '/');
	if ((slash != NULL) && (slash != dir)) {
		*slash = '\0';
		scMkdirP(dir, 0755);
	}

	snprintf(tmp, sizeof(tmp), "%s.tmp.%d.%lu", path, (int)getpid(), (unsigned long)pthread_self());
	int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, mode ? mode : 0644);
	if (fd < 0) return FALSE;

	const uint8_t *p = (const uint8_t *)bytes;
	size_t rem = len;
	Boolean ok = TRUE;
	while (rem > 0) {
		ssize_t w = write(fd, p, rem);
		if (w <= 0) {
			ok = FALSE;
			break;
		}
		p += w;
		rem -= (size_t)w;
	}
	if (ok) {
		(void)fchmod(fd, mode ? mode : 0644);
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

#pragma mark -
#pragma mark Routing / Interface Helpers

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
					if ((ifname != NULL) && (ifnameLen >= IFNAMSIZ)) {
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
#pragma mark SCDynamicStore (Mach MIG client for configd)

const CFStringRef kSCDynamicStoreUseSessionKeys = CFSTR("UseSessionKeys");

typedef struct {
	CFRuntimeBase		cfBase;
	pthread_mutex_t		lock;
	SCDynamicStoreRef	storeRef; /* non-owning self pointer */
	CFStringRef		name;
	CFDictionaryRef		options;
	Boolean			useSessionKeys;
	SCDynamicStoreCallBack	callout;
	SCDynamicStoreContext	context;
	mach_port_t		sessionPort;
	mach_port_t		notifyPort;
	dispatch_queue_t	notifyQueue;
	dispatch_source_t	notifySource;
	CFMachPortRef		notifyCFPort;
	CFRunLoopSourceRef	notifyRls;
} eden_sc_session_t;

static pthread_once_t	kSCDynamicStoreOnce = PTHREAD_ONCE_INIT;
static CFTypeID		kSCDynamicStoreTypeID = 0;

static void
scDynamicStoreFinalize(CFTypeRef cf)
{
	eden_sc_session_t *sess = (eden_sc_session_t *)(void *)cf;

	if (sess->notifySource != NULL) {
		dispatch_source_cancel(sess->notifySource);
		dispatch_release(sess->notifySource);
		sess->notifySource = NULL;
	}
	if (sess->notifyQueue != NULL) {
		dispatch_release(sess->notifyQueue);
		sess->notifyQueue = NULL;
	}
	if (sess->notifyRls != NULL) {
		CFRunLoopSourceInvalidate(sess->notifyRls);
		CFRelease(sess->notifyRls);
		sess->notifyRls = NULL;
	}
	if (sess->notifyCFPort != NULL) {
		CFMachPortInvalidate(sess->notifyCFPort);
		CFRelease(sess->notifyCFPort);
		sess->notifyCFPort = NULL;
	}
	if (sess->sessionPort != MACH_PORT_NULL) {
		(void)mach_port_deallocate(mach_task_self(), sess->sessionPort);
		sess->sessionPort = MACH_PORT_NULL;
	}
	if (sess->notifyPort != MACH_PORT_NULL) {
		(void)mach_port_deallocate(mach_task_self(), sess->notifyPort);
		(void)mach_port_mod_refs(mach_task_self(), sess->notifyPort,
					 MACH_PORT_RIGHT_RECEIVE, -1);
		sess->notifyPort = MACH_PORT_NULL;
	}
	if ((sess->context.release != NULL) && (sess->context.info != NULL)) {
		sess->context.release(sess->context.info);
		sess->context.info = NULL;
	}
	if (sess->name != NULL) {
		CFRelease(sess->name);
		sess->name = NULL;
	}
	if (sess->options != NULL) {
		CFRelease(sess->options);
		sess->options = NULL;
	}
	pthread_mutex_destroy(&sess->lock);
}

static const CFRuntimeClass kSCDynamicStoreClass = {
	.version = 0,
	.className = "SCDynamicStore",
	.finalize = scDynamicStoreFinalize,
};

static void
scDynamicStoreRegisterClass(void)
{
	kSCDynamicStoreTypeID = _CFRuntimeRegisterClass(&kSCDynamicStoreClass);
}

CFTypeID
SCDynamicStoreGetTypeID(void)
{
	(void)pthread_once(&kSCDynamicStoreOnce, scDynamicStoreRegisterClass);
	return kSCDynamicStoreTypeID;
}

static eden_sc_session_t *
scSessionFromStore(SCDynamicStoreRef store)
{
	if (store == NULL) return NULL;
	if (CFGetTypeID(store) != SCDynamicStoreGetTypeID()) return NULL;
	return (eden_sc_session_t *)(void *)store;
}

static const char *
scServiceName(void)
{
	const char *env = getenv("CONFIGD_SERVICE_NAME");
	if ((env != NULL) && (env[0] != '\0')) return env;
	return SCD_SERVER;
}

static Boolean
scSessionConnectLocked(eden_sc_session_t *sess)
{
	mach_port_t	serverPort = MACH_PORT_NULL;
	mach_port_t	sessionPort = MACH_PORT_NULL;
	kern_return_t	kr;
	int		scStatus = kSCStatusFailed;
	CFDataRef	nameData = NULL;
	CFDataRef	optData = NULL;

	if (sess->sessionPort != MACH_PORT_NULL) return TRUE;

	kr = bootstrap_look_up(bootstrap_port, scServiceName(), &serverPort);
	if ((kr != KERN_SUCCESS) || (serverPort == MACH_PORT_NULL)) {
		errorSet(kSCStatusNoStoreServer);
		return FALSE;
	}

	nameData = scSerializeStringUTF8(sess->name ? sess->name : CFSTR("EdenSC"));
	if (sess->options != NULL) {
		optData = scSerializePlist(sess->options);
	}
	kr = configopen(serverPort,
			(xmlData_t)(nameData ? CFDataGetBytePtr(nameData) : NULL),
			(mach_msg_type_number_t)(nameData ? CFDataGetLength(nameData) : 0),
			(xmlData_t)(optData ? CFDataGetBytePtr(optData) : NULL),
			(mach_msg_type_number_t)(optData ? CFDataGetLength(optData) : 0),
			&sessionPort, &scStatus);
	if (nameData != NULL) CFRelease(nameData);
	if (optData != NULL) CFRelease(optData);
	(void)mach_port_deallocate(mach_task_self(), serverPort);

	if ((kr != KERN_SUCCESS) || (scStatus != kSCStatusOK) || (sessionPort == MACH_PORT_NULL)) {
		errorSet((kr != KERN_SUCCESS) ? kSCStatusNoStoreServer : scStatus);
		return FALSE;
	}
	sess->sessionPort = sessionPort;
	return TRUE;
}

static void
scSessionResetPortLocked(eden_sc_session_t *sess)
{
	if (sess->sessionPort != MACH_PORT_NULL) {
		(void)mach_port_deallocate(mach_task_self(), sess->sessionPort);
		sess->sessionPort = MACH_PORT_NULL;
	}
}

static Boolean
scEnsureNotifyPortLocked(eden_sc_session_t *sess)
{
	kern_return_t	kr;
	int		scStatus = kSCStatusFailed;

	if (!scSessionConnectLocked(sess)) return FALSE;
	if (sess->notifyPort == MACH_PORT_NULL) {
		kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &sess->notifyPort);
		if (kr != KERN_SUCCESS) {
			errorSet(kSCStatusFailed);
			return FALSE;
		}
		kr = mach_port_insert_right(mach_task_self(), sess->notifyPort, sess->notifyPort,
					    MACH_MSG_TYPE_MAKE_SEND);
		if (kr != KERN_SUCCESS) {
			(void)mach_port_mod_refs(mach_task_self(), sess->notifyPort,
						 MACH_PORT_RIGHT_RECEIVE, -1);
			sess->notifyPort = MACH_PORT_NULL;
			errorSet(kSCStatusFailed);
			return FALSE;
		}
	}
	kr = notifyviaport(sess->sessionPort, sess->notifyPort, 0, &scStatus);
	if ((kr != KERN_SUCCESS) || (scStatus != kSCStatusOK)) {
		errorSet((kr != KERN_SUCCESS) ? kSCStatusNoStoreServer : scStatus);
		return FALSE;
	}
	return TRUE;
}

SCDynamicStoreRef
SCDynamicStoreCreateWithOptions(CFAllocatorRef allocator,
				CFStringRef name,
				CFDictionaryRef storeOptions,
				SCDynamicStoreCallBack callout,
				SCDynamicStoreContext *context)
{
	eden_sc_session_t	*sess;
	Boolean			useSessionKeys = FALSE;

	if ((name != NULL) && (CFGetTypeID(name) != CFStringGetTypeID())) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}
	if (storeOptions != NULL) {
		if (CFGetTypeID(storeOptions) != CFDictionaryGetTypeID()) {
			errorSet(kSCStatusInvalidArgument);
			return NULL;
		}
		CFTypeRef optVal = CFDictionaryGetValue(storeOptions, kSCDynamicStoreUseSessionKeys);
		if (optVal != NULL) {
			if (CFGetTypeID(optVal) != CFBooleanGetTypeID()) {
				errorSet(kSCStatusInvalidArgument);
				return NULL;
			}
			useSessionKeys = CFBooleanGetValue((CFBooleanRef)optVal);
		}
	}
	sess = (eden_sc_session_t *)(void *)_CFRuntimeCreateInstance(
	    allocator, SCDynamicStoreGetTypeID(),
	    (CFIndex)(sizeof(*sess) - sizeof(CFRuntimeBase)), NULL);
	if (sess == NULL) {
		errorSet(kSCStatusFailed);
		return NULL;
	}
	memset((char *)sess + sizeof(CFRuntimeBase), 0, sizeof(*sess) - sizeof(CFRuntimeBase));
	pthread_mutex_init(&sess->lock, NULL);
	sess->storeRef = (SCDynamicStoreRef)(void *)sess;
	if (name != NULL) {
		sess->name = CFStringCreateCopy(allocator, name);
	}
	if (storeOptions != NULL) {
		sess->options = CFDictionaryCreateCopy(allocator, storeOptions);
	}
	sess->useSessionKeys = useSessionKeys;
	sess->callout = callout;
	if (context != NULL) {
		sess->context = *context;
		if ((context->retain != NULL) && (context->info != NULL)) {
			sess->context.info = (void *)context->retain(context->info);
		}
	}

	/* Establish configd session eagerly; tolerate deferred startup */
	pthread_mutex_lock(&sess->lock);
	(void)scSessionConnectLocked(sess);
	pthread_mutex_unlock(&sess->lock);

	errorSet(kSCStatusOK);
	return (SCDynamicStoreRef)(void *)sess;
}

SCDynamicStoreRef
SCDynamicStoreCreate(CFAllocatorRef allocator,
		     CFStringRef name,
		     SCDynamicStoreCallBack callout,
		     SCDynamicStoreContext *context)
{
	return SCDynamicStoreCreateWithOptions(allocator, name, NULL, callout, context);
}

CFPropertyListRef
SCDynamicStoreCopyValue(SCDynamicStoreRef store, CFStringRef key)
{
	eden_sc_session_t	*sess;
	CFPropertyListRef	value;

	if (store == NULL) {
		SCDynamicStoreRef tmp = SCDynamicStoreCreate(NULL, CFSTR("EdenSC.temp"), NULL, NULL);
		if (tmp == NULL) {
			return NULL;
		}
		value = SCDynamicStoreCopyValue(tmp, key);
		CFRelease(tmp);
		return value;
	}
	sess = scSessionFromStore(store);
	CFDataRef		keyData;
	xmlDataOut_t		outData = NULL;
	mach_msg_type_number_t	outCnt = 0;
	int			newInst = 0;
	int			scStatus = kSCStatusFailed;
	kern_return_t		kr;
	CFPropertyListRef	plist = NULL;

	if (sess == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return NULL;
	}
	if ((key == NULL) || (CFGetTypeID(key) != CFStringGetTypeID())) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}
	keyData = scSerializeStringUTF8(key);
	if (keyData == NULL) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}

	pthread_mutex_lock(&sess->lock);
	if (!scSessionConnectLocked(sess)) {
		pthread_mutex_unlock(&sess->lock);
		CFRelease(keyData);
		return NULL;
	}
	kr = configget(sess->sessionPort,
		       (xmlData_t)CFDataGetBytePtr(keyData),
		       (mach_msg_type_number_t)CFDataGetLength(keyData),
		       &outData, &outCnt, &newInst, &scStatus);
	if (kr != KERN_SUCCESS) {
		scSessionResetPortLocked(sess);
	}
	pthread_mutex_unlock(&sess->lock);
	CFRelease(keyData);

	if (kr != KERN_SUCCESS) {
		errorSet(kSCStatusNoStoreServer);
		return NULL;
	}
	if ((scStatus == kSCStatusOK) && (outData != NULL) && (outCnt > 0)) {
		plist = scUnserializePlist(outData, outCnt);
	}
	scDeallocOOL(outData, outCnt);
	errorSet((plist != NULL) ? kSCStatusOK : ((scStatus != kSCStatusOK) ? scStatus : kSCStatusNoKey));
	return plist;
}

Boolean
SCDynamicStoreSetValue(SCDynamicStoreRef store, CFStringRef key, CFPropertyListRef value)
{
	eden_sc_session_t	*sess = scSessionFromStore(store);
	CFDataRef		keyData, valData;
	int			newInst = 0;
	int			scStatus = kSCStatusFailed;
	kern_return_t		kr;

	if (sess == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return FALSE;
	}
	if ((key == NULL) || (CFGetTypeID(key) != CFStringGetTypeID()) || (value == NULL)) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	keyData = scSerializeStringUTF8(key);
	valData = scSerializePlist(value);
	if ((keyData == NULL) || (valData == NULL)) {
		if (keyData != NULL) CFRelease(keyData);
		if (valData != NULL) CFRelease(valData);
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}

	pthread_mutex_lock(&sess->lock);
	if (!scSessionConnectLocked(sess)) {
		pthread_mutex_unlock(&sess->lock);
		CFRelease(keyData);
		CFRelease(valData);
		return FALSE;
	}
	if (sess->useSessionKeys) {
		kr = configadd_s(sess->sessionPort,
				 (xmlData_t)CFDataGetBytePtr(keyData),
				 (mach_msg_type_number_t)CFDataGetLength(keyData),
				 (xmlData_t)CFDataGetBytePtr(valData),
				 (mach_msg_type_number_t)CFDataGetLength(valData),
				 &newInst, &scStatus);
		if ((kr == KERN_SUCCESS) && (scStatus == kSCStatusKeyExists)) {
			kr = configset(sess->sessionPort,
				       (xmlData_t)CFDataGetBytePtr(keyData),
				       (mach_msg_type_number_t)CFDataGetLength(keyData),
				       (xmlData_t)CFDataGetBytePtr(valData),
				       (mach_msg_type_number_t)CFDataGetLength(valData),
				       0, &newInst, &scStatus);
		}
	} else {
		kr = configset(sess->sessionPort,
			       (xmlData_t)CFDataGetBytePtr(keyData),
			       (mach_msg_type_number_t)CFDataGetLength(keyData),
			       (xmlData_t)CFDataGetBytePtr(valData),
			       (mach_msg_type_number_t)CFDataGetLength(valData),
			       0, &newInst, &scStatus);
	}
	if (kr != KERN_SUCCESS) {
		scSessionResetPortLocked(sess);
	}
	pthread_mutex_unlock(&sess->lock);
	CFRelease(keyData);
	CFRelease(valData);

	if (kr != KERN_SUCCESS) {
		errorSet(kSCStatusNoStoreServer);
		return FALSE;
	}
	errorSet(scStatus);
	return (scStatus == kSCStatusOK);
}

Boolean
SCDynamicStoreAddValue(SCDynamicStoreRef store, CFStringRef key, CFPropertyListRef value)
{
	eden_sc_session_t	*sess = scSessionFromStore(store);
	CFDataRef		keyData, valData;
	int			newInst = 0;
	int			scStatus = kSCStatusFailed;
	kern_return_t		kr;

	if (sess == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return FALSE;
	}
	if ((key == NULL) || (CFGetTypeID(key) != CFStringGetTypeID()) || (value == NULL)) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	keyData = scSerializeStringUTF8(key);
	valData = scSerializePlist(value);
	if ((keyData == NULL) || (valData == NULL)) {
		if (keyData != NULL) CFRelease(keyData);
		if (valData != NULL) CFRelease(valData);
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}

	pthread_mutex_lock(&sess->lock);
	if (!scSessionConnectLocked(sess)) {
		pthread_mutex_unlock(&sess->lock);
		CFRelease(keyData);
		CFRelease(valData);
		return FALSE;
	}
	if (sess->useSessionKeys) {
		kr = configadd_s(sess->sessionPort,
				 (xmlData_t)CFDataGetBytePtr(keyData),
				 (mach_msg_type_number_t)CFDataGetLength(keyData),
				 (xmlData_t)CFDataGetBytePtr(valData),
				 (mach_msg_type_number_t)CFDataGetLength(valData),
				 &newInst, &scStatus);
	} else {
		kr = configadd(sess->sessionPort,
			       (xmlData_t)CFDataGetBytePtr(keyData),
			       (mach_msg_type_number_t)CFDataGetLength(keyData),
			       (xmlData_t)CFDataGetBytePtr(valData),
			       (mach_msg_type_number_t)CFDataGetLength(valData),
			       &newInst, &scStatus);
	}
	if (kr != KERN_SUCCESS) {
		scSessionResetPortLocked(sess);
	}
	pthread_mutex_unlock(&sess->lock);
	CFRelease(keyData);
	CFRelease(valData);

	if (kr != KERN_SUCCESS) {
		errorSet(kSCStatusNoStoreServer);
		return FALSE;
	}
	errorSet(scStatus);
	return (scStatus == kSCStatusOK);
}

Boolean
SCDynamicStoreAddTemporaryValue(SCDynamicStoreRef store, CFStringRef key, CFPropertyListRef value)
{
	eden_sc_session_t	*sess = scSessionFromStore(store);
	CFDataRef		keyData, valData;
	int			newInst = 0;
	int			scStatus = kSCStatusFailed;
	kern_return_t		kr;

	if (sess == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return FALSE;
	}
	if ((key == NULL) || (CFGetTypeID(key) != CFStringGetTypeID()) || (value == NULL)) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	keyData = scSerializeStringUTF8(key);
	valData = scSerializePlist(value);
	if ((keyData == NULL) || (valData == NULL)) {
		if (keyData != NULL) CFRelease(keyData);
		if (valData != NULL) CFRelease(valData);
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}

	pthread_mutex_lock(&sess->lock);
	if (!scSessionConnectLocked(sess)) {
		pthread_mutex_unlock(&sess->lock);
		CFRelease(keyData);
		CFRelease(valData);
		return FALSE;
	}
	kr = configadd_s(sess->sessionPort,
			 (xmlData_t)CFDataGetBytePtr(keyData),
			 (mach_msg_type_number_t)CFDataGetLength(keyData),
			 (xmlData_t)CFDataGetBytePtr(valData),
			 (mach_msg_type_number_t)CFDataGetLength(valData),
			 &newInst, &scStatus);
	if (kr != KERN_SUCCESS) {
		scSessionResetPortLocked(sess);
	}
	pthread_mutex_unlock(&sess->lock);
	CFRelease(keyData);
	CFRelease(valData);

	if (kr != KERN_SUCCESS) {
		errorSet(kSCStatusNoStoreServer);
		return FALSE;
	}
	errorSet(scStatus);
	return (scStatus == kSCStatusOK);
}

Boolean
SCDynamicStoreRemoveValue(SCDynamicStoreRef store, CFStringRef key)
{
	eden_sc_session_t	*sess = scSessionFromStore(store);
	CFDataRef		keyData;
	int			scStatus = kSCStatusFailed;
	kern_return_t		kr;

	if (sess == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return FALSE;
	}
	if ((key == NULL) || (CFGetTypeID(key) != CFStringGetTypeID())) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	keyData = scSerializeStringUTF8(key);
	if (keyData == NULL) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}

	pthread_mutex_lock(&sess->lock);
	if (!scSessionConnectLocked(sess)) {
		pthread_mutex_unlock(&sess->lock);
		CFRelease(keyData);
		return FALSE;
	}
	kr = configremove(sess->sessionPort,
			  (xmlData_t)CFDataGetBytePtr(keyData),
			  (mach_msg_type_number_t)CFDataGetLength(keyData),
			  &scStatus);
	if (kr != KERN_SUCCESS) {
		scSessionResetPortLocked(sess);
	}
	pthread_mutex_unlock(&sess->lock);
	CFRelease(keyData);

	if (kr != KERN_SUCCESS) {
		errorSet(kSCStatusNoStoreServer);
		return FALSE;
	}
	errorSet(scStatus);
	return (scStatus == kSCStatusOK);
}

Boolean
SCDynamicStoreNotifyValue(SCDynamicStoreRef store, CFStringRef key)
{
	eden_sc_session_t	*sess = scSessionFromStore(store);
	CFDataRef		keyData;
	int			scStatus = kSCStatusFailed;
	kern_return_t		kr;

	if (sess == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return FALSE;
	}
	if ((key == NULL) || (CFGetTypeID(key) != CFStringGetTypeID())) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	keyData = scSerializeStringUTF8(key);
	if (keyData == NULL) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}

	pthread_mutex_lock(&sess->lock);
	if (!scSessionConnectLocked(sess)) {
		pthread_mutex_unlock(&sess->lock);
		CFRelease(keyData);
		return FALSE;
	}
	kr = confignotify(sess->sessionPort,
			  (xmlData_t)CFDataGetBytePtr(keyData),
			  (mach_msg_type_number_t)CFDataGetLength(keyData),
			  &scStatus);
	if (kr != KERN_SUCCESS) {
		scSessionResetPortLocked(sess);
	}
	pthread_mutex_unlock(&sess->lock);
	CFRelease(keyData);

	if (kr != KERN_SUCCESS) {
		errorSet(kSCStatusNoStoreServer);
		return FALSE;
	}
	errorSet(scStatus);
	return (scStatus == kSCStatusOK);
}

CFArrayRef
SCDynamicStoreCopyKeyList(SCDynamicStoreRef store, CFStringRef pattern)
{
	eden_sc_session_t	*sess = scSessionFromStore(store);
	CFDataRef		patData = NULL;
	xmlDataOut_t		outData = NULL;
	mach_msg_type_number_t	outCnt = 0;
	int			scStatus = kSCStatusFailed;
	kern_return_t		kr;
	CFArrayRef		arr = NULL;

	if (sess == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return NULL;
	}
	if (pattern != NULL) {
		if (CFGetTypeID(pattern) != CFStringGetTypeID()) {
			errorSet(kSCStatusInvalidArgument);
			return NULL;
		}
		patData = scSerializeStringUTF8(pattern);
	}

	pthread_mutex_lock(&sess->lock);
	if (!scSessionConnectLocked(sess)) {
		pthread_mutex_unlock(&sess->lock);
		if (patData != NULL) CFRelease(patData);
		return NULL;
	}
	kr = configlist(sess->sessionPort,
			(xmlData_t)(patData ? CFDataGetBytePtr(patData) : NULL),
			(mach_msg_type_number_t)(patData ? CFDataGetLength(patData) : 0),
			(patData != NULL && CFDataGetLength(patData) > 0) ? 1 : 0,
			&outData, &outCnt, &scStatus);
	if (kr != KERN_SUCCESS) {
		scSessionResetPortLocked(sess);
	}
	pthread_mutex_unlock(&sess->lock);
	if (patData != NULL) CFRelease(patData);

	if (kr != KERN_SUCCESS) {
		errorSet(kSCStatusNoStoreServer);
		return NULL;
	}
	if ((scStatus == kSCStatusOK) && (outData != NULL) && (outCnt > 0)) {
		CFPropertyListRef pl = scUnserializePlist(outData, outCnt);
		if ((pl != NULL) && (CFGetTypeID(pl) == CFArrayGetTypeID())) {
			arr = (CFArrayRef)pl;
		} else if (pl != NULL) {
			CFRelease(pl);
		}
	}
	scDeallocOOL(outData, outCnt);
	errorSet((arr != NULL) ? kSCStatusOK : scStatus);
	return arr;
}

CFDictionaryRef
SCDynamicStoreCopyMultiple(SCDynamicStoreRef store, CFArrayRef keys, CFArrayRef patterns)
{
	eden_sc_session_t	*sess = scSessionFromStore(store);
	CFDataRef		kd = NULL, pd = NULL;
	xmlDataOut_t		outData = NULL;
	mach_msg_type_number_t	outCnt = 0;
	int			scStatus = kSCStatusFailed;
	kern_return_t		kr;
	CFMutableDictionaryRef	result = NULL;

	if (sess == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return NULL;
	}
	if (keys != NULL) kd = scSerializePlist(keys);
	if (patterns != NULL) pd = scSerializePlist(patterns);

	pthread_mutex_lock(&sess->lock);
	if (!scSessionConnectLocked(sess)) {
		pthread_mutex_unlock(&sess->lock);
		if (kd != NULL) CFRelease(kd);
		if (pd != NULL) CFRelease(pd);
		return NULL;
	}
	kr = configget_m(sess->sessionPort,
			 (xmlData_t)(kd ? CFDataGetBytePtr(kd) : NULL),
			 (mach_msg_type_number_t)(kd ? CFDataGetLength(kd) : 0),
			 (xmlData_t)(pd ? CFDataGetBytePtr(pd) : NULL),
			 (mach_msg_type_number_t)(pd ? CFDataGetLength(pd) : 0),
			 &outData, &outCnt, &scStatus);
	if (kr != KERN_SUCCESS) {
		scSessionResetPortLocked(sess);
	}
	pthread_mutex_unlock(&sess->lock);
	if (kd != NULL) CFRelease(kd);
	if (pd != NULL) CFRelease(pd);

	if (kr != KERN_SUCCESS) {
		errorSet(kSCStatusNoStoreServer);
		return NULL;
	}
	if ((scStatus == kSCStatusOK) && (outData != NULL) && (outCnt > 0)) {
		CFPropertyListRef pl = scUnserializePlist(outData, outCnt);
		if ((pl != NULL) && (CFGetTypeID(pl) == CFDictionaryGetTypeID())) {
			CFDictionaryRef raw = (CFDictionaryRef)pl;
			CFIndex n = CFDictionaryGetCount(raw);
			result = CFDictionaryCreateMutable(NULL, n,
							   &kCFTypeDictionaryKeyCallBacks,
							   &kCFTypeDictionaryValueCallBacks);
			if (n > 0) {
				const void **ks = malloc((size_t)n * sizeof(void *));
				const void **vs = malloc((size_t)n * sizeof(void *));
				if ((ks != NULL) && (vs != NULL)) {
					CFDictionaryGetKeysAndValues(raw, ks, vs);
					for (CFIndex i = 0; i < n; i++) {
						if (CFGetTypeID(vs[i]) == CFDataGetTypeID()) {
							CFDataRef vd = (CFDataRef)vs[i];
							CFPropertyListRef val = scUnserializePlist(
								CFDataGetBytePtr(vd),
								(mach_msg_type_number_t)CFDataGetLength(vd));
							if (val != NULL) {
								CFDictionarySetValue(result, ks[i], val);
								CFRelease(val);
							}
						}
					}
				}
				free(ks);
				free(vs);
			}
			CFRelease(pl);
		} else if (pl != NULL) {
			CFRelease(pl);
		}
	}
	scDeallocOOL(outData, outCnt);
	errorSet((result != NULL) ? kSCStatusOK : scStatus);
	return result;
}

Boolean
SCDynamicStoreSetMultiple(SCDynamicStoreRef store,
			  CFDictionaryRef keysToSet,
			  CFArrayRef keysToRemove,
			  CFArrayRef keysToNotify)
{
	eden_sc_session_t	*sess = scSessionFromStore(store);
	CFMutableDictionaryRef	encoded = NULL;
	CFDataRef		sd = NULL, rd = NULL, nd = NULL;
	int			scStatus = kSCStatusFailed;
	kern_return_t		kr;

	if (sess == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return FALSE;
	}
	if (keysToSet != NULL) {
		CFIndex n = CFDictionaryGetCount(keysToSet);
		encoded = CFDictionaryCreateMutable(NULL, n,
						    &kCFTypeDictionaryKeyCallBacks,
						    &kCFTypeDictionaryValueCallBacks);
		if (n > 0) {
			const void **ks = malloc((size_t)n * sizeof(void *));
			const void **vs = malloc((size_t)n * sizeof(void *));
			if ((ks != NULL) && (vs != NULL)) {
				CFDictionaryGetKeysAndValues(keysToSet, ks, vs);
				for (CFIndex i = 0; i < n; i++) {
					CFDataRef vd = scSerializePlist(vs[i]);
					if (vd != NULL) {
						CFDictionarySetValue(encoded, ks[i], vd);
						CFRelease(vd);
					}
				}
			}
			free(ks);
			free(vs);
		}
		sd = scSerializePlist(encoded);
		CFRelease(encoded);
	}
	if (keysToRemove != NULL) rd = scSerializePlist(keysToRemove);
	if (keysToNotify != NULL) nd = scSerializePlist(keysToNotify);

	pthread_mutex_lock(&sess->lock);
	if (!scSessionConnectLocked(sess)) {
		pthread_mutex_unlock(&sess->lock);
		if (sd != NULL) CFRelease(sd);
		if (rd != NULL) CFRelease(rd);
		if (nd != NULL) CFRelease(nd);
		return FALSE;
	}
	kr = configset_m(sess->sessionPort,
			 (xmlData_t)(sd ? CFDataGetBytePtr(sd) : NULL),
			 (mach_msg_type_number_t)(sd ? CFDataGetLength(sd) : 0),
			 (xmlData_t)(rd ? CFDataGetBytePtr(rd) : NULL),
			 (mach_msg_type_number_t)(rd ? CFDataGetLength(rd) : 0),
			 (xmlData_t)(nd ? CFDataGetBytePtr(nd) : NULL),
			 (mach_msg_type_number_t)(nd ? CFDataGetLength(nd) : 0),
			 &scStatus);
	if (kr != KERN_SUCCESS) {
		scSessionResetPortLocked(sess);
	}
	pthread_mutex_unlock(&sess->lock);
	if (sd != NULL) CFRelease(sd);
	if (rd != NULL) CFRelease(rd);
	if (nd != NULL) CFRelease(nd);

	if (kr != KERN_SUCCESS) {
		errorSet(kSCStatusNoStoreServer);
		return FALSE;
	}
	errorSet(scStatus);
	return (scStatus == kSCStatusOK);
}

Boolean
SCDynamicStoreSetNotificationKeys(SCDynamicStoreRef store, CFArrayRef keys, CFArrayRef patterns)
{
	eden_sc_session_t	*sess = scSessionFromStore(store);
	CFDataRef		kd = NULL, pd = NULL;
	int			scStatus = kSCStatusFailed;
	kern_return_t		kr;

	if (sess == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return FALSE;
	}
	if (keys != NULL) kd = scSerializePlist(keys);
	if (patterns != NULL) pd = scSerializePlist(patterns);

	pthread_mutex_lock(&sess->lock);
	if (!scSessionConnectLocked(sess)) {
		pthread_mutex_unlock(&sess->lock);
		if (kd != NULL) CFRelease(kd);
		if (pd != NULL) CFRelease(pd);
		return FALSE;
	}
	kr = notifyset(sess->sessionPort,
		       (xmlData_t)(kd ? CFDataGetBytePtr(kd) : NULL),
		       (mach_msg_type_number_t)(kd ? CFDataGetLength(kd) : 0),
		       (xmlData_t)(pd ? CFDataGetBytePtr(pd) : NULL),
		       (mach_msg_type_number_t)(pd ? CFDataGetLength(pd) : 0),
		       &scStatus);
	if (kr != KERN_SUCCESS) {
		scSessionResetPortLocked(sess);
	}
	pthread_mutex_unlock(&sess->lock);
	if (kd != NULL) CFRelease(kd);
	if (pd != NULL) CFRelease(pd);

	if (kr != KERN_SUCCESS) {
		errorSet(kSCStatusNoStoreServer);
		return FALSE;
	}
	errorSet(scStatus);
	return (scStatus == kSCStatusOK);
}

CFArrayRef
SCDynamicStoreCopyNotifiedKeys(SCDynamicStoreRef store)
{
	eden_sc_session_t	*sess = scSessionFromStore(store);
	xmlDataOut_t		outData = NULL;
	mach_msg_type_number_t	outCnt = 0;
	int			scStatus = kSCStatusFailed;
	kern_return_t		kr;
	CFArrayRef		arr = NULL;

	if (sess == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return NULL;
	}
	pthread_mutex_lock(&sess->lock);
	if (!scSessionConnectLocked(sess)) {
		pthread_mutex_unlock(&sess->lock);
		return NULL;
	}
	kr = notifychanges(sess->sessionPort, &outData, &outCnt, &scStatus);
	if (kr != KERN_SUCCESS) {
		scSessionResetPortLocked(sess);
	}
	pthread_mutex_unlock(&sess->lock);

	if (kr != KERN_SUCCESS) {
		errorSet(kSCStatusNoStoreServer);
		return NULL;
	}
	if ((scStatus == kSCStatusOK) && (outData != NULL) && (outCnt > 0)) {
		CFPropertyListRef pl = scUnserializePlist(outData, outCnt);
		if ((pl != NULL) && (CFGetTypeID(pl) == CFArrayGetTypeID())) {
			arr = (CFArrayRef)pl;
		} else if (pl != NULL) {
			CFRelease(pl);
		}
	}
	scDeallocOOL(outData, outCnt);
	errorSet((arr != NULL) ? kSCStatusOK : scStatus);
	return arr;
}

static void
scDeliverNotification(eden_sc_session_t *sess)
{
	SCDynamicStoreCallBack	cb;
	SCDynamicStoreRef	store;
	void			*info;
	CFArrayRef		changed;

	pthread_mutex_lock(&sess->lock);
	if ((sess->notifyQueue == NULL) && (sess->notifyRls == NULL)) {
		pthread_mutex_unlock(&sess->lock);
		return;
	}
	cb = sess->callout;
	store = sess->storeRef;
	info = sess->context.info;
	pthread_mutex_unlock(&sess->lock);

	changed = SCDynamicStoreCopyNotifiedKeys(store);
	if ((changed != NULL) && (CFArrayGetCount(changed) > 0) && (cb != NULL)) {
		cb(store, changed, info);
	}
	if (changed != NULL) CFRelease(changed);
}

static void
scDrainNotifyPort(mach_port_t port)
{
	struct {
		mach_msg_header_t	hdr;
		uint8_t			trailer[64];
	} msg;

	for (;;) {
		kern_return_t kr = mach_msg(&msg.hdr,
					    MACH_RCV_MSG | MACH_RCV_TIMEOUT,
					    0, sizeof(msg), port, 0, MACH_PORT_NULL);
		if (kr != KERN_SUCCESS) break;
	}
}

Boolean
SCDynamicStoreSetDispatchQueue(SCDynamicStoreRef store, dispatch_queue_t queue)
{
	eden_sc_session_t *sess = scSessionFromStore(store);

	if (sess == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return FALSE;
	}

	pthread_mutex_lock(&sess->lock);
	if (sess->notifySource != NULL) {
		dispatch_source_cancel(sess->notifySource);
		dispatch_release(sess->notifySource);
		sess->notifySource = NULL;
	}
	if (sess->notifyQueue != NULL) {
		dispatch_release(sess->notifyQueue);
		sess->notifyQueue = NULL;
	}

	if (queue == NULL) {
		if (sess->sessionPort != MACH_PORT_NULL) {
			int st = 0;
			(void)notifycancel(sess->sessionPort, &st);
		}
		pthread_mutex_unlock(&sess->lock);
		errorSet(kSCStatusOK);
		return TRUE;
	}

	if (!scEnsureNotifyPortLocked(sess)) {
		pthread_mutex_unlock(&sess->lock);
		return FALSE;
	}

	dispatch_retain(queue);
	sess->notifyQueue = queue;
	mach_port_t nport = sess->notifyPort;
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_MACH_RECV, nport, 0, queue);
	if (src == NULL) {
		dispatch_release(queue);
		sess->notifyQueue = NULL;
		pthread_mutex_unlock(&sess->lock);
		errorSet(kSCStatusFailed);
		return FALSE;
	}
	CFRetain(store);
	dispatch_source_set_event_handler(src, ^{
		if (dispatch_source_testcancel(src)) return;
		scDrainNotifyPort(nport);
		scDeliverNotification(sess);
	});
	dispatch_source_set_cancel_handler(src, ^{
		CFRelease(store);
	});
	sess->notifySource = src;
	dispatch_resume(src);
	pthread_mutex_unlock(&sess->lock);

	errorSet(kSCStatusOK);
	return TRUE;
}

static void
scMachPortCallBack(CFMachPortRef port, void *msg, CFIndex size, void *info)
{
	eden_sc_session_t *sess = (eden_sc_session_t *)info;

	(void)port;
	(void)msg;
	(void)size;
	if (sess != NULL) {
		scDeliverNotification(sess);
	}
}

CFRunLoopSourceRef
SCDynamicStoreCreateRunLoopSource(CFAllocatorRef allocator, SCDynamicStoreRef store, CFIndex order)
{
	eden_sc_session_t	*sess = scSessionFromStore(store);
	CFMachPortContext	mpCtx;
	Boolean			shouldFreeInfo = FALSE;
	CFMachPortRef		mp;
	CFRunLoopSourceRef	rls;

	if (sess == NULL) {
		errorSet(kSCStatusNoStoreSession);
		return NULL;
	}

	pthread_mutex_lock(&sess->lock);
	if (!scEnsureNotifyPortLocked(sess)) {
		pthread_mutex_unlock(&sess->lock);
		return NULL;
	}
	if (sess->notifyRls != NULL) {
		rls = (CFRunLoopSourceRef)CFRetain(sess->notifyRls);
		pthread_mutex_unlock(&sess->lock);
		errorSet(kSCStatusOK);
		return rls;
	}

	memset(&mpCtx, 0, sizeof(mpCtx));
	mpCtx.version = 0;
	mpCtx.info = sess;
	mp = CFMachPortCreateWithPort(allocator, sess->notifyPort, scMachPortCallBack, &mpCtx, &shouldFreeInfo);
	if (mp == NULL) {
		pthread_mutex_unlock(&sess->lock);
		errorSet(kSCStatusFailed);
		return NULL;
	}
	rls = CFMachPortCreateRunLoopSource(allocator, mp, order);
	if (rls == NULL) {
		CFRelease(mp);
		pthread_mutex_unlock(&sess->lock);
		errorSet(kSCStatusFailed);
		return NULL;
	}
	sess->notifyCFPort = mp;
	sess->notifyRls = (CFRunLoopSourceRef)CFRetain(rls);
	pthread_mutex_unlock(&sess->lock);

	errorSet(kSCStatusOK);
	return rls;
}

#pragma mark -
#pragma mark SCDynamicStoreKey Helpers

CFStringRef
SCDynamicStoreKeyCreateNetworkGlobalEntity(CFAllocatorRef allocator, CFStringRef domain, CFStringRef entity)
{
	return CFStringCreateWithFormat(allocator, NULL, CFSTR("%@/Network/Global/%@"), domain, entity);
}

CFStringRef
SCDynamicStoreKeyCreateNetworkInterface(CFAllocatorRef allocator, CFStringRef domain)
{
	return CFStringCreateWithFormat(allocator, NULL, CFSTR("%@/Network/Interface"), domain);
}

CFStringRef
SCDynamicStoreKeyCreateNetworkInterfaceEntity(CFAllocatorRef allocator,
					      CFStringRef domain,
					      CFStringRef ifname,
					      CFStringRef entity)
{
	if (entity != NULL) {
		return CFStringCreateWithFormat(allocator, NULL, CFSTR("%@/Network/Interface/%@/%@"),
						domain, ifname, entity);
	}
	return CFStringCreateWithFormat(allocator, NULL, CFSTR("%@/Network/Interface/%@"), domain, ifname);
}

CFStringRef
SCDynamicStoreKeyCreateNetworkServiceEntity(CFAllocatorRef allocator,
					    CFStringRef domain,
					    CFStringRef serviceID,
					    CFStringRef entity)
{
	if (entity != NULL) {
		return CFStringCreateWithFormat(allocator, NULL, CFSTR("%@/Network/Service/%@/%@"),
						domain, serviceID, entity);
	}
	return CFStringCreateWithFormat(allocator, NULL, CFSTR("%@/Network/Service/%@"), domain, serviceID);
}

CFStringRef
SCDynamicStoreKeyCreateComputerName(CFAllocatorRef allocator)
{
	return CFStringCreateWithFormat(allocator, NULL, CFSTR("Setup:/System"));
}

CFStringRef
SCDynamicStoreKeyCreateConsoleUser(CFAllocatorRef allocator)
{
	return CFStringCreateWithFormat(allocator, NULL, CFSTR("State:/Users/ConsoleUser"));
}

CFStringRef
SCDynamicStoreKeyCreateHostNames(CFAllocatorRef allocator)
{
	return CFStringCreateWithFormat(allocator, NULL, CFSTR("Setup:/Network/HostNames"));
}

CFStringRef
SCDynamicStoreKeyCreateProxies(CFAllocatorRef allocator)
{
	return CFStringCreateWithFormat(allocator, NULL, CFSTR("State:/Network/Global/Proxies"));
}

#pragma mark -
#pragma mark SCDynamicStoreCopySpecific

static CFPropertyListRef
scCopyValueOrTemp(SCDynamicStoreRef store, CFStringRef key)
{
	if (store != NULL) {
		return SCDynamicStoreCopyValue(store, key);
	}
	SCDynamicStoreRef tmp = SCDynamicStoreCreate(NULL, CFSTR("EdenSC.temp"), NULL, NULL);
	if (tmp == NULL) return NULL;
	CFPropertyListRef val = SCDynamicStoreCopyValue(tmp, key);
	CFRelease(tmp);
	return val;
}

static CFPropertyListRef
copyPreferencesPlist(const char *path)
{
	int			fd;
	struct stat		st;
	char			*buf;
	CFDataRef		data;
	CFPropertyListRef	plist;

	fd = open(path, O_RDONLY);
	if (fd < 0) return NULL;
	if ((fstat(fd, &st) != 0) || (st.st_size <= 0) || (st.st_size > 16 * 1024 * 1024)) {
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
preferencesNestedValue(CFDictionaryRef prefs, const char * const *components, int count)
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
	CFPropertyListRef	val = scCopyValueOrTemp(store, CFSTR("Setup:/System"));

	if ((val != NULL) && (CFGetTypeID(val) == CFDictionaryGetTypeID())) {
		CFTypeRef cn = CFDictionaryGetValue((CFDictionaryRef)val, CFSTR("ComputerName"));
		if ((cn != NULL) && (CFGetTypeID(cn) == CFStringGetTypeID())) {
			name = (CFStringRef)CFRetain(cn);
			if (nameEncoding != NULL) *nameEncoding = CFStringGetSystemEncoding();
		}
	}
	if (val != NULL) CFRelease(val);

	if (name == NULL) {
		CFPropertyListRef prefs = copyPreferencesPlist("/Library/Preferences/SystemConfiguration/preferences.plist");
		if ((prefs != NULL) && (CFGetTypeID(prefs) == CFDictionaryGetTypeID())) {
			CFTypeRef dict = preferencesNestedValue((CFDictionaryRef)prefs, path, 2);
			if ((dict != NULL) && (CFGetTypeID(dict) == CFDictionaryGetTypeID())) {
				CFTypeRef value = CFDictionaryGetValue((CFDictionaryRef)dict, CFSTR("ComputerName"));
				if ((value != NULL) && (CFGetTypeID(value) == CFStringGetTypeID())) {
					name = (CFStringRef)CFRetain(value);
				}
				if (nameEncoding != NULL) {
					CFNumberRef num = CFDictionaryGetValue((CFDictionaryRef)dict, CFSTR("ComputerNameEncoding"));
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
	}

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
	CFPropertyListRef	val = scCopyValueOrTemp(store, CFSTR("Setup:/Network/HostNames"));

	if ((val != NULL) && (CFGetTypeID(val) == CFDictionaryGetTypeID())) {
		CFTypeRef ln = CFDictionaryGetValue((CFDictionaryRef)val, CFSTR("LocalHostName"));
		if ((ln != NULL) && (CFGetTypeID(ln) == CFStringGetTypeID())) {
			name = (CFStringRef)CFRetain(ln);
		}
	}
	if (val != NULL) CFRelease(val);

	if (name == NULL) {
		CFPropertyListRef prefs = copyPreferencesPlist("/Library/Preferences/SystemConfiguration/preferences.plist");
		if ((prefs != NULL) && (CFGetTypeID(prefs) == CFDictionaryGetTypeID())) {
			CFTypeRef dict = preferencesNestedValue((CFDictionaryRef)prefs, path, 3);
			if ((dict != NULL) && (CFGetTypeID(dict) == CFDictionaryGetTypeID())) {
				CFTypeRef value = CFDictionaryGetValue((CFDictionaryRef)dict, CFSTR("LocalHostName"));
				if ((value != NULL) && (CFGetTypeID(value) == CFStringGetTypeID())) {
					name = (CFStringRef)CFRetain(value);
				}
			}
		}
		if (prefs != NULL) CFRelease(prefs);
	}

	if (name == NULL) {
		char host[256];
		if ((gethostname(host, sizeof(host)) == 0) && (host[0] != '\0')) {
			host[sizeof(host) - 1] = '\0';
			char *dot = strchr(host, '.');
			if (dot != NULL) *dot = '\0';
			if (host[0] != '\0') name = CFStringCreateWithCString(NULL, host, kCFStringEncodingUTF8);
		}
	}
	errorSet((name != NULL) ? kSCStatusOK : kSCStatusNoKey);
	return name;
}

CFDictionaryRef
SCDynamicStoreCopyProxies(SCDynamicStoreRef store)
{
	CFPropertyListRef val = scCopyValueOrTemp(store, CFSTR("State:/Network/Global/Proxies"));
	if ((val != NULL) && (CFGetTypeID(val) == CFDictionaryGetTypeID())) {
		errorSet(kSCStatusOK);
		return (CFDictionaryRef)val;
	}
	if (val != NULL) CFRelease(val);

	CFMutableDictionaryRef dict = CFDictionaryCreateMutable(NULL, 0,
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
	CFPropertyListRef val = scCopyValueOrTemp(store, CFSTR("State:/Users/ConsoleUser"));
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
			CFRelease(val);
			errorSet(kSCStatusOK);
			return res;
		}
	}
	if (val != NULL) CFRelease(val);

	uid_t resolvedUid = getuid();
	gid_t resolvedGid = getgid();
	char resolvedName[256] = "";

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
					if ((getpwnam_r(line, &pw, pwbuf, sizeof(pwbuf), &pwp) == 0) && (pwp != NULL)) {
						strlcpy(resolvedName, pwp->pw_name, sizeof(resolvedName));
						resolvedUid = pwp->pw_uid;
						resolvedGid = pwp->pw_gid;
					}
				}
			}
			fclose(fp);
		}
		if ((resolvedName[0] == '\0') && (lwSt.st_uid != 0)) {
			resolvedUid = lwSt.st_uid;
		}
	}

	if (resolvedName[0] == '\0') {
		setutxent();
		struct utmpx *ut;
		while ((ut = getutxent()) != NULL) {
			if ((ut->ut_type == USER_PROCESS) && (ut->ut_user[0] != '\0') &&
			    ((strcmp(ut->ut_line, "console") == 0) || (strncmp(ut->ut_line, "tty", 3) == 0))) {
				struct passwd pw, *pwp = NULL;
				char pwbuf[1024];
				if ((getpwnam_r(ut->ut_user, &pw, pwbuf, sizeof(pwbuf), &pwp) == 0) && (pwp != NULL)) {
					strlcpy(resolvedName, pwp->pw_name, sizeof(resolvedName));
					resolvedUid = pwp->pw_uid;
					resolvedGid = pwp->pw_gid;
					break;
				}
			}
		}
		endutxent();
	}

	if (resolvedName[0] == '\0') {
		struct stat conSt;
		if ((stat("/dev/console", &conSt) == 0) && (conSt.st_uid != 0)) {
			resolvedUid = conSt.st_uid;
		}
		struct passwd pw, *pwp = NULL;
		char pwbuf[1024];
		if ((getpwuid_r(resolvedUid, &pw, pwbuf, sizeof(pwbuf), &pwp) == 0) && (pwp != NULL)) {
			strlcpy(resolvedName, pwp->pw_name, sizeof(resolvedName));
			resolvedUid = pwp->pw_uid;
			resolvedGid = pwp->pw_gid;
		} else {
			const char *envUser = getenv("USER");
			if ((envUser != NULL) && (envUser[0] != '\0')) {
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

#pragma mark -
#pragma mark SCNetworkReachability (Event-Driven PF_ROUTE + SCDynamicStore)

enum {
	reachKindName = 0,
	reachKindAddress = 1,
	reachKindAddressPair = 2
};

typedef struct {
	CFRuntimeBase			cfBase;
	pthread_mutex_t			lock;
	SCNetworkReachabilityRef	targetRef; /* non-owning self pointer */
	int				kind;
	char				name[256];
	struct sockaddr_storage		localAddr;
	Boolean				haveLocalAddr;
	struct sockaddr_storage		remoteAddr;
	Boolean				haveRemoteAddr;
	SCNetworkReachabilityCallBack	callout;
	SCNetworkReachabilityContext	context;
	SCNetworkReachabilityFlags	lastFlags;
	Boolean				haveLastFlags;
	dispatch_queue_t		queue;
	int				rtFd;
	dispatch_source_t		rtSource;
	SCDynamicStoreRef		ds;
	CFSocketRef			rtSock;
	CFRunLoopSourceRef		rtRls;
	CFRunLoopSourceRef		dsRls;
} eden_reach_t;

static pthread_once_t	kSCReachabilityOnce = PTHREAD_ONCE_INIT;
static CFTypeID		kSCReachabilityTypeID = 0;

static void
scReachabilityFinalize(CFTypeRef cf)
{
	eden_reach_t *r = (eden_reach_t *)(void *)cf;

	if (r->rtSource != NULL) {
		dispatch_source_cancel(r->rtSource);
		dispatch_release(r->rtSource);
		r->rtSource = NULL;
		r->rtFd = -1;
	}
	if (r->rtRls != NULL) {
		CFRunLoopSourceInvalidate(r->rtRls);
		CFRelease(r->rtRls);
		r->rtRls = NULL;
	}
	if (r->rtSock != NULL) {
		CFSocketInvalidate(r->rtSock);
		CFRelease(r->rtSock);
		r->rtSock = NULL;
	}
	if (r->dsRls != NULL) {
		CFRunLoopSourceInvalidate(r->dsRls);
		CFRelease(r->dsRls);
		r->dsRls = NULL;
	}
	if (r->ds != NULL) {
		(void)SCDynamicStoreSetDispatchQueue(r->ds, NULL);
		CFRelease(r->ds);
		r->ds = NULL;
	}
	if (r->queue != NULL) {
		dispatch_release(r->queue);
		r->queue = NULL;
	}
	if ((r->context.release != NULL) && (r->context.info != NULL)) {
		r->context.release(r->context.info);
		r->context.info = NULL;
	}
	pthread_mutex_destroy(&r->lock);
}

static const CFRuntimeClass kSCReachabilityClass = {
	.version = 0,
	.className = "SCNetworkReachability",
	.finalize = scReachabilityFinalize,
};

static void
scReachabilityRegisterClass(void)
{
	kSCReachabilityTypeID = _CFRuntimeRegisterClass(&kSCReachabilityClass);
}

CFTypeID
SCNetworkReachabilityGetTypeID(void)
{
	(void)pthread_once(&kSCReachabilityOnce, scReachabilityRegisterClass);
	return kSCReachabilityTypeID;
}

static eden_reach_t *
reachFromTarget(SCNetworkReachabilityRef target)
{
	if (target == NULL) return NULL;
	if (CFGetTypeID(target) != SCNetworkReachabilityGetTypeID()) return NULL;
	return (eden_reach_t *)(void *)target;
}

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

static int
resolveBounded(const char *name, int timeoutMs, struct addrinfo **res, Boolean *outTimedOut)
{
	struct resolveJob	*job;
	struct timespec		deadline;
	pthread_t		thread;
	int			rc = EAI_AGAIN;

	*res = NULL;
	if (outTimedOut != NULL) *outTimedOut = FALSE;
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
		pthread_detach(thread);
		pthread_mutex_unlock(&job->lock);
		if (outTimedOut != NULL) *outTimedOut = TRUE;
	}
	return rc;
}

static SCNetworkReachabilityRef
reachAlloc(CFAllocatorRef allocator, eden_reach_t **outState)
{
	eden_reach_t *r;

	r = (eden_reach_t *)(void *)_CFRuntimeCreateInstance(
	    allocator, SCNetworkReachabilityGetTypeID(),
	    (CFIndex)(sizeof(*r) - sizeof(CFRuntimeBase)), NULL);
	if (r == NULL) {
		errorSet(kSCStatusFailed);
		return NULL;
	}
	memset((char *)r + sizeof(CFRuntimeBase), 0, sizeof(*r) - sizeof(CFRuntimeBase));
	pthread_mutex_init(&r->lock, NULL);
	r->targetRef = (SCNetworkReachabilityRef)(void *)r;
	r->rtFd = -1;
	*outState = r;
	return (SCNetworkReachabilityRef)(void *)r;
}

SCNetworkReachabilityRef
SCNetworkReachabilityCreateWithName(CFAllocatorRef allocator, const char *nodename)
{
	eden_reach_t			*r = NULL;
	SCNetworkReachabilityRef	ref;

	if ((nodename == NULL) || (nodename[0] == '\0')) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}
	ref = reachAlloc(allocator, &r);
	if (ref == NULL) return NULL;
	r->kind = reachKindName;
	strlcpy(r->name, nodename, sizeof(r->name));
	errorSet(kSCStatusOK);
	return ref;
}

SCNetworkReachabilityRef
SCNetworkReachabilityCreateWithAddress(CFAllocatorRef allocator, const struct sockaddr *address)
{
	eden_reach_t			*r = NULL;
	SCNetworkReachabilityRef	ref;
	size_t				addrLen;

	if ((address == NULL) ||
	    ((address->sa_family != AF_INET) && (address->sa_family != AF_INET6))) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}
	addrLen = (address->sa_family == AF_INET) ? sizeof(struct sockaddr_in) : sizeof(struct sockaddr_in6);
	ref = reachAlloc(allocator, &r);
	if (ref == NULL) return NULL;
	r->kind = reachKindAddress;
	memcpy(&r->remoteAddr, address, addrLen);
	r->haveRemoteAddr = TRUE;
	errorSet(kSCStatusOK);
	return ref;
}

SCNetworkReachabilityRef
SCNetworkReachabilityCreateWithAddressPair(CFAllocatorRef allocator,
					   const struct sockaddr *localAddress,
					   const struct sockaddr *remoteAddress)
{
	eden_reach_t			*r = NULL;
	SCNetworkReachabilityRef	ref;

	if ((localAddress == NULL) && (remoteAddress == NULL)) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}
	if ((localAddress != NULL) &&
	    (localAddress->sa_family != AF_INET) && (localAddress->sa_family != AF_INET6)) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}
	if ((remoteAddress != NULL) &&
	    (remoteAddress->sa_family != AF_INET) && (remoteAddress->sa_family != AF_INET6)) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}
	ref = reachAlloc(allocator, &r);
	if (ref == NULL) return NULL;
	r->kind = reachKindAddressPair;
	if (localAddress != NULL) {
		size_t len = (localAddress->sa_family == AF_INET) ? sizeof(struct sockaddr_in) : sizeof(struct sockaddr_in6);
		memcpy(&r->localAddr, localAddress, len);
		r->haveLocalAddr = TRUE;
	}
	if (remoteAddress != NULL) {
		size_t len = (remoteAddress->sa_family == AF_INET) ? sizeof(struct sockaddr_in) : sizeof(struct sockaddr_in6);
		memcpy(&r->remoteAddr, remoteAddress, len);
		r->haveRemoteAddr = TRUE;
	}
	errorSet(kSCStatusOK);
	return ref;
}

static SCNetworkReachabilityFlags
flagsForAddress(const struct sockaddr *address)
{
	struct ifaddrs			*ifs = NULL;
	SCNetworkReachabilityFlags	flags = 0;
	Boolean				isLocal = FALSE;

	if (isLoopbackAddress(address)) {
		return (kSCNetworkReachabilityFlagsReachable |
			kSCNetworkReachabilityFlagsIsLocalAddress |
			kSCNetworkReachabilityFlagsIsDirect);
	}
	if (getifaddrs(&ifs) == 0) {
		for (struct ifaddrs *ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
			if ((ifa->ifa_addr != NULL) && ((ifa->ifa_flags & IFF_UP) != 0) &&
			    sameAddress(address, ifa->ifa_addr)) {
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
		flags = 0;
	}
	if (ifs != NULL) freeifaddrs(ifs);
	return flags;
}

Boolean
SCNetworkReachabilityGetFlags(SCNetworkReachabilityRef target, SCNetworkReachabilityFlags *flags)
{
	eden_reach_t			*r = reachFromTarget(target);
	SCNetworkReachabilityFlags	value = 0;

	if ((r == NULL) || (flags == NULL)) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	if ((r->kind == reachKindAddress) || (r->kind == reachKindAddressPair)) {
		const struct sockaddr *sa = r->haveRemoteAddr
			? (const struct sockaddr *)&r->remoteAddr
			: (const struct sockaddr *)&r->localAddr;
		if (sa != NULL) {
			value = flagsForAddress(sa);
		}
	} else {
		struct addrinfo *res = NULL;
		Boolean timedOut = FALSE;
		int rc = resolveBounded(r->name, 250, &res, &timedOut);
		if ((rc == 0) && (res != NULL)) {
			value = flagsForAddress(res->ai_addr);
			freeaddrinfo(res);
		} else if (timedOut) {
			/* Lookup timed out before DNS answered; do not claim reachable. */
			value = 0;
		} else {
			/* Lookup failed (e.g., EAI_NONAME); host is not reachable. */
			value = 0;
		}
	}
	*flags = value;
	errorSet(kSCStatusOK);
	return TRUE;
}

Boolean
SCNetworkReachabilitySetCallback(SCNetworkReachabilityRef target,
				 SCNetworkReachabilityCallBack callout,
				 SCNetworkReachabilityContext *context)
{
	eden_reach_t *r = reachFromTarget(target);

	if (r == NULL) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	pthread_mutex_lock(&r->lock);
	if ((r->context.release != NULL) && (r->context.info != NULL)) {
		r->context.release(r->context.info);
	}
	memset(&r->context, 0, sizeof(r->context));
	r->callout = callout;
	if (context != NULL) {
		r->context = *context;
		if ((context->retain != NULL) && (context->info != NULL)) {
			r->context.info = (void *)context->retain(context->info);
		}
	}
	pthread_mutex_unlock(&r->lock);
	errorSet(kSCStatusOK);
	return TRUE;
}

static void
reachEvaluateAndNotify(eden_reach_t *r)
{
	SCNetworkReachabilityFlags	newFlags = 0;
	SCNetworkReachabilityCallBack	cb = NULL;
	SCNetworkReachabilityRef	target = NULL;
	void				*info = NULL;
	void				(*infoRelease)(const void *) = NULL;
	Boolean				changed = FALSE;

	if (!SCNetworkReachabilityGetFlags(r->targetRef, &newFlags)) return;

	pthread_mutex_lock(&r->lock);
	if ((r->queue == NULL) && (r->rtRls == NULL) && (r->dsRls == NULL)) {
		pthread_mutex_unlock(&r->lock);
		return;
	}
	if (!r->haveLastFlags || (newFlags != r->lastFlags)) {
		r->lastFlags = newFlags;
		r->haveLastFlags = TRUE;
		cb = r->callout;
		target = r->targetRef;
		info = r->context.info;
		if ((info != NULL) && (r->context.retain != NULL) && (r->context.release != NULL)) {
			info = (void *)r->context.retain(info);
			infoRelease = r->context.release;
		}
		changed = TRUE;
	}
	pthread_mutex_unlock(&r->lock);

	if (changed && (cb != NULL)) {
		cb(target, newFlags, info);
	}
	if ((infoRelease != NULL) && (info != NULL)) {
		infoRelease(info);
	}
}

static void
reachStoreCallback(SCDynamicStoreRef store, CFArrayRef changedKeys, void *info)
{
	eden_reach_t *r = (eden_reach_t *)info;

	(void)store;
	(void)changedKeys;
	if (r != NULL) {
		reachEvaluateAndNotify(r);
	}
}

static SCDynamicStoreRef
reachCreateStore(eden_reach_t *r, Boolean retainTarget)
{
	SCDynamicStoreContext	ctx;
	SCDynamicStoreRef	ds;
	CFStringRef		pats[2] = {
		CFSTR("State:/Network/Global/.*"),
		CFSTR("State:/Network/Interface/.*/.*")
	};
	CFArrayRef		patArr;

	memset(&ctx, 0, sizeof(ctx));
	ctx.info = r;
	if (retainTarget) {
		ctx.retain = CFRetain;
		ctx.release = CFRelease;
	}
	ds = SCDynamicStoreCreate(NULL, CFSTR("SCNetworkReachability"), reachStoreCallback, &ctx);
	if (ds == NULL) return NULL;
	patArr = CFArrayCreate(NULL, (const void **)pats, 2, &kCFTypeArrayCallBacks);
	if (patArr != NULL) {
		(void)SCDynamicStoreSetNotificationKeys(ds, NULL, patArr);
		CFRelease(patArr);
	}
	return ds;
}

Boolean
SCNetworkReachabilitySetDispatchQueue(SCNetworkReachabilityRef target, dispatch_queue_t queue)
{
	eden_reach_t *r = reachFromTarget(target);

	if (r == NULL) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}

	pthread_mutex_lock(&r->lock);
	if (r->rtSource != NULL) {
		dispatch_source_cancel(r->rtSource);
		dispatch_release(r->rtSource);
		r->rtSource = NULL;
		r->rtFd = -1;
	}
	if (r->ds != NULL) {
		(void)SCDynamicStoreSetDispatchQueue(r->ds, NULL);
		CFRelease(r->ds);
		r->ds = NULL;
	}
	if (r->queue != NULL) {
		dispatch_release(r->queue);
		r->queue = NULL;
	}

	if (queue == NULL) {
		pthread_mutex_unlock(&r->lock);
		errorSet(kSCStatusOK);
		return TRUE;
	}

	/* Record baseline flags before arming PF_ROUTE + SCDynamicStore */
	SCNetworkReachabilityFlags initFlags = 0;
	pthread_mutex_unlock(&r->lock);
	if (SCNetworkReachabilityGetFlags(target, &initFlags)) {
		pthread_mutex_lock(&r->lock);
		r->lastFlags = initFlags;
		r->haveLastFlags = TRUE;
	} else {
		pthread_mutex_lock(&r->lock);
	}

	dispatch_retain(queue);
	r->queue = queue;

	int rtFd = socket(PF_ROUTE, SOCK_RAW, 0);
	if (rtFd >= 0) {
		int fl = fcntl(rtFd, F_GETFL, 0);
		if (fl >= 0) (void)fcntl(rtFd, F_SETFL, fl | O_NONBLOCK);
		r->rtFd = rtFd;
		dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, (uintptr_t)rtFd, 0, queue);
		if (src != NULL) {
			CFRetain(target);
			dispatch_source_set_event_handler(src, ^{
				if (dispatch_source_testcancel(src)) return;
				char buf[2048];
				while (read(rtFd, buf, sizeof(buf)) > 0) {
					/* drain routing messages */
				}
				reachEvaluateAndNotify(r);
			});
			dispatch_source_set_cancel_handler(src, ^{
				close(rtFd);
				CFRelease(target);
			});
			r->rtSource = src;
			dispatch_resume(src);
		} else {
			close(rtFd);
			r->rtFd = -1;
		}
	}

	r->ds = reachCreateStore(r, TRUE);
	if (r->ds != NULL) {
		if (!SCDynamicStoreSetDispatchQueue(r->ds, queue)) {
			CFRelease(r->ds);
			r->ds = NULL;
		}
	}
	pthread_mutex_unlock(&r->lock);

	errorSet(kSCStatusOK);
	return TRUE;
}

static void
reachSocketCallBack(CFSocketRef s, CFSocketCallBackType type, CFDataRef addr, const void *data, void *info)
{
	eden_reach_t *r = (eden_reach_t *)info;

	(void)type;
	(void)addr;
	(void)data;
	if (s != NULL) {
		int fd = CFSocketGetNative(s);
		char buf[2048];
		while (read(fd, buf, sizeof(buf)) > 0) {
			/* drain routing messages */
		}
	}
	if (r != NULL) {
		reachEvaluateAndNotify(r);
	}
}

Boolean
SCNetworkReachabilityScheduleWithRunLoop(SCNetworkReachabilityRef target,
					 CFRunLoopRef runLoop,
					 CFStringRef runLoopMode)
{
	eden_reach_t *r = reachFromTarget(target);

	if ((r == NULL) || (runLoop == NULL) || (runLoopMode == NULL)) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}

	SCNetworkReachabilityFlags initFlags = 0;
	if (SCNetworkReachabilityGetFlags(target, &initFlags)) {
		pthread_mutex_lock(&r->lock);
		r->lastFlags = initFlags;
		r->haveLastFlags = TRUE;
	} else {
		pthread_mutex_lock(&r->lock);
	}

	if (r->rtSock == NULL) {
		int rtFd = socket(PF_ROUTE, SOCK_RAW, 0);
		if (rtFd >= 0) {
			int fl = fcntl(rtFd, F_GETFL, 0);
			if (fl >= 0) (void)fcntl(rtFd, F_SETFL, fl | O_NONBLOCK);
			CFSocketContext sctx;
			memset(&sctx, 0, sizeof(sctx));
			sctx.info = r;
			r->rtSock = CFSocketCreateWithNative(NULL, rtFd, kCFSocketReadCallBack, reachSocketCallBack, &sctx);
			if (r->rtSock != NULL) {
				r->rtRls = CFSocketCreateRunLoopSource(NULL, r->rtSock, 0);
			} else {
				close(rtFd);
			}
		}
	}
	if (r->rtRls != NULL) {
		CFRunLoopAddSource(runLoop, r->rtRls, runLoopMode);
	}

	if (r->ds == NULL) {
		r->ds = reachCreateStore(r, FALSE);
		if (r->ds != NULL) {
			r->dsRls = SCDynamicStoreCreateRunLoopSource(NULL, r->ds, 0);
		}
	}
	if (r->dsRls != NULL) {
		CFRunLoopAddSource(runLoop, r->dsRls, runLoopMode);
	}
	pthread_mutex_unlock(&r->lock);

	errorSet(kSCStatusOK);
	return TRUE;
}

Boolean
SCNetworkReachabilityUnscheduleFromRunLoop(SCNetworkReachabilityRef target,
					   CFRunLoopRef runLoop,
					   CFStringRef runLoopMode)
{
	eden_reach_t *r = reachFromTarget(target);

	if ((r == NULL) || (runLoop == NULL) || (runLoopMode == NULL)) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	pthread_mutex_lock(&r->lock);
	if (r->rtRls != NULL) {
		CFRunLoopRemoveSource(runLoop, r->rtRls, runLoopMode);
	}
	if (r->dsRls != NULL) {
		CFRunLoopRemoveSource(runLoop, r->dsRls, runLoopMode);
	}
	pthread_mutex_unlock(&r->lock);
	errorSet(kSCStatusOK);
	return TRUE;
}

#pragma mark -
#pragma mark SCPreferences (Atomic Plist Persistence)

#define SC_PREFS_DIR		"/Library/Preferences/SystemConfiguration"
#define SC_PREFS_DEFAULT_FILE	"/Library/Preferences/SystemConfiguration/preferences.plist"

typedef struct {
	CFRuntimeBase		cfBase;
	pthread_mutex_t		lock;
	SCPreferencesRef	prefsRef; /* non-owning self pointer */
	char			path[512];
	char			lockPath[540];
	int			lockFd;
	Boolean			dirty;
	CFMutableDictionaryRef	data;
	SCPreferencesCallBack	callout;
	SCPreferencesContext	context;
	dispatch_queue_t	queue;
} eden_prefs_t;

static pthread_once_t	kSCPreferencesOnce = PTHREAD_ONCE_INIT;
static CFTypeID		kSCPreferencesTypeID = 0;

static void
scPreferencesFinalize(CFTypeRef cf)
{
	eden_prefs_t *p = (eden_prefs_t *)(void *)cf;

	if (p->lockFd >= 0) {
		(void)flock(p->lockFd, LOCK_UN);
		close(p->lockFd);
		p->lockFd = -1;
	}
	if (p->queue != NULL) {
		dispatch_release(p->queue);
		p->queue = NULL;
	}
	if (p->data != NULL) {
		CFRelease(p->data);
		p->data = NULL;
	}
	if ((p->context.release != NULL) && (p->context.info != NULL)) {
		p->context.release(p->context.info);
		p->context.info = NULL;
	}
	pthread_mutex_destroy(&p->lock);
}

static const CFRuntimeClass kSCPreferencesClass = {
	.version = 0,
	.className = "SCPreferences",
	.finalize = scPreferencesFinalize,
};

static void
scPreferencesRegisterClass(void)
{
	kSCPreferencesTypeID = _CFRuntimeRegisterClass(&kSCPreferencesClass);
}

CFTypeID
SCPreferencesGetTypeID(void)
{
	(void)pthread_once(&kSCPreferencesOnce, scPreferencesRegisterClass);
	return kSCPreferencesTypeID;
}

static eden_prefs_t *
prefsFromRef(SCPreferencesRef prefs)
{
	if (prefs == NULL) return NULL;
	if (CFGetTypeID(prefs) != SCPreferencesGetTypeID()) return NULL;
	return (eden_prefs_t *)(void *)prefs;
}

static void
prefsLoadFromDiskLocked(eden_prefs_t *p)
{
	if (p->data != NULL) {
		CFRelease(p->data);
		p->data = NULL;
	}
	CFPropertyListRef pl = copyPreferencesPlist(p->path);
	if ((pl != NULL) && (CFGetTypeID(pl) == CFDictionaryGetTypeID())) {
		p->data = CFDictionaryCreateMutableCopy(NULL, 0, (CFDictionaryRef)pl);
	}
	if (pl != NULL) CFRelease(pl);
	if (p->data == NULL) {
		p->data = CFDictionaryCreateMutable(NULL, 0,
						    &kCFTypeDictionaryKeyCallBacks,
						    &kCFTypeDictionaryValueCallBacks);
	}
	p->dirty = FALSE;
}

SCPreferencesRef
SCPreferencesCreate(CFAllocatorRef allocator, CFStringRef name, CFStringRef prefsID)
{
	eden_prefs_t *p;

	if (name == NULL) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}
	p = (eden_prefs_t *)(void *)_CFRuntimeCreateInstance(
	    allocator, SCPreferencesGetTypeID(),
	    (CFIndex)(sizeof(*p) - sizeof(CFRuntimeBase)), NULL);
	if (p == NULL) {
		errorSet(kSCStatusFailed);
		return NULL;
	}
	memset((char *)p + sizeof(CFRuntimeBase), 0, sizeof(*p) - sizeof(CFRuntimeBase));
	pthread_mutex_init(&p->lock, NULL);
	p->prefsRef = (SCPreferencesRef)(void *)p;
	p->lockFd = -1;

	if (prefsID == NULL) {
		strlcpy(p->path, SC_PREFS_DEFAULT_FILE, sizeof(p->path));
	} else {
		char idbuf[400];
		if (!CFStringGetCString(prefsID, idbuf, sizeof(idbuf), kCFStringEncodingUTF8) || idbuf[0] == '\0') {
			strlcpy(p->path, SC_PREFS_DEFAULT_FILE, sizeof(p->path));
		} else if (idbuf[0] == '/') {
			strlcpy(p->path, idbuf, sizeof(p->path));
		} else {
			snprintf(p->path, sizeof(p->path), "%s/%s", SC_PREFS_DIR, idbuf);
		}
	}
	snprintf(p->lockPath, sizeof(p->lockPath), "%s.lock", p->path);

	prefsLoadFromDiskLocked(p);

	errorSet(kSCStatusOK);
	return (SCPreferencesRef)(void *)p;
}

SCPreferencesRef
SCPreferencesCreateWithAuthorization(CFAllocatorRef allocator,
				     CFStringRef name,
				     CFStringRef prefsID,
				     AuthorizationRef authorization)
{
	(void)authorization;
	return SCPreferencesCreate(allocator, name, prefsID);
}

Boolean
SCPreferencesLock(SCPreferencesRef prefs, Boolean wait)
{
	eden_prefs_t *p = prefsFromRef(prefs);

	if (p == NULL) {
		errorSet(kSCStatusNoPrefsSession);
		return FALSE;
	}
	pthread_mutex_lock(&p->lock);
	if (p->lockFd >= 0) {
		pthread_mutex_unlock(&p->lock);
		errorSet(kSCStatusLocked);
		return FALSE;
	}
	char dir[512];
	strlcpy(dir, p->lockPath, sizeof(dir));
	char *slash = strrchr(dir, '/');
	if ((slash != NULL) && (slash != dir)) {
		*slash = '\0';
		scMkdirP(dir, 0755);
	}
	int fd = open(p->lockPath, O_RDWR | O_CREAT, 0644);
	if (fd < 0) {
		pthread_mutex_unlock(&p->lock);
		errorSet(kSCStatusAccessError);
		return FALSE;
	}
	int op = LOCK_EX | (wait ? 0 : LOCK_NB);
	if (flock(fd, op) != 0) {
		close(fd);
		pthread_mutex_unlock(&p->lock);
		errorSet(kSCStatusPrefsBusy);
		return FALSE;
	}
	p->lockFd = fd;
	pthread_mutex_unlock(&p->lock);
	errorSet(kSCStatusOK);
	return TRUE;
}

Boolean
SCPreferencesUnlock(SCPreferencesRef prefs)
{
	eden_prefs_t *p = prefsFromRef(prefs);

	if (p == NULL) {
		errorSet(kSCStatusNoPrefsSession);
		return FALSE;
	}
	pthread_mutex_lock(&p->lock);
	if (p->lockFd < 0) {
		pthread_mutex_unlock(&p->lock);
		errorSet(kSCStatusNeedLock);
		return FALSE;
	}
	(void)flock(p->lockFd, LOCK_UN);
	close(p->lockFd);
	p->lockFd = -1;
	pthread_mutex_unlock(&p->lock);
	errorSet(kSCStatusOK);
	return TRUE;
}

CFPropertyListRef
SCPreferencesGetValue(SCPreferencesRef prefs, CFStringRef key)
{
	eden_prefs_t *p = prefsFromRef(prefs);

	if (p == NULL) {
		errorSet(kSCStatusNoPrefsSession);
		return NULL;
	}
	if ((key == NULL) || (CFGetTypeID(key) != CFStringGetTypeID())) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}
	pthread_mutex_lock(&p->lock);
	CFPropertyListRef val = (p->data != NULL) ? CFDictionaryGetValue(p->data, key) : NULL;
	pthread_mutex_unlock(&p->lock);
	errorSet((val != NULL) ? kSCStatusOK : kSCStatusNoKey);
	return val;
}

Boolean
SCPreferencesSetValue(SCPreferencesRef prefs, CFStringRef key, CFPropertyListRef value)
{
	eden_prefs_t *p = prefsFromRef(prefs);

	if (p == NULL) {
		errorSet(kSCStatusNoPrefsSession);
		return FALSE;
	}
	if ((key == NULL) || (CFGetTypeID(key) != CFStringGetTypeID()) || (value == NULL)) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	pthread_mutex_lock(&p->lock);
	CFDictionarySetValue(p->data, key, value);
	p->dirty = TRUE;
	pthread_mutex_unlock(&p->lock);
	errorSet(kSCStatusOK);
	return TRUE;
}

Boolean
SCPreferencesAddValue(SCPreferencesRef prefs, CFStringRef key, CFPropertyListRef value)
{
	eden_prefs_t *p = prefsFromRef(prefs);

	if (p == NULL) {
		errorSet(kSCStatusNoPrefsSession);
		return FALSE;
	}
	if ((key == NULL) || (CFGetTypeID(key) != CFStringGetTypeID()) || (value == NULL)) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	pthread_mutex_lock(&p->lock);
	if (CFDictionaryContainsKey(p->data, key)) {
		pthread_mutex_unlock(&p->lock);
		errorSet(kSCStatusKeyExists);
		return FALSE;
	}
	CFDictionarySetValue(p->data, key, value);
	p->dirty = TRUE;
	pthread_mutex_unlock(&p->lock);
	errorSet(kSCStatusOK);
	return TRUE;
}

Boolean
SCPreferencesRemoveValue(SCPreferencesRef prefs, CFStringRef key)
{
	eden_prefs_t *p = prefsFromRef(prefs);

	if (p == NULL) {
		errorSet(kSCStatusNoPrefsSession);
		return FALSE;
	}
	if ((key == NULL) || (CFGetTypeID(key) != CFStringGetTypeID())) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	pthread_mutex_lock(&p->lock);
	if (!CFDictionaryContainsKey(p->data, key)) {
		pthread_mutex_unlock(&p->lock);
		errorSet(kSCStatusNoKey);
		return FALSE;
	}
	CFDictionaryRemoveValue(p->data, key);
	p->dirty = TRUE;
	pthread_mutex_unlock(&p->lock);
	errorSet(kSCStatusOK);
	return TRUE;
}

CFArrayRef
SCPreferencesCopyKeyList(SCPreferencesRef prefs)
{
	eden_prefs_t *p = prefsFromRef(prefs);

	if (p == NULL) {
		errorSet(kSCStatusNoPrefsSession);
		return NULL;
	}
	pthread_mutex_lock(&p->lock);
	CFIndex n = CFDictionaryGetCount(p->data);
	CFMutableArrayRef arr = CFArrayCreateMutable(NULL, n, &kCFTypeArrayCallBacks);
	if (n > 0) {
		const void **keys = malloc((size_t)n * sizeof(void *));
		if (keys != NULL) {
			CFDictionaryGetKeysAndValues(p->data, keys, NULL);
			for (CFIndex i = 0; i < n; i++) CFArrayAppendValue(arr, keys[i]);
			free(keys);
		}
	}
	pthread_mutex_unlock(&p->lock);
	errorSet(kSCStatusOK);
	return arr;
}

CFDataRef
SCPreferencesGetSignature(SCPreferencesRef prefs)
{
	eden_prefs_t	*p = prefsFromRef(prefs);
	struct stat	st;

	if (p == NULL) {
		errorSet(kSCStatusNoPrefsSession);
		return NULL;
	}
	memset(&st, 0, sizeof(st));
	(void)stat(p->path, &st);
	uint64_t sig[3] = { (uint64_t)st.st_ino, (uint64_t)st.st_mtime, (uint64_t)st.st_size };
	errorSet(kSCStatusOK);
	return CFDataCreate(NULL, (const UInt8 *)sig, sizeof(sig));
}

Boolean
SCPreferencesCommitChanges(SCPreferencesRef prefs)
{
	eden_prefs_t *p = prefsFromRef(prefs);

	if (p == NULL) {
		errorSet(kSCStatusNoPrefsSession);
		return FALSE;
	}
	pthread_mutex_lock(&p->lock);
	CFDataRef xml = CFPropertyListCreateData(NULL, p->data, kCFPropertyListXMLFormat_v1_0, 0, NULL);
	if (xml == NULL) {
		pthread_mutex_unlock(&p->lock);
		errorSet(kSCStatusFailed);
		return FALSE;
	}
	Boolean ok = scAtomicWriteFile(p->path, CFDataGetBytePtr(xml), (size_t)CFDataGetLength(xml), 0644);
	CFRelease(xml);
	if (ok) p->dirty = FALSE;
	SCPreferencesCallBack cb = p->callout;
	void *info = p->context.info;
	pthread_mutex_unlock(&p->lock);

	if (ok && (cb != NULL)) {
		cb(prefs, kSCPreferencesNotificationCommit, info);
	}
	errorSet(ok ? kSCStatusOK : kSCStatusAccessError);
	return ok;
}

Boolean
SCPreferencesApplyChanges(SCPreferencesRef prefs)
{
	eden_prefs_t *p = prefsFromRef(prefs);

	if (p == NULL) {
		errorSet(kSCStatusNoPrefsSession);
		return FALSE;
	}
	SCDynamicStoreRef ds = SCDynamicStoreCreate(NULL, CFSTR("SCPreferencesApply"), NULL, NULL);
	if (ds != NULL) {
		(void)SCDynamicStoreNotifyValue(ds, CFSTR("Setup:/"));
		CFRelease(ds);
	}
	pthread_mutex_lock(&p->lock);
	SCPreferencesCallBack cb = p->callout;
	void *info = p->context.info;
	pthread_mutex_unlock(&p->lock);
	if (cb != NULL) {
		cb(prefs, kSCPreferencesNotificationApply, info);
	}
	errorSet(kSCStatusOK);
	return TRUE;
}

void
SCPreferencesSynchronize(SCPreferencesRef prefs)
{
	eden_prefs_t *p = prefsFromRef(prefs);

	if (p == NULL) {
		errorSet(kSCStatusNoPrefsSession);
		return;
	}
	pthread_mutex_lock(&p->lock);
	prefsLoadFromDiskLocked(p);
	pthread_mutex_unlock(&p->lock);
	errorSet(kSCStatusOK);
}

Boolean
SCPreferencesSetCallback(SCPreferencesRef prefs,
			 SCPreferencesCallBack callout,
			 SCPreferencesContext *context)
{
	eden_prefs_t *p = prefsFromRef(prefs);

	if (p == NULL) {
		errorSet(kSCStatusNoPrefsSession);
		return FALSE;
	}
	pthread_mutex_lock(&p->lock);
	if ((p->context.release != NULL) && (p->context.info != NULL)) {
		p->context.release(p->context.info);
	}
	memset(&p->context, 0, sizeof(p->context));
	p->callout = callout;
	if (context != NULL) {
		p->context = *context;
		if ((context->retain != NULL) && (context->info != NULL)) {
			p->context.info = (void *)context->retain(context->info);
		}
	}
	pthread_mutex_unlock(&p->lock);
	errorSet(kSCStatusOK);
	return TRUE;
}

Boolean
SCPreferencesScheduleWithRunLoop(SCPreferencesRef prefs, CFRunLoopRef runLoop, CFStringRef runLoopMode)
{
	(void)runLoop;
	(void)runLoopMode;
	if (prefsFromRef(prefs) == NULL) {
		errorSet(kSCStatusNoPrefsSession);
		return FALSE;
	}
	errorSet(kSCStatusOK);
	return TRUE;
}

Boolean
SCPreferencesUnscheduleFromRunLoop(SCPreferencesRef prefs, CFRunLoopRef runLoop, CFStringRef runLoopMode)
{
	(void)runLoop;
	(void)runLoopMode;
	if (prefsFromRef(prefs) == NULL) {
		errorSet(kSCStatusNoPrefsSession);
		return FALSE;
	}
	errorSet(kSCStatusOK);
	return TRUE;
}

Boolean
SCPreferencesSetDispatchQueue(SCPreferencesRef prefs, dispatch_queue_t queue)
{
	eden_prefs_t *p = prefsFromRef(prefs);

	if (p == NULL) {
		errorSet(kSCStatusNoPrefsSession);
		return FALSE;
	}
	pthread_mutex_lock(&p->lock);
	if (p->queue != NULL) {
		dispatch_release(p->queue);
		p->queue = NULL;
	}
	if (queue != NULL) {
		dispatch_retain(queue);
		p->queue = queue;
	}
	pthread_mutex_unlock(&p->lock);
	errorSet(kSCStatusOK);
	return TRUE;
}

static CFMutableDictionaryRef
prefsTraversePathLocked(eden_prefs_t *p, CFStringRef path, Boolean create, CFStringRef *outLeafKey)
{
	CFArrayRef		parts = CFStringCreateArrayBySeparatingStrings(NULL, path, CFSTR("/"));
	CFMutableDictionaryRef	cur = p->data;
	CFIndex			n;

	*outLeafKey = NULL;
	if (parts == NULL) return NULL;
	n = CFArrayGetCount(parts);

	CFMutableArrayRef comps = CFArrayCreateMutable(NULL, n, &kCFTypeArrayCallBacks);
	for (CFIndex i = 0; i < n; i++) {
		CFStringRef c = (CFStringRef)CFArrayGetValueAtIndex(parts, i);
		if (CFStringGetLength(c) > 0) CFArrayAppendValue(comps, c);
	}
	CFRelease(parts);

	CFIndex cnt = CFArrayGetCount(comps);
	if (cnt == 0) {
		CFRelease(comps);
		return cur;
	}

	for (CFIndex i = 0; i < cnt - 1; i++) {
		CFStringRef c = (CFStringRef)CFArrayGetValueAtIndex(comps, i);
		CFTypeRef next = CFDictionaryGetValue(cur, c);
		if ((next == NULL) || (CFGetTypeID(next) != CFDictionaryGetTypeID())) {
			if (!create) {
				CFRelease(comps);
				return NULL;
			}
			CFMutableDictionaryRef sub = CFDictionaryCreateMutable(NULL, 0,
									       &kCFTypeDictionaryKeyCallBacks,
									       &kCFTypeDictionaryValueCallBacks);
			CFDictionarySetValue(cur, c, sub);
			CFRelease(sub);
			cur = (CFMutableDictionaryRef)CFDictionaryGetValue(cur, c);
		} else {
			CFMutableDictionaryRef m = CFDictionaryCreateMutableCopy(NULL, 0, (CFDictionaryRef)next);
			CFDictionarySetValue(cur, c, m);
			CFRelease(m);
			cur = (CFMutableDictionaryRef)CFDictionaryGetValue(cur, c);
		}
	}
	*outLeafKey = (CFStringRef)CFRetain(CFArrayGetValueAtIndex(comps, cnt - 1));
	CFRelease(comps);
	return cur;
}

CFDictionaryRef
SCPreferencesPathGetValue(SCPreferencesRef prefs, CFStringRef path)
{
	eden_prefs_t *p = prefsFromRef(prefs);

	if ((p == NULL) || (path == NULL)) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}
	pthread_mutex_lock(&p->lock);
	CFStringRef leaf = NULL;
	CFMutableDictionaryRef parent = prefsTraversePathLocked(p, path, FALSE, &leaf);
	CFDictionaryRef res = NULL;
	if (parent != NULL) {
		CFTypeRef v = (leaf != NULL) ? CFDictionaryGetValue(parent, leaf) : parent;
		if ((v != NULL) && (CFGetTypeID(v) == CFDictionaryGetTypeID())) {
			res = (CFDictionaryRef)v;
		}
	}
	if (leaf != NULL) CFRelease(leaf);
	pthread_mutex_unlock(&p->lock);
	errorSet((res != NULL) ? kSCStatusOK : kSCStatusNoKey);
	return res;
}

Boolean
SCPreferencesPathSetValue(SCPreferencesRef prefs, CFStringRef path, CFDictionaryRef value)
{
	eden_prefs_t *p = prefsFromRef(prefs);

	if ((p == NULL) || (path == NULL) || (value == NULL)) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	pthread_mutex_lock(&p->lock);
	CFStringRef leaf = NULL;
	CFMutableDictionaryRef parent = prefsTraversePathLocked(p, path, TRUE, &leaf);
	Boolean ok = FALSE;
	if ((parent != NULL) && (leaf != NULL)) {
		CFDictionarySetValue(parent, leaf, value);
		p->dirty = TRUE;
		ok = TRUE;
	}
	if (leaf != NULL) CFRelease(leaf);
	pthread_mutex_unlock(&p->lock);
	errorSet(ok ? kSCStatusOK : kSCStatusInvalidArgument);
	return ok;
}

Boolean
SCPreferencesPathRemoveValue(SCPreferencesRef prefs, CFStringRef path)
{
	eden_prefs_t *p = prefsFromRef(prefs);

	if ((p == NULL) || (path == NULL)) {
		errorSet(kSCStatusInvalidArgument);
		return FALSE;
	}
	pthread_mutex_lock(&p->lock);
	CFStringRef leaf = NULL;
	CFMutableDictionaryRef parent = prefsTraversePathLocked(p, path, FALSE, &leaf);
	Boolean ok = FALSE;
	if ((parent != NULL) && (leaf != NULL) && CFDictionaryContainsKey(parent, leaf)) {
		CFDictionaryRemoveValue(parent, leaf);
		p->dirty = TRUE;
		ok = TRUE;
	}
	if (leaf != NULL) CFRelease(leaf);
	pthread_mutex_unlock(&p->lock);
	errorSet(ok ? kSCStatusOK : kSCStatusNoKey);
	return ok;
}

CFStringRef
SCPreferencesPathCreateUniqueChild(SCPreferencesRef prefs, CFStringRef prefix)
{
	eden_prefs_t *p = prefsFromRef(prefs);

	if ((p == NULL) || (prefix == NULL)) {
		errorSet(kSCStatusInvalidArgument);
		return NULL;
	}
	CFUUIDRef uuid = CFUUIDCreate(NULL);
	CFStringRef uuidStr = CFUUIDCreateString(NULL, uuid);
	CFRelease(uuid);
	CFStringRef full = CFStringCreateWithFormat(NULL, NULL, CFSTR("%@/%@"), prefix, uuidStr);
	CFRelease(uuidStr);

	CFMutableDictionaryRef empty = CFDictionaryCreateMutable(NULL, 0,
								 &kCFTypeDictionaryKeyCallBacks,
								 &kCFTypeDictionaryValueCallBacks);
	Boolean ok = SCPreferencesPathSetValue(prefs, full, empty);
	CFRelease(empty);
	if (!ok) {
		CFRelease(full);
		return NULL;
	}
	errorSet(kSCStatusOK);
	return full;
}

static CFMutableDictionaryRef
prefsCopySectionMutable(SCPreferencesRef prefs, CFStringRef path)
{
	CFDictionaryRef existing = SCPreferencesPathGetValue(prefs, path);

	if (existing != NULL) {
		return CFDictionaryCreateMutableCopy(NULL, 0, existing);
	}
	return CFDictionaryCreateMutable(NULL, 0,
					 &kCFTypeDictionaryKeyCallBacks,
					 &kCFTypeDictionaryValueCallBacks);
}

Boolean
SCPreferencesSetComputerName(SCPreferencesRef prefs, CFStringRef name, CFStringEncoding nameEncoding)
{
	CFMutableDictionaryRef sys = prefsCopySectionMutable(prefs, CFSTR("/System/System"));

	if (sys == NULL) {
		return FALSE;
	}
	if (name != NULL) {
		CFDictionarySetValue(sys, CFSTR("ComputerName"), name);
		int32_t enc = (int32_t)nameEncoding;
		CFNumberRef num = CFNumberCreate(NULL, kCFNumberSInt32Type, &enc);
		if (num != NULL) {
			CFDictionarySetValue(sys, CFSTR("ComputerNameEncoding"), num);
			CFRelease(num);
		}
	} else {
		CFDictionaryRemoveValue(sys, CFSTR("ComputerName"));
		CFDictionaryRemoveValue(sys, CFSTR("ComputerNameEncoding"));
	}
	Boolean ok = SCPreferencesPathSetValue(prefs, CFSTR("/System/System"), sys);
	CFRelease(sys);
	return ok;
}

Boolean
SCPreferencesSetLocalHostName(SCPreferencesRef prefs, CFStringRef name)
{
	CFMutableDictionaryRef hn = prefsCopySectionMutable(prefs, CFSTR("/System/Network/HostNames"));

	if (hn == NULL) {
		return FALSE;
	}
	if (name != NULL) {
		CFDictionarySetValue(hn, CFSTR("LocalHostName"), name);
	} else {
		CFDictionaryRemoveValue(hn, CFSTR("LocalHostName"));
	}
	Boolean ok = SCPreferencesPathSetValue(prefs, CFSTR("/System/Network/HostNames"), hn);
	CFRelease(hn);
	return ok;
}

Boolean
SCPreferencesSetHostName(SCPreferencesRef prefs, CFStringRef name)
{
	CFMutableDictionaryRef sys = prefsCopySectionMutable(prefs, CFSTR("/System/System"));

	if (sys == NULL) {
		return FALSE;
	}
	if (name != NULL) {
		CFDictionarySetValue(sys, CFSTR("HostName"), name);
	} else {
		CFDictionaryRemoveValue(sys, CFSTR("HostName"));
	}
	Boolean ok = SCPreferencesPathSetValue(prefs, CFSTR("/System/System"), sys);
	CFRelease(sys);
	return ok;
}
