/* SPDX-License-Identifier: MPL-2.0
 *
 * configd: minimal clean-room SystemConfiguration dynamic store daemon
 * implementing Apple's config.defs MIG protocol on
 * com.apple.SystemConfiguration.configd.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <arpa/inet.h>
#include <errno.h>
#include <ifaddrs.h>
#include <mach/mach.h>
#include <mach/notify.h>
#include <net/if.h>
#include <netinet/in.h>
#include <regex.h>
#include <servers/bootstrap.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "configServer.h"

#define kSCStatusOK              0
#define kSCStatusFailed          1001
#define kSCStatusInvalidArgument 1002
#define kSCStatusNoKey           1004
#define kSCStatusKeyExists       1005

#define PREFS_PATH "/Library/Preferences/SystemConfiguration/preferences.plist"
#define RESOLV_PATH "/etc/resolv.conf"

typedef struct sc_session {
	mach_port_t		port;
	CFMutableSetRef		session_keys;
	CFMutableSetRef		watch_keys;
	CFMutableSetRef		watch_patterns;
	CFMutableSetRef		changed_keys;
	mach_port_t		notify_port;
	mach_msg_id_t		notify_msgid;
	struct sc_session	*next;
} sc_session_t;

static mach_port_t		g_portset = MACH_PORT_NULL;
static mach_port_t		g_server_port = MACH_PORT_NULL;
static CFMutableDictionaryRef	g_store = NULL;
static CFMutableSetRef		g_client_keys = NULL;
static sc_session_t		*g_sessions = NULL;
static time_t			g_last_refresh = 0;
static time_t			g_resolv_mtime = 0;
static off_t			g_resolv_size = 0;
static ino_t			g_resolv_ino = 0;
static int			g_resolv_seen = 0;
static volatile sig_atomic_t	g_running = 1;

static void
on_signal(int sig)
{
	(void)sig;
	g_running = 0;
}

static void
dealloc_ool(const void *ptr, mach_msg_type_number_t cnt)
{
	if (ptr != NULL && cnt > 0) {
		(void)vm_deallocate(mach_task_self(), (vm_address_t)ptr, (vm_size_t)cnt);
	}
}

static int
alloc_ool_from_cfdata(CFDataRef data, xmlDataOut_t *out, mach_msg_type_number_t *outCnt)
{
	vm_address_t	addr = 0;
	CFIndex		len;

	*out = NULL;
	*outCnt = 0;
	if (data == NULL) return 0;
	len = CFDataGetLength(data);
	if (len <= 0) return 0;
	if (vm_allocate(mach_task_self(), &addr, (vm_size_t)len, VM_FLAGS_ANYWHERE) != KERN_SUCCESS) {
		return -1;
	}
	memcpy((void *)addr, CFDataGetBytePtr(data), (size_t)len);
	*out = (xmlDataOut_t)addr;
	*outCnt = (mach_msg_type_number_t)len;
	return 0;
}

static CFDataRef
serialize_plist(CFPropertyListRef obj)
{
	if (obj == NULL) return NULL;
	return CFPropertyListCreateData(NULL, obj, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
}

static CFPropertyListRef
unserialize_plist(const void *bytes, mach_msg_type_number_t len)
{
	CFDataRef		d;
	CFPropertyListRef	plist;

	if (bytes == NULL || len == 0) return NULL;
	d = CFDataCreateWithBytesNoCopy(NULL, (const UInt8 *)bytes, (CFIndex)len, kCFAllocatorNull);
	if (d == NULL) return NULL;
	plist = CFPropertyListCreateWithData(NULL, d, kCFPropertyListImmutable, NULL, NULL);
	CFRelease(d);
	return plist;
}

static CFStringRef
unserialize_string(const void *bytes, mach_msg_type_number_t len)
{
	if (bytes == NULL || len == 0) return NULL;
	return CFStringCreateWithBytes(NULL, (const UInt8 *)bytes, (CFIndex)len,
				       kCFStringEncodingUTF8, false);
}

static int
cfstring_to_cstr(CFStringRef s, char *buf, size_t bufsz)
{
	if (s == NULL || buf == NULL || bufsz == 0) return 0;
	return CFStringGetCString(s, buf, (CFIndex)bufsz, kCFStringEncodingUTF8) ? 1 : 0;
}

static sc_session_t *
session_find(mach_port_t port)
{
	sc_session_t	*s;

	for (s = g_sessions; s != NULL; s = s->next) {
		if (s->port == port) return s;
	}
	return NULL;
}

static sc_session_t *
session_create(mach_port_t port)
{
	sc_session_t	*s = calloc(1, sizeof(*s));

	if (s == NULL) return NULL;
	s->port = port;
	s->session_keys = CFSetCreateMutable(NULL, 0, &kCFTypeSetCallBacks);
	s->watch_keys = CFSetCreateMutable(NULL, 0, &kCFTypeSetCallBacks);
	s->watch_patterns = CFSetCreateMutable(NULL, 0, &kCFTypeSetCallBacks);
	s->changed_keys = CFSetCreateMutable(NULL, 0, &kCFTypeSetCallBacks);
	s->notify_port = MACH_PORT_NULL;
	s->next = g_sessions;
	g_sessions = s;
	return s;
}

static void
notify_key_changed(CFStringRef key)
{
	sc_session_t	*s;
	char		kbuf[512];
	int		has_cstr = cfstring_to_cstr(key, kbuf, sizeof(kbuf));

	for (s = g_sessions; s != NULL; s = s->next) {
		int	matched = 0;

		if (CFSetContainsValue(s->watch_keys, key)) {
			matched = 1;
		} else if (has_cstr && CFSetGetCount(s->watch_patterns) > 0) {
			CFIndex		n = CFSetGetCount(s->watch_patterns);
			const void	**vals = malloc((size_t)n * sizeof(void *));

			if (vals != NULL) {
				CFIndex	i;

				CFSetGetValues(s->watch_patterns, vals);
				for (i = 0; i < n; i++) {
					char	pbuf[512];
					regex_t	re;

					if (cfstring_to_cstr((CFStringRef)vals[i], pbuf, sizeof(pbuf)) &&
					    regcomp(&re, pbuf, REG_EXTENDED | REG_NOSUB) == 0) {
						if (regexec(&re, kbuf, 0, NULL, 0) == 0) {
							matched = 1;
						}
						regfree(&re);
						if (matched) break;
					}
				}
				free(vals);
			}
		}

		if (matched) {
			int	was_empty = (CFSetGetCount(s->changed_keys) == 0);

			CFSetAddValue(s->changed_keys, key);
			if (was_empty && s->notify_port != MACH_PORT_NULL) {
				mach_msg_header_t	msg;

				memset(&msg, 0, sizeof(msg));
				msg.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
				msg.msgh_size = sizeof(msg);
				msg.msgh_remote_port = s->notify_port;
				msg.msgh_id = s->notify_msgid;
				(void)mach_msg(&msg, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
					       sizeof(msg), 0, MACH_PORT_NULL, 0, MACH_PORT_NULL);
			}
		}
	}
}

static void
session_destroy(mach_port_t port)
{
	sc_session_t	**pp = &g_sessions;

	while (*pp != NULL) {
		if ((*pp)->port == port) {
			sc_session_t	*s = *pp;
			CFIndex		n = CFSetGetCount(s->session_keys);

			*pp = s->next;
			if (n > 0) {
				const void	**keys = malloc((size_t)n * sizeof(void *));

				if (keys != NULL) {
					CFIndex	i;

					CFSetGetValues(s->session_keys, keys);
					for (i = 0; i < n; i++) {
						CFStringRef	k = (CFStringRef)keys[i];

						CFDictionaryRemoveValue(g_store, k);
						CFSetRemoveValue(g_client_keys, k);
						notify_key_changed(k);
					}
					free(keys);
				}
			}
			if (s->notify_port != MACH_PORT_NULL) {
				mach_port_deallocate(mach_task_self(), s->notify_port);
			}
			CFRelease(s->session_keys);
			CFRelease(s->watch_keys);
			CFRelease(s->watch_patterns);
			CFRelease(s->changed_keys);
			(void)mach_port_move_member(mach_task_self(), port, MACH_PORT_NULL);
			(void)mach_port_mod_refs(mach_task_self(), port, MACH_PORT_RIGHT_RECEIVE, -1);
			free(s);
			return;
		}
		pp = &(*pp)->next;
	}
}

static void
store_set_system_plist(CFStringRef key, CFPropertyListRef val)
{
	CFDataRef	data;

	if (CFSetContainsValue(g_client_keys, key)) return;
	data = serialize_plist(val);
	if (data == NULL) return;
	CFDictionarySetValue(g_store, key, data);
	CFRelease(data);
}

static void
refresh_system_keys(int force)
{
	struct stat		st;
	time_t			now = time(NULL);
	int			resolv_changed = 0;
	CFMutableArrayRef	servers, domains;
	CFMutableDictionaryRef	dns_dict, global_v4, host_dict, sys_dict;
	struct ifaddrs		*ifs = NULL, *ifa;
	char			primary_if[IFNAMSIZ];
	char			hostname[256];
	FILE			*fp;

	if (stat(RESOLV_PATH, &st) == 0) {
		if (!g_resolv_seen || st.st_mtime != g_resolv_mtime ||
		    st.st_size != g_resolv_size || st.st_ino != g_resolv_ino) {
			g_resolv_seen = 1;
			g_resolv_mtime = st.st_mtime;
			g_resolv_size = st.st_size;
			g_resolv_ino = st.st_ino;
			resolv_changed = 1;
		}
	}
	if (!force && !resolv_changed && (now - g_last_refresh) < 1 &&
	    CFDictionaryContainsKey(g_store, CFSTR("State:/Network/Global/IPv4"))) {
		return;
	}
	g_last_refresh = now;

	servers = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
	domains = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
	fp = fopen(RESOLV_PATH, "r");
	if (fp != NULL) {
		char	line[256];

		while (fgets(line, sizeof(line), fp) != NULL) {
			char	kw[32], val[192];

			if (sscanf(line, "%31s %191s", kw, val) != 2) continue;
			if (strcmp(kw, "nameserver") == 0) {
				CFStringRef	s = CFStringCreateWithCString(NULL, val, kCFStringEncodingUTF8);

				if (s != NULL) {
					CFArrayAppendValue(servers, s);
					CFRelease(s);
				}
			} else if (strcmp(kw, "search") == 0 || strcmp(kw, "domain") == 0) {
				CFStringRef	s = CFStringCreateWithCString(NULL, val, kCFStringEncodingUTF8);

				if (s != NULL) {
					CFArrayAppendValue(domains, s);
					CFRelease(s);
				}
			}
		}
		fclose(fp);
	}

	dns_dict = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
					     &kCFTypeDictionaryValueCallBacks);
	if (CFArrayGetCount(servers) > 0) {
		CFDictionarySetValue(dns_dict, CFSTR("ServerAddresses"), servers);
	}
	if (CFArrayGetCount(domains) > 0) {
		CFDictionarySetValue(dns_dict, CFSTR("SearchDomains"), domains);
	}
	if (CFDictionaryGetCount(dns_dict) > 0) {
		store_set_system_plist(CFSTR("State:/Network/Global/DNS"), dns_dict);
		store_set_system_plist(CFSTR("State:/Network/Service/eden-primary/DNS"), dns_dict);
	}
	CFRelease(servers);
	CFRelease(domains);
	CFRelease(dns_dict);

	primary_if[0] = '\0';
	if (getifaddrs(&ifs) == 0) {
		for (ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
			char			addr_s[INET_ADDRSTRLEN];
			char			mask_s[INET_ADDRSTRLEN];
			char			key_s[128];
			CFMutableDictionaryRef	ifd;
			CFMutableArrayRef	addrs, masks;
			CFStringRef		ks, as, ms;

			if (ifa->ifa_addr == NULL || ifa->ifa_addr->sa_family != AF_INET) continue;
			if ((ifa->ifa_flags & IFF_LOOPBACK) != 0) continue;
			if (inet_ntop(AF_INET, &((struct sockaddr_in *)ifa->ifa_addr)->sin_addr,
				      addr_s, sizeof(addr_s)) == NULL) continue;
			if (primary_if[0] == '\0' || strncmp(ifa->ifa_name, "en", 2) == 0) {
				if (primary_if[0] == '\0' || strncmp(primary_if, "en", 2) != 0) {
					strlcpy(primary_if, ifa->ifa_name, sizeof(primary_if));
				}
			}
			ifd = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
							&kCFTypeDictionaryValueCallBacks);
			addrs = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
			as = CFStringCreateWithCString(NULL, addr_s, kCFStringEncodingUTF8);
			if (as != NULL) {
				CFArrayAppendValue(addrs, as);
				CFRelease(as);
			}
			CFDictionarySetValue(ifd, CFSTR("Addresses"), addrs);
			CFRelease(addrs);

			if (ifa->ifa_netmask != NULL &&
			    inet_ntop(AF_INET, &((struct sockaddr_in *)ifa->ifa_netmask)->sin_addr,
				      mask_s, sizeof(mask_s)) != NULL) {
				masks = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
				ms = CFStringCreateWithCString(NULL, mask_s, kCFStringEncodingUTF8);
				if (ms != NULL) {
					CFArrayAppendValue(masks, ms);
					CFRelease(ms);
				}
				CFDictionarySetValue(ifd, CFSTR("SubnetMasks"), masks);
				CFRelease(masks);
			}
			snprintf(key_s, sizeof(key_s), "State:/Network/Interface/%s/IPv4", ifa->ifa_name);
			ks = CFStringCreateWithCString(NULL, key_s, kCFStringEncodingUTF8);
			if (ks != NULL) {
				store_set_system_plist(ks, ifd);
				CFRelease(ks);
			}
			CFRelease(ifd);
		}
		freeifaddrs(ifs);
	}

	if (primary_if[0] != '\0') {
		CFStringRef	pif = CFStringCreateWithCString(NULL, primary_if, kCFStringEncodingUTF8);

		global_v4 = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
						      &kCFTypeDictionaryValueCallBacks);
		if (pif != NULL) {
			CFDictionarySetValue(global_v4, CFSTR("PrimaryInterface"), pif);
			CFRelease(pif);
		}
		CFDictionarySetValue(global_v4, CFSTR("PrimaryService"), CFSTR("eden-primary"));
		store_set_system_plist(CFSTR("State:/Network/Global/IPv4"), global_v4);
		CFRelease(global_v4);
	}

	memset(hostname, 0, sizeof(hostname));
	if (gethostname(hostname, sizeof(hostname) - 1) != 0 || hostname[0] == '\0') {
		strlcpy(hostname, "EdenOS", sizeof(hostname));
	}
	host_dict = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
					      &kCFTypeDictionaryValueCallBacks);
	sys_dict = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
					     &kCFTypeDictionaryValueCallBacks);
	{
		CFStringRef	hn = CFStringCreateWithCString(NULL, hostname, kCFStringEncodingUTF8);

		if (hn != NULL) {
			CFDictionarySetValue(host_dict, CFSTR("LocalHostName"), hn);
			CFDictionarySetValue(sys_dict, CFSTR("ComputerName"), hn);
			CFDictionarySetValue(sys_dict, CFSTR("HostName"), hn);
			CFRelease(hn);
		}
	}
	store_set_system_plist(CFSTR("Setup:/Network/HostNames"), host_dict);
	store_set_system_plist(CFSTR("Setup:/System"), sys_dict);
	CFRelease(host_dict);
	CFRelease(sys_dict);
}

static int
key_matches(CFStringRef key, const char *pat, int isRegex, const regex_t *re)
{
	char	kbuf[512];

	if (!cfstring_to_cstr(key, kbuf, sizeof(kbuf))) return 0;
	if (isRegex) {
		return regexec(re, kbuf, 0, NULL, 0) == 0;
	}
	return strncmp(kbuf, pat, strlen(pat)) == 0;
}

/* MIG server routines */

kern_return_t
_configopen(mach_port_t server,
	    xmlData_t name, mach_msg_type_number_t nameCnt,
	    xmlData_t options, mach_msg_type_number_t optionsCnt,
	    mach_port_t *session, int *status, audit_token_t audit_token)
{
	mach_port_t	sport = MACH_PORT_NULL;
	mach_port_t	prev = MACH_PORT_NULL;
	kern_return_t	kr;

	(void)server;
	(void)audit_token;
	dealloc_ool(name, nameCnt);
	dealloc_ool(options, optionsCnt);

	*session = MACH_PORT_NULL;
	*status = kSCStatusFailed;

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &sport);
	if (kr != KERN_SUCCESS) return KERN_SUCCESS;
	kr = mach_port_insert_right(mach_task_self(), sport, sport, MACH_MSG_TYPE_MAKE_SEND);
	if (kr != KERN_SUCCESS) {
		mach_port_mod_refs(mach_task_self(), sport, MACH_PORT_RIGHT_RECEIVE, -1);
		return KERN_SUCCESS;
	}
	kr = mach_port_move_member(mach_task_self(), sport, g_portset);
	if (kr != KERN_SUCCESS) {
		mach_port_deallocate(mach_task_self(), sport);
		mach_port_mod_refs(mach_task_self(), sport, MACH_PORT_RIGHT_RECEIVE, -1);
		return KERN_SUCCESS;
	}
	(void)mach_port_request_notification(mach_task_self(), sport, MACH_NOTIFY_NO_SENDERS,
					     1, sport, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
	if (prev != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), prev);
	}
	if (session_create(sport) == NULL) {
		mach_port_deallocate(mach_task_self(), sport);
		mach_port_mod_refs(mach_task_self(), sport, MACH_PORT_RIGHT_RECEIVE, -1);
		return KERN_SUCCESS;
	}
	*session = sport;
	*status = kSCStatusOK;
	return KERN_SUCCESS;
}

kern_return_t
_configlist(mach_port_t server,
	    xmlData_t xmlData, mach_msg_type_number_t xmlDataCnt,
	    int isRegex, xmlDataOut_t *list, mach_msg_type_number_t *listCnt,
	    int *status, audit_token_t audit_token)
{
	CFStringRef		pat_str;
	char			pbuf[512];
	regex_t			re;
	int			re_ok = 0;
	CFMutableArrayRef	matched;
	CFIndex			n;
	CFDataRef		out_data;

	(void)server;
	(void)audit_token;
	*list = NULL;
	*listCnt = 0;
	*status = kSCStatusInvalidArgument;

	refresh_system_keys(0);

	pat_str = unserialize_string(xmlData, xmlDataCnt);
	dealloc_ool(xmlData, xmlDataCnt);
	if (pat_str == NULL) {
		pbuf[0] = '\0';
	} else {
		if (!cfstring_to_cstr(pat_str, pbuf, sizeof(pbuf))) pbuf[0] = '\0';
		CFRelease(pat_str);
	}

	if (isRegex) {
		if (regcomp(&re, pbuf, REG_EXTENDED | REG_NOSUB) != 0) {
			*status = kSCStatusInvalidArgument;
			return KERN_SUCCESS;
		}
		re_ok = 1;
	}

	matched = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
	n = CFDictionaryGetCount(g_store);
	if (n > 0) {
		const void	**keys = malloc((size_t)n * sizeof(void *));

		if (keys != NULL) {
			CFIndex	i;

			CFDictionaryGetKeysAndValues(g_store, keys, NULL);
			for (i = 0; i < n; i++) {
				CFStringRef	k = (CFStringRef)keys[i];

				if (key_matches(k, pbuf, isRegex, &re)) {
					CFArrayAppendValue(matched, k);
				}
			}
			free(keys);
		}
	}
	if (re_ok) regfree(&re);

	out_data = serialize_plist(matched);
	CFRelease(matched);
	if (out_data == NULL || alloc_ool_from_cfdata(out_data, list, listCnt) != 0) {
		if (out_data != NULL) CFRelease(out_data);
		*status = kSCStatusFailed;
		return KERN_SUCCESS;
	}
	CFRelease(out_data);
	*status = kSCStatusOK;
	return KERN_SUCCESS;
}

static int
do_add_or_set(mach_port_t server, CFStringRef key, CFDataRef val, int must_not_exist, int is_session)
{
	if (key == NULL || val == NULL) return kSCStatusInvalidArgument;
	if (must_not_exist && CFDictionaryContainsKey(g_store, key)) {
		return kSCStatusKeyExists;
	}
	CFDictionarySetValue(g_store, key, val);
	CFSetAddValue(g_client_keys, key);
	if (is_session) {
		sc_session_t	*s = session_find(server);

		if (s != NULL) CFSetAddValue(s->session_keys, key);
	}
	notify_key_changed(key);
	return kSCStatusOK;
}

kern_return_t
_configadd(mach_port_t server,
	   xmlData_t key, mach_msg_type_number_t keyCnt,
	   xmlData_t data, mach_msg_type_number_t dataCnt,
	   int *newInstance, int *status, audit_token_t audit_token)
{
	CFStringRef	ks = unserialize_string(key, keyCnt);
	CFDataRef	vd = (data != NULL && dataCnt > 0)
			     ? CFDataCreate(NULL, (const UInt8 *)data, (CFIndex)dataCnt) : NULL;

	(void)audit_token;
	dealloc_ool(key, keyCnt);
	dealloc_ool(data, dataCnt);
	*newInstance = 0;
	*status = do_add_or_set(server, ks, vd, 1, 0);
	if (ks != NULL) CFRelease(ks);
	if (vd != NULL) CFRelease(vd);
	return KERN_SUCCESS;
}

kern_return_t
_configadd_s(mach_port_t server,
	     xmlData_t key, mach_msg_type_number_t keyCnt,
	     xmlData_t data, mach_msg_type_number_t dataCnt,
	     int *newInstance, int *status)
{
	CFStringRef	ks = unserialize_string(key, keyCnt);
	CFDataRef	vd = (data != NULL && dataCnt > 0)
			     ? CFDataCreate(NULL, (const UInt8 *)data, (CFIndex)dataCnt) : NULL;

	dealloc_ool(key, keyCnt);
	dealloc_ool(data, dataCnt);
	*newInstance = 0;
	*status = do_add_or_set(server, ks, vd, 1, 1);
	if (ks != NULL) CFRelease(ks);
	if (vd != NULL) CFRelease(vd);
	return KERN_SUCCESS;
}

kern_return_t
_configget(mach_port_t server,
	   xmlData_t key, mach_msg_type_number_t keyCnt,
	   xmlDataOut_t *data, mach_msg_type_number_t *dataCnt,
	   int *newInstance, int *status, audit_token_t audit_token)
{
	CFStringRef	ks;
	CFDataRef	vd;

	(void)server;
	(void)audit_token;
	*data = NULL;
	*dataCnt = 0;
	*newInstance = 0;

	refresh_system_keys(0);

	ks = unserialize_string(key, keyCnt);
	dealloc_ool(key, keyCnt);
	if (ks == NULL) {
		*status = kSCStatusInvalidArgument;
		return KERN_SUCCESS;
	}
	vd = (CFDataRef)CFDictionaryGetValue(g_store, ks);
	CFRelease(ks);
	if (vd == NULL) {
		*status = kSCStatusNoKey;
		return KERN_SUCCESS;
	}
	if (alloc_ool_from_cfdata(vd, data, dataCnt) != 0) {
		*status = kSCStatusFailed;
		return KERN_SUCCESS;
	}
	*status = kSCStatusOK;
	return KERN_SUCCESS;
}

kern_return_t
_configset(mach_port_t server,
	   xmlData_t key, mach_msg_type_number_t keyCnt,
	   xmlData_t data, mach_msg_type_number_t dataCnt,
	   int instance, int *newInstance, int *status, audit_token_t audit_token)
{
	CFStringRef	ks = unserialize_string(key, keyCnt);
	CFDataRef	vd = (data != NULL && dataCnt > 0)
			     ? CFDataCreate(NULL, (const UInt8 *)data, (CFIndex)dataCnt) : NULL;

	(void)instance;
	(void)audit_token;
	dealloc_ool(key, keyCnt);
	dealloc_ool(data, dataCnt);
	*newInstance = 0;
	*status = do_add_or_set(server, ks, vd, 0, 0);
	if (ks != NULL) CFRelease(ks);
	if (vd != NULL) CFRelease(vd);
	return KERN_SUCCESS;
}

kern_return_t
_configremove(mach_port_t server,
	      xmlData_t key, mach_msg_type_number_t keyCnt,
	      int *status, audit_token_t audit_token)
{
	CFStringRef	ks = unserialize_string(key, keyCnt);

	(void)server;
	(void)audit_token;
	dealloc_ool(key, keyCnt);
	if (ks == NULL) {
		*status = kSCStatusInvalidArgument;
		return KERN_SUCCESS;
	}
	if (!CFDictionaryContainsKey(g_store, ks)) {
		CFRelease(ks);
		*status = kSCStatusNoKey;
		return KERN_SUCCESS;
	}
	CFDictionaryRemoveValue(g_store, ks);
	CFSetRemoveValue(g_client_keys, ks);
	notify_key_changed(ks);
	CFRelease(ks);
	*status = kSCStatusOK;
	return KERN_SUCCESS;
}

kern_return_t
_confignotify(mach_port_t server,
	      xmlData_t key, mach_msg_type_number_t keyCnt,
	      int *status, audit_token_t audit_token)
{
	CFStringRef	ks = unserialize_string(key, keyCnt);

	(void)server;
	(void)audit_token;
	dealloc_ool(key, keyCnt);
	if (ks == NULL) {
		*status = kSCStatusInvalidArgument;
		return KERN_SUCCESS;
	}
	notify_key_changed(ks);
	CFRelease(ks);
	*status = kSCStatusOK;
	return KERN_SUCCESS;
}

kern_return_t
_configget_m(mach_port_t server,
	     xmlData_t keys, mach_msg_type_number_t keysCnt,
	     xmlData_t patterns, mach_msg_type_number_t patternsCnt,
	     xmlDataOut_t *data, mach_msg_type_number_t *dataCnt,
	     int *status, audit_token_t audit_token)
{
	CFArrayRef		ka = NULL, pa = NULL;
	CFMutableDictionaryRef	result;
	CFDataRef		out_data;
	CFIndex			i;

	(void)server;
	(void)audit_token;
	*data = NULL;
	*dataCnt = 0;

	refresh_system_keys(0);

	if (keys != NULL && keysCnt > 0) {
		CFPropertyListRef	p = unserialize_plist(keys, keysCnt);

		if (p != NULL && CFGetTypeID(p) == CFArrayGetTypeID()) ka = (CFArrayRef)p;
		else if (p != NULL) CFRelease(p);
	}
	if (patterns != NULL && patternsCnt > 0) {
		CFPropertyListRef	p = unserialize_plist(patterns, patternsCnt);

		if (p != NULL && CFGetTypeID(p) == CFArrayGetTypeID()) pa = (CFArrayRef)p;
		else if (p != NULL) CFRelease(p);
	}
	dealloc_ool(keys, keysCnt);
	dealloc_ool(patterns, patternsCnt);

	result = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
					   &kCFTypeDictionaryValueCallBacks);
	if (ka != NULL) {
		for (i = 0; i < CFArrayGetCount(ka); i++) {
			CFStringRef	k = (CFStringRef)CFArrayGetValueAtIndex(ka, i);
			CFDataRef	v = (CFDataRef)CFDictionaryGetValue(g_store, k);

			if (v != NULL) CFDictionarySetValue(result, k, v);
		}
		CFRelease(ka);
	}
	if (pa != NULL) {
		CFIndex	sn = CFDictionaryGetCount(g_store);

		if (sn > 0) {
			const void	**skeys = malloc((size_t)sn * sizeof(void *));

			if (skeys != NULL) {
				CFDictionaryGetKeysAndValues(g_store, skeys, NULL);
				for (i = 0; i < CFArrayGetCount(pa); i++) {
					char	pbuf[512];
					regex_t	re;
					CFIndex	j;

					if (!cfstring_to_cstr((CFStringRef)CFArrayGetValueAtIndex(pa, i),
							      pbuf, sizeof(pbuf))) continue;
					if (regcomp(&re, pbuf, REG_EXTENDED | REG_NOSUB) != 0) continue;
					for (j = 0; j < sn; j++) {
						CFStringRef	sk = (CFStringRef)skeys[j];

						if (key_matches(sk, pbuf, 1, &re)) {
							CFDataRef	v = (CFDataRef)CFDictionaryGetValue(g_store, sk);

							if (v != NULL) CFDictionarySetValue(result, sk, v);
						}
					}
					regfree(&re);
				}
				free(skeys);
			}
		}
		CFRelease(pa);
	}

	out_data = serialize_plist(result);
	CFRelease(result);
	if (out_data == NULL || alloc_ool_from_cfdata(out_data, data, dataCnt) != 0) {
		if (out_data != NULL) CFRelease(out_data);
		*status = kSCStatusFailed;
		return KERN_SUCCESS;
	}
	CFRelease(out_data);
	*status = kSCStatusOK;
	return KERN_SUCCESS;
}

kern_return_t
_configset_m(mach_port_t server,
	     xmlData_t data, mach_msg_type_number_t dataCnt,
	     xmlData_t remove, mach_msg_type_number_t removeCnt,
	     xmlData_t notify, mach_msg_type_number_t notifyCnt,
	     int *status, audit_token_t audit_token)
{
	CFDictionaryRef	sd = NULL;
	CFArrayRef	ra = NULL, na = NULL;
	CFIndex		i;

	(void)server;
	(void)audit_token;
	if (data != NULL && dataCnt > 0) {
		CFPropertyListRef	p = unserialize_plist(data, dataCnt);

		if (p != NULL && CFGetTypeID(p) == CFDictionaryGetTypeID()) sd = (CFDictionaryRef)p;
		else if (p != NULL) CFRelease(p);
	}
	if (remove != NULL && removeCnt > 0) {
		CFPropertyListRef	p = unserialize_plist(remove, removeCnt);

		if (p != NULL && CFGetTypeID(p) == CFArrayGetTypeID()) ra = (CFArrayRef)p;
		else if (p != NULL) CFRelease(p);
	}
	if (notify != NULL && notifyCnt > 0) {
		CFPropertyListRef	p = unserialize_plist(notify, notifyCnt);

		if (p != NULL && CFGetTypeID(p) == CFArrayGetTypeID()) na = (CFArrayRef)p;
		else if (p != NULL) CFRelease(p);
	}
	dealloc_ool(data, dataCnt);
	dealloc_ool(remove, removeCnt);
	dealloc_ool(notify, notifyCnt);

	if (sd != NULL) {
		CFIndex	n = CFDictionaryGetCount(sd);

		if (n > 0) {
			const void	**ks = malloc((size_t)n * sizeof(void *));
			const void	**vs = malloc((size_t)n * sizeof(void *));

			if (ks != NULL && vs != NULL) {
				CFDictionaryGetKeysAndValues(sd, ks, vs);
				for (i = 0; i < n; i++) {
					CFStringRef	k = (CFStringRef)ks[i];
					CFDataRef	v = (CFDataRef)vs[i];

					if (CFGetTypeID(k) == CFStringGetTypeID() &&
					    CFGetTypeID(v) == CFDataGetTypeID()) {
						CFDictionarySetValue(g_store, k, v);
						CFSetAddValue(g_client_keys, k);
						notify_key_changed(k);
					}
				}
			}
			free(ks);
			free(vs);
		}
		CFRelease(sd);
	}
	if (ra != NULL) {
		for (i = 0; i < CFArrayGetCount(ra); i++) {
			CFStringRef	k = (CFStringRef)CFArrayGetValueAtIndex(ra, i);

			if (CFGetTypeID(k) == CFStringGetTypeID() &&
			    CFDictionaryContainsKey(g_store, k)) {
				CFDictionaryRemoveValue(g_store, k);
				CFSetRemoveValue(g_client_keys, k);
				notify_key_changed(k);
			}
		}
		CFRelease(ra);
	}
	if (na != NULL) {
		for (i = 0; i < CFArrayGetCount(na); i++) {
			CFStringRef	k = (CFStringRef)CFArrayGetValueAtIndex(na, i);

			if (CFGetTypeID(k) == CFStringGetTypeID()) {
				notify_key_changed(k);
			}
		}
		CFRelease(na);
	}
	*status = kSCStatusOK;
	return KERN_SUCCESS;
}

kern_return_t
_notifyadd(mach_port_t server,
	   xmlData_t key, mach_msg_type_number_t keyCnt,
	   int isRegex, int *status)
{
	sc_session_t	*s = session_find(server);
	CFStringRef	ks = unserialize_string(key, keyCnt);

	dealloc_ool(key, keyCnt);
	if (s == NULL || ks == NULL) {
		if (ks != NULL) CFRelease(ks);
		*status = kSCStatusInvalidArgument;
		return KERN_SUCCESS;
	}
	CFSetAddValue(isRegex ? s->watch_patterns : s->watch_keys, ks);
	CFRelease(ks);
	*status = kSCStatusOK;
	return KERN_SUCCESS;
}

kern_return_t
_notifyremove(mach_port_t server,
	      xmlData_t key, mach_msg_type_number_t keyCnt,
	      int isRegex, int *status)
{
	sc_session_t	*s = session_find(server);
	CFStringRef	ks = unserialize_string(key, keyCnt);

	dealloc_ool(key, keyCnt);
	if (s == NULL || ks == NULL) {
		if (ks != NULL) CFRelease(ks);
		*status = kSCStatusInvalidArgument;
		return KERN_SUCCESS;
	}
	CFSetRemoveValue(isRegex ? s->watch_patterns : s->watch_keys, ks);
	CFRelease(ks);
	*status = kSCStatusOK;
	return KERN_SUCCESS;
}

kern_return_t
_notifychanges(mach_port_t server,
	       xmlDataOut_t *list, mach_msg_type_number_t *listCnt,
	       int *status)
{
	sc_session_t		*s = session_find(server);
	CFMutableArrayRef	arr;
	CFDataRef		out_data;
	CFIndex			n;

	*list = NULL;
	*listCnt = 0;
	if (s == NULL) {
		*status = kSCStatusInvalidArgument;
		return KERN_SUCCESS;
	}
	arr = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
	n = CFSetGetCount(s->changed_keys);
	if (n > 0) {
		const void	**vals = malloc((size_t)n * sizeof(void *));

		if (vals != NULL) {
			CFIndex	i;

			CFSetGetValues(s->changed_keys, vals);
			for (i = 0; i < n; i++) CFArrayAppendValue(arr, vals[i]);
			free(vals);
		}
		CFSetRemoveAllValues(s->changed_keys);
	}
	out_data = serialize_plist(arr);
	CFRelease(arr);
	if (out_data == NULL || alloc_ool_from_cfdata(out_data, list, listCnt) != 0) {
		if (out_data != NULL) CFRelease(out_data);
		*status = kSCStatusFailed;
		return KERN_SUCCESS;
	}
	CFRelease(out_data);
	*status = kSCStatusOK;
	return KERN_SUCCESS;
}

kern_return_t
_notifyviaport(mach_port_t server, mach_port_t port, mach_msg_id_t msgid, int *status)
{
	sc_session_t	*s = session_find(server);

	if (s == NULL) {
		if (port != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), port);
		*status = kSCStatusInvalidArgument;
		return KERN_SUCCESS;
	}
	if (s->notify_port != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), s->notify_port);
	}
	s->notify_port = port;
	s->notify_msgid = msgid;
	*status = kSCStatusOK;
	return KERN_SUCCESS;
}

kern_return_t
_notifycancel(mach_port_t server, int *status)
{
	sc_session_t	*s = session_find(server);

	if (s == NULL) {
		*status = kSCStatusInvalidArgument;
		return KERN_SUCCESS;
	}
	if (s->notify_port != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), s->notify_port);
		s->notify_port = MACH_PORT_NULL;
	}
	*status = kSCStatusOK;
	return KERN_SUCCESS;
}

kern_return_t
_notifyset(mach_port_t server,
	   xmlData_t keys, mach_msg_type_number_t keysCnt,
	   xmlData_t patterns, mach_msg_type_number_t patternsCnt,
	   int *status)
{
	sc_session_t	*s = session_find(server);
	CFArrayRef	ka = NULL, pa = NULL;
	CFIndex		i;

	if (keys != NULL && keysCnt > 0) {
		CFPropertyListRef	p = unserialize_plist(keys, keysCnt);

		if (p != NULL && CFGetTypeID(p) == CFArrayGetTypeID()) ka = (CFArrayRef)p;
		else if (p != NULL) CFRelease(p);
	}
	if (patterns != NULL && patternsCnt > 0) {
		CFPropertyListRef	p = unserialize_plist(patterns, patternsCnt);

		if (p != NULL && CFGetTypeID(p) == CFArrayGetTypeID()) pa = (CFArrayRef)p;
		else if (p != NULL) CFRelease(p);
	}
	dealloc_ool(keys, keysCnt);
	dealloc_ool(patterns, patternsCnt);

	if (s == NULL) {
		if (ka != NULL) CFRelease(ka);
		if (pa != NULL) CFRelease(pa);
		*status = kSCStatusInvalidArgument;
		return KERN_SUCCESS;
	}
	CFSetRemoveAllValues(s->watch_keys);
	CFSetRemoveAllValues(s->watch_patterns);
	if (ka != NULL) {
		for (i = 0; i < CFArrayGetCount(ka); i++) {
			CFSetAddValue(s->watch_keys, CFArrayGetValueAtIndex(ka, i));
		}
		CFRelease(ka);
	}
	if (pa != NULL) {
		for (i = 0; i < CFArrayGetCount(pa); i++) {
			CFSetAddValue(s->watch_patterns, CFArrayGetValueAtIndex(pa, i));
		}
		CFRelease(pa);
	}
	*status = kSCStatusOK;
	return KERN_SUCCESS;
}

kern_return_t
_notifyviafd(mach_port_t server, mach_port_t fileport, int identifier, int *status)
{
	(void)server;
	(void)identifier;
	if (fileport != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), fileport);
	*status = kSCStatusOK;
	return KERN_SUCCESS;
}

kern_return_t
_snapshot(mach_port_t server, int *status, audit_token_t audit_token)
{
	(void)server;
	(void)audit_token;
	*status = kSCStatusOK;
	return KERN_SUCCESS;
}

static boolean_t
dispatch_msg(mach_msg_header_t *in, mach_msg_header_t *out)
{
	if (in->msgh_id == MACH_NOTIFY_NO_SENDERS) {
		session_destroy(in->msgh_local_port);
		((mig_reply_error_t *)out)->RetCode = MIG_NO_REPLY;
		return TRUE;
	}
	return config_server(in, out);
}

int
main(int argc, char **argv)
{
	const char	*svc = getenv("CONFIGD_SERVICE_NAME");
	kern_return_t	kr;
	size_t		req_sz = sizeof(union __RequestUnion___config_subsystem) + 256;
	size_t		rep_sz = sizeof(union __ReplyUnion___config_subsystem) + 256;
	mach_msg_header_t	*req, *rep;

	(void)argc;
	(void)argv;
	if (svc == NULL || svc[0] == '\0') svc = SCD_SERVER;

	signal(SIGPIPE, SIG_IGN);
	signal(SIGTERM, on_signal);
	signal(SIGINT, on_signal);

	g_store = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
					    &kCFTypeDictionaryValueCallBacks);
	g_client_keys = CFSetCreateMutable(NULL, 0, &kCFTypeSetCallBacks);
	refresh_system_keys(1);

	kr = bootstrap_check_in(bootstrap_port, svc, &g_server_port);
	if (kr != KERN_SUCCESS) {
		fprintf(stderr, "configd: bootstrap_check_in(%s) failed: %d (%s)\n",
			svc, kr, bootstrap_strerror(kr));
		return 1;
	}

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &g_portset);
	if (kr != KERN_SUCCESS) {
		fprintf(stderr, "configd: mach_port_allocate(PORT_SET) failed: %d\n", kr);
		return 1;
	}
	kr = mach_port_move_member(mach_task_self(), g_server_port, g_portset);
	if (kr != KERN_SUCCESS) {
		fprintf(stderr, "configd: mach_port_move_member failed: %d\n", kr);
		return 1;
	}

	req = calloc(1, req_sz);
	rep = calloc(1, rep_sz);
	if (req == NULL || rep == NULL) return 1;

	fprintf(stderr, "configd: serving %s\n", svc);
	while (g_running) {
		mach_msg_option_t	opts = MACH_RCV_MSG | MACH_RCV_TRAILER_TYPE(MACH_MSG_TRAILER_FORMAT_0) |
					       MACH_RCV_TRAILER_ELEMENTS(MACH_RCV_TRAILER_AUDIT) |
					       MACH_RCV_TIMEOUT;

		kr = mach_msg(req, opts, 0, (mach_msg_size_t)req_sz, g_portset, 2000, MACH_PORT_NULL);
		if (kr == MACH_RCV_TIMED_OUT) {
			refresh_system_keys(0);
			continue;
		}
		if (kr != KERN_SUCCESS) {
			if (!g_running) break;
			continue;
		}
		memset(rep, 0, rep_sz);
		(void)dispatch_msg(req, rep);
		if (((mig_reply_error_t *)rep)->RetCode != MIG_NO_REPLY &&
		    rep->msgh_remote_port != MACH_PORT_NULL) {
			(void)mach_msg(rep, MACH_SEND_MSG, rep->msgh_size, 0,
				       MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
		}
	}

	free(req);
	free(rep);
	return 0;
}
