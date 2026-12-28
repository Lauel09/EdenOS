/* SPDX-License-Identifier: MPL-2.0
 *
 * configd: minimal clean-room SystemConfiguration dynamic store daemon
 * implementing Apple's config.defs MIG protocol on
 * com.apple.SystemConfiguration.configd.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <mach/mach.h>
#include <mach/notify.h>
#include <net/if.h>
#include <net/route.h>
#include <netinet/in.h>
#include <pthread.h>
#include <regex.h>
#include <servers/bootstrap.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/event.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>

#include "configServer.h"

#define CONFIGD_INTERNAL_REFRESH_MSGID 0x45445246 /* 'EDRF' */
#define CONFIGD_ROUNDUP(a) ((a) > 0 ? (1 + (((a) - 1) | (sizeof(uint32_t) - 1))) : sizeof(uint32_t))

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
static mach_port_t		g_refresh_port = MACH_PORT_NULL;
static CFMutableDictionaryRef	g_store = NULL;
static CFMutableSetRef		g_client_keys = NULL;
static CFMutableSetRef		g_system_keys = NULL;
static sc_session_t		*g_sessions = NULL;
static time_t			g_last_refresh = 0;
static time_t			g_resolv_mtime = 0;
static off_t			g_resolv_size = 0;
static ino_t			g_resolv_ino = 0;
static int			g_resolv_seen = 0;
static CFArrayRef		g_auto_dns_servers = NULL;
static CFArrayRef		g_auto_dns_domains = NULL;
static int			g_setup_dns_active = 0;
static volatile sig_atomic_t	g_running = 1;

static void
send_internal_wakeup(void)
{
	mach_msg_header_t	msg;

	if (g_refresh_port == MACH_PORT_NULL) return;
	memset(&msg, 0, sizeof(msg));
	msg.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	msg.msgh_size = sizeof(msg);
	msg.msgh_remote_port = g_refresh_port;
	msg.msgh_id = CONFIGD_INTERNAL_REFRESH_MSGID;
	(void)mach_msg(&msg, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
		       sizeof(msg), 0, MACH_PORT_NULL, 0, MACH_PORT_NULL);
}

static void
on_signal(int sig)
{
	(void)sig;
	g_running = 0;
	send_internal_wakeup();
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
store_set_system_plist(CFStringRef key, CFPropertyListRef val, CFMutableSetRef seen)
{
	CFDataRef	data, existing;

	if (seen != NULL) CFSetAddValue(seen, key);
	if (CFSetContainsValue(g_client_keys, key)) return;
	data = serialize_plist(val);
	if (data == NULL) return;
	existing = (CFDataRef)CFDictionaryGetValue(g_store, key);
	if (existing != NULL && CFEqual(existing, data)) {
		CFSetAddValue(g_system_keys, key);
		CFRelease(data);
		return;
	}
	CFDictionarySetValue(g_store, key, data);
	CFSetAddValue(g_system_keys, key);
	CFRelease(data);
	notify_key_changed(key);
}

static void
store_prune_stale_system_keys(CFSetRef seen)
{
	CFIndex		n = CFSetGetCount(g_system_keys);
	const void	**vals;
	CFIndex		i;

	if (n <= 0) return;
	vals = malloc((size_t)n * sizeof(void *));
	if (vals == NULL) return;
	CFSetGetValues(g_system_keys, vals);
	for (i = 0; i < n; i++) {
		CFStringRef	k = (CFStringRef)vals[i];

		if (seen != NULL && CFSetContainsValue(seen, k)) continue;
		if (CFSetContainsValue(g_client_keys, k)) continue;
		CFRetain(k);
		CFSetRemoveValue(g_system_keys, k);
		if (CFDictionaryContainsKey(g_store, k)) {
			CFDictionaryRemoveValue(g_store, k);
			notify_key_changed(k);
		}
		CFRelease(k);
	}
	free(vals);
}

static int
query_default_route(int family, char *ifname, size_t ifname_sz, char *router, size_t router_sz)
{
	int	mib[6] = { CTL_NET, PF_ROUTE, 0, family, NET_RT_DUMP, 0 };
	size_t	needed = 0;
	char	*buf, *p;
	int	found = 0;

	if (ifname != NULL && ifname_sz > 0) ifname[0] = '\0';
	if (router != NULL && router_sz > 0) router[0] = '\0';
	if (sysctl(mib, 6, NULL, &needed, NULL, 0) < 0 || needed == 0) return 0;
	buf = malloc(needed);
	if (buf == NULL) return 0;
	if (sysctl(mib, 6, buf, &needed, NULL, 0) < 0) {
		free(buf);
		return 0;
	}
	for (p = buf; (p + sizeof(struct rt_msghdr)) <= (buf + needed); ) {
		struct rt_msghdr	*rtm = (struct rt_msghdr *)(void *)p;
		struct sockaddr		*dst = NULL, *gw = NULL, *sa;
		int			i;

		if (rtm->rtm_msglen == 0) break;
		if ((rtm->rtm_flags & RTF_UP) != 0 &&
		    rtm->rtm_type != RTM_DELETE &&
		    (rtm->rtm_flags & RTF_HOST) == 0) {
			sa = (struct sockaddr *)(void *)(rtm + 1);
			for (i = 0; i < RTAX_MAX; i++) {
				if ((rtm->rtm_addrs & (1 << i)) == 0) continue;
				if (i == RTAX_DST) dst = sa;
				if (i == RTAX_GATEWAY) gw = sa;
				sa = (struct sockaddr *)(void *)((char *)sa + CONFIGD_ROUNDUP(sa->sa_len));
			}
			if (dst != NULL && dst->sa_family == family) {
				int	is_def = 0;

				if (family == AF_INET) {
					is_def = (((struct sockaddr_in *)(void *)dst)->sin_addr.s_addr == 0);
				} else if (family == AF_INET6) {
					is_def = IN6_IS_ADDR_UNSPECIFIED(&((struct sockaddr_in6 *)(void *)dst)->sin6_addr);
				}
				if (is_def && ((rtm->rtm_flags & RTF_GATEWAY) || rtm->rtm_index != 0)) {
					found = 1;
					if (ifname != NULL && ifname_sz >= IFNAMSIZ && rtm->rtm_index != 0) {
						(void)if_indextoname(rtm->rtm_index, ifname);
					}
					if (router != NULL && router_sz > 0 && gw != NULL && gw->sa_family == family) {
						if (family == AF_INET) {
							(void)inet_ntop(AF_INET,
									&((struct sockaddr_in *)(void *)gw)->sin_addr,
									router, (socklen_t)router_sz);
						} else if (family == AF_INET6) {
							(void)inet_ntop(AF_INET6,
									&((struct sockaddr_in6 *)(void *)gw)->sin6_addr,
									router, (socklen_t)router_sz);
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

static int
ipv6_prefix_len(const struct sockaddr *netmask)
{
	const struct sockaddr_in6	*m6;
	int				bits = 0, i;

	if (netmask == NULL || netmask->sa_family != AF_INET6) return 64;
	m6 = (const struct sockaddr_in6 *)(const void *)netmask;
	for (i = 0; i < 16; i++) {
		uint8_t	b = m6->sin6_addr.s6_addr[i];

		while (b & 0x80) {
			bits++;
			b <<= 1;
		}
		if (b != 0) break;
	}
	return bits;
}

static void
read_resolv_conf_arrays(CFMutableArrayRef servers, CFMutableArrayRef domains)
{
	FILE	*fp = fopen(RESOLV_PATH, "r");
	char	line[256];

	if (fp == NULL) return;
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
			char	*p = strstr(line, kw);

			if (p != NULL) {
				p += strlen(kw);
				while (*p != '\0') {
					char	tok[192];
					size_t	n = 0;

					while (*p == ' ' || *p == '\t') p++;
					if (*p == '\0' || *p == '\n' || *p == '\r' || *p == '#') break;
					while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r' && n + 1 < sizeof(tok)) {
						tok[n++] = *p++;
					}
					tok[n] = '\0';
					if (n > 0) {
						CFStringRef	s = CFStringCreateWithCString(NULL, tok, kCFStringEncodingUTF8);

						if (s != NULL) {
							CFArrayAppendValue(domains, s);
							CFRelease(s);
						}
					}
				}
			}
		}
	}
	fclose(fp);
}

static void
snapshot_auto_dns_from_resolv(void)
{
	CFMutableArrayRef	servers = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
	CFMutableArrayRef	domains = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);

	read_resolv_conf_arrays(servers, domains);
	if (g_auto_dns_servers != NULL) CFRelease(g_auto_dns_servers);
	if (g_auto_dns_domains != NULL) CFRelease(g_auto_dns_domains);
	g_auto_dns_servers = CFArrayCreateCopy(NULL, servers);
	g_auto_dns_domains = CFArrayCreateCopy(NULL, domains);
	CFRelease(servers);
	CFRelease(domains);
}

static void
sync_setup_dns_to_resolv(void)
{
	CFArrayRef		servers = NULL;
	CFArrayRef		domains = NULL;
	CFPropertyListRef	setup_plist = NULL;
	CFDataRef		setup_data = (CFDataRef)CFDictionaryGetValue(g_store, CFSTR("Setup:/Network/Global/DNS"));
	const char		*tmp_path = "/etc/resolv.conf.configd.tmp";
	FILE			*fp;
	struct stat		st;
	CFMutableDictionaryRef	dns_dict;

	if (setup_data != NULL) {
		setup_plist = CFPropertyListCreateWithData(NULL, setup_data, kCFPropertyListImmutable, NULL, NULL);
		if (setup_plist != NULL && CFGetTypeID(setup_plist) == CFDictionaryGetTypeID()) {
			CFTypeRef	sv = CFDictionaryGetValue((CFDictionaryRef)setup_plist, CFSTR("ServerAddresses"));
			CFTypeRef	dv = CFDictionaryGetValue((CFDictionaryRef)setup_plist, CFSTR("SearchDomains"));

			if (sv != NULL && CFGetTypeID(sv) == CFArrayGetTypeID()) servers = (CFArrayRef)sv;
			if (dv != NULL && CFGetTypeID(dv) == CFArrayGetTypeID()) domains = (CFArrayRef)dv;
		}
	} else {
		servers = g_auto_dns_servers;
		domains = g_auto_dns_domains;
	}

	fp = fopen(tmp_path, "w");
	if (fp != NULL) {
		CFIndex	i, n;

		fprintf(fp, "# Generated by configd\n");
		if (domains != NULL && (n = CFArrayGetCount(domains)) > 0) {
			int	wrote = 0;

			for (i = 0; i < n; i++) {
				CFTypeRef	e = CFArrayGetValueAtIndex(domains, i);
				char		buf[256];

				if (e != NULL && CFGetTypeID(e) == CFStringGetTypeID() &&
				    CFStringGetCString((CFStringRef)e, buf, sizeof(buf), kCFStringEncodingUTF8) &&
				    buf[0] != '\0') {
					fprintf(fp, "%s%s", wrote ? " " : "search ", buf);
					wrote = 1;
				}
			}
			if (wrote) fputc('\n', fp);
		}
		if (servers != NULL && (n = CFArrayGetCount(servers)) > 0) {
			for (i = 0; i < n; i++) {
				CFTypeRef	e = CFArrayGetValueAtIndex(servers, i);
				char		buf[256];

				if (e != NULL && CFGetTypeID(e) == CFStringGetTypeID() &&
				    CFStringGetCString((CFStringRef)e, buf, sizeof(buf), kCFStringEncodingUTF8) &&
				    buf[0] != '\0') {
					fprintf(fp, "nameserver %s\n", buf);
				}
			}
		}
		fclose(fp);
		(void)chmod(tmp_path, 0644);
		if (rename(tmp_path, RESOLV_PATH) == 0 && stat(RESOLV_PATH, &st) == 0) {
			g_resolv_seen = 1;
			g_resolv_mtime = st.st_mtime;
			g_resolv_size = st.st_size;
			g_resolv_ino = st.st_ino;
		}
	}

	dns_dict = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
					     &kCFTypeDictionaryValueCallBacks);
	if (servers != NULL && CFArrayGetCount(servers) > 0) {
		CFDictionarySetValue(dns_dict, CFSTR("ServerAddresses"), servers);
	}
	if (domains != NULL && CFArrayGetCount(domains) > 0) {
		CFDictionarySetValue(dns_dict, CFSTR("SearchDomains"), domains);
	}
	if (CFDictionaryGetCount(dns_dict) > 0) {
		CFDataRef	d = serialize_plist(dns_dict);

		if (d != NULL) {
			CFDictionarySetValue(g_store, CFSTR("State:/Network/Global/DNS"), d);
			CFDictionarySetValue(g_store, CFSTR("State:/Network/Service/eden-primary/DNS"), d);
			CFSetAddValue(g_system_keys, CFSTR("State:/Network/Global/DNS"));
			CFSetAddValue(g_system_keys, CFSTR("State:/Network/Service/eden-primary/DNS"));
			notify_key_changed(CFSTR("State:/Network/Global/DNS"));
			notify_key_changed(CFSTR("State:/Network/Service/eden-primary/DNS"));
			CFRelease(d);
		}
	}
	CFRelease(dns_dict);
	if (setup_plist != NULL) CFRelease(setup_plist);
}

static CFStringRef
copy_current_location(void)
{
	const char	*path = "/Library/Preferences/SystemConfiguration/preferences.plist";
	FILE		*fp = fopen(path, "rb");
	CFStringRef	result = NULL;

	if (fp != NULL) {
		char	*buf = NULL;
		long	 len;

		if (fseek(fp, 0, SEEK_END) == 0 && (len = ftell(fp)) > 0 &&
		    len <= 4 * 1024 * 1024 && fseek(fp, 0, SEEK_SET) == 0) {
			buf = malloc((size_t)len);
			if (buf != NULL && fread(buf, 1, (size_t)len, fp) == (size_t)len) {
				CFDataRef data = CFDataCreate(NULL, (const UInt8 *)buf, (CFIndex)len);
				if (data != NULL) {
					CFPropertyListRef plist =
						CFPropertyListCreateWithData(NULL, data,
							kCFPropertyListImmutable, NULL, NULL);
					if (plist != NULL) {
						if (CFGetTypeID(plist) == CFDictionaryGetTypeID()) {
							CFTypeRef v = CFDictionaryGetValue((CFDictionaryRef)plist,
								CFSTR("CurrentSet"));
							if (v != NULL && CFGetTypeID(v) == CFStringGetTypeID()) {
								result = CFStringCreateCopy(NULL, (CFStringRef)v);
							}
						}
						CFRelease(plist);
					}
					CFRelease(data);
				}
			}
			free(buf);
		}
		fclose(fp);
	}
	if (result == NULL) {
		result = CFStringCreateWithCString(NULL, "/Sets/eden-primary",
						   kCFStringEncodingUTF8);
	}
	return result;
}

static void
refresh_system_keys(int force)
{
	struct stat		st;
	time_t			now = time(NULL);
	int			resolv_changed = 0;
	CFMutableSetRef		seen;
	CFMutableArrayRef	servers, domains;
	CFMutableDictionaryRef	dns_dict, global_v4, global_v6, proxies_dict, host_dict, sys_dict;
	struct ifaddrs		*ifs = NULL, *ifa;
	char			primary_if4[IFNAMSIZ], router4[INET_ADDRSTRLEN];
	char			primary_if6[IFNAMSIZ], router6[INET6_ADDRSTRLEN];
	char			route_if4[IFNAMSIZ], route_if6[IFNAMSIZ];
	char			hostname[256];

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
	    CFDictionaryContainsKey(g_store, CFSTR("State:/Network/Global/Proxies"))) {
		return;
	}
	g_last_refresh = now;

	seen = CFSetCreateMutable(NULL, 0, &kCFTypeSetCallBacks);

	/* 1. DNS from /etc/resolv.conf (preserve Setup:/Network/Global/DNS overrides) */
	if (g_setup_dns_active) {
		if (resolv_changed) {
			snapshot_auto_dns_from_resolv();
			sync_setup_dns_to_resolv();
		}
		CFSetAddValue(seen, CFSTR("State:/Network/Global/DNS"));
		CFSetAddValue(seen, CFSTR("State:/Network/Service/eden-primary/DNS"));
	} else {
		servers = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
		domains = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
		read_resolv_conf_arrays(servers, domains);
		if (g_auto_dns_servers != NULL) CFRelease(g_auto_dns_servers);
		if (g_auto_dns_domains != NULL) CFRelease(g_auto_dns_domains);
		g_auto_dns_servers = CFArrayCreateCopy(NULL, servers);
		g_auto_dns_domains = CFArrayCreateCopy(NULL, domains);

		dns_dict = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
						     &kCFTypeDictionaryValueCallBacks);
		if (CFArrayGetCount(servers) > 0) {
			CFDictionarySetValue(dns_dict, CFSTR("ServerAddresses"), servers);
		}
		if (CFArrayGetCount(domains) > 0) {
			CFDictionarySetValue(dns_dict, CFSTR("SearchDomains"), domains);
		}
		if (CFDictionaryGetCount(dns_dict) > 0) {
			store_set_system_plist(CFSTR("State:/Network/Global/DNS"), dns_dict, seen);
			store_set_system_plist(CFSTR("State:/Network/Service/eden-primary/DNS"), dns_dict, seen);
		}
		CFRelease(servers);
		CFRelease(domains);
		CFRelease(dns_dict);
	}

	/* 2. Interfaces: IPv4, IPv6, and Link state */
	primary_if4[0] = '\0';
	primary_if6[0] = '\0';
	(void)query_default_route(AF_INET, route_if4, sizeof(route_if4), router4, sizeof(router4));
	(void)query_default_route(AF_INET6, route_if6, sizeof(route_if6), router6, sizeof(router6));

	if (getifaddrs(&ifs) == 0) {
		CFMutableDictionaryRef	v4_by_if = CFDictionaryCreateMutable(NULL, 0,
						&kCFTypeDictionaryKeyCallBacks,
						&kCFTypeDictionaryValueCallBacks);
		CFMutableDictionaryRef	v6_by_if = CFDictionaryCreateMutable(NULL, 0,
						&kCFTypeDictionaryKeyCallBacks,
						&kCFTypeDictionaryValueCallBacks);

		for (ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
			CFStringRef	ifk;

			if (ifa->ifa_name == NULL || (ifa->ifa_flags & IFF_LOOPBACK) != 0) continue;

			/* Publish link state for every non-loopback interface */
			{
				char			lkey[128];
				CFStringRef		lks;
				CFMutableDictionaryRef	ld = CFDictionaryCreateMutable(NULL, 0,
								&kCFTypeDictionaryKeyCallBacks,
								&kCFTypeDictionaryValueCallBacks);
				int			active = ((ifa->ifa_flags & (IFF_UP | IFF_RUNNING)) == (IFF_UP | IFF_RUNNING));

				CFDictionarySetValue(ld, CFSTR("Active"), active ? kCFBooleanTrue : kCFBooleanFalse);
				snprintf(lkey, sizeof(lkey), "State:/Network/Interface/%s/Link", ifa->ifa_name);
				lks = CFStringCreateWithCString(NULL, lkey, kCFStringEncodingUTF8);
				if (lks != NULL) {
					store_set_system_plist(lks, ld, seen);
					CFRelease(lks);
				}
				CFRelease(ld);
			}

			if (ifa->ifa_addr == NULL || (ifa->ifa_flags & IFF_UP) == 0) continue;
			ifk = CFStringCreateWithCString(NULL, ifa->ifa_name, kCFStringEncodingUTF8);
			if (ifk == NULL) continue;

			if (ifa->ifa_addr->sa_family == AF_INET) {
				char			addr_s[INET_ADDRSTRLEN], mask_s[INET_ADDRSTRLEN];
				CFMutableDictionaryRef	ifd;
				CFMutableArrayRef	addrs, masks;
				CFStringRef		as, ms;

				if (inet_ntop(AF_INET, &((struct sockaddr_in *)(void *)ifa->ifa_addr)->sin_addr,
					      addr_s, sizeof(addr_s)) != NULL) {
					if (route_if4[0] != '\0' && strcmp(ifa->ifa_name, route_if4) == 0) {
						strlcpy(primary_if4, ifa->ifa_name, sizeof(primary_if4));
					} else if (primary_if4[0] == '\0' ||
						   (strncmp(ifa->ifa_name, "en", 2) == 0 && strncmp(primary_if4, "en", 2) != 0)) {
						strlcpy(primary_if4, ifa->ifa_name, sizeof(primary_if4));
					}
					ifd = (CFMutableDictionaryRef)CFDictionaryGetValue(v4_by_if, ifk);
					if (ifd == NULL) {
						ifd = CFDictionaryCreateMutable(NULL, 0,
							&kCFTypeDictionaryKeyCallBacks,
							&kCFTypeDictionaryValueCallBacks);
						addrs = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
						masks = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
						CFDictionarySetValue(ifd, CFSTR("Addresses"), addrs);
						CFDictionarySetValue(ifd, CFSTR("SubnetMasks"), masks);
						CFRelease(addrs);
						CFRelease(masks);
						CFDictionarySetValue(v4_by_if, ifk, ifd);
						CFRelease(ifd);
						ifd = (CFMutableDictionaryRef)CFDictionaryGetValue(v4_by_if, ifk);
					}
					addrs = (CFMutableArrayRef)CFDictionaryGetValue(ifd, CFSTR("Addresses"));
					masks = (CFMutableArrayRef)CFDictionaryGetValue(ifd, CFSTR("SubnetMasks"));
					as = CFStringCreateWithCString(NULL, addr_s, kCFStringEncodingUTF8);
					if (as != NULL) {
						CFArrayAppendValue(addrs, as);
						CFRelease(as);
					}
					if (ifa->ifa_netmask != NULL &&
					    inet_ntop(AF_INET, &((struct sockaddr_in *)(void *)ifa->ifa_netmask)->sin_addr,
						      mask_s, sizeof(mask_s)) != NULL) {
						ms = CFStringCreateWithCString(NULL, mask_s, kCFStringEncodingUTF8);
						if (ms != NULL) {
							CFArrayAppendValue(masks, ms);
							CFRelease(ms);
						}
					}
					if (router4[0] != '\0' && (route_if4[0] == '\0' || strcmp(ifa->ifa_name, route_if4) == 0)) {
						CFStringRef	rs = CFStringCreateWithCString(NULL, router4, kCFStringEncodingUTF8);
						if (rs != NULL) {
							CFDictionarySetValue(ifd, CFSTR("Router"), rs);
							CFRelease(rs);
						}
					}
				}
			} else if (ifa->ifa_addr->sa_family == AF_INET6) {
				struct in6_addr		a6 = ((struct sockaddr_in6 *)(void *)ifa->ifa_addr)->sin6_addr;
				char			addr_s[INET6_ADDRSTRLEN];
				CFMutableDictionaryRef	ifd;
				CFMutableArrayRef	addrs, prefixes;
				CFStringRef		as;
				int			plen;
				CFNumberRef		pnum;

				if (IN6_IS_ADDR_LINKLOCAL(&a6)) {
					a6.s6_addr[2] = 0;
					a6.s6_addr[3] = 0;
				}
				if (inet_ntop(AF_INET6, &a6, addr_s, sizeof(addr_s)) != NULL) {
					if (route_if6[0] != '\0' && strcmp(ifa->ifa_name, route_if6) == 0) {
						strlcpy(primary_if6, ifa->ifa_name, sizeof(primary_if6));
					} else if (primary_if6[0] == '\0' ||
						   (!IN6_IS_ADDR_LINKLOCAL(&a6) && strncmp(ifa->ifa_name, "en", 2) == 0)) {
						strlcpy(primary_if6, ifa->ifa_name, sizeof(primary_if6));
					}
					ifd = (CFMutableDictionaryRef)CFDictionaryGetValue(v6_by_if, ifk);
					if (ifd == NULL) {
						ifd = CFDictionaryCreateMutable(NULL, 0,
							&kCFTypeDictionaryKeyCallBacks,
							&kCFTypeDictionaryValueCallBacks);
						addrs = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
						prefixes = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
						CFDictionarySetValue(ifd, CFSTR("Addresses"), addrs);
						CFDictionarySetValue(ifd, CFSTR("PrefixLength"), prefixes);
						CFRelease(addrs);
						CFRelease(prefixes);
						CFDictionarySetValue(v6_by_if, ifk, ifd);
						CFRelease(ifd);
						ifd = (CFMutableDictionaryRef)CFDictionaryGetValue(v6_by_if, ifk);
					}
					addrs = (CFMutableArrayRef)CFDictionaryGetValue(ifd, CFSTR("Addresses"));
					prefixes = (CFMutableArrayRef)CFDictionaryGetValue(ifd, CFSTR("PrefixLength"));
					as = CFStringCreateWithCString(NULL, addr_s, kCFStringEncodingUTF8);
					if (as != NULL) {
						CFArrayAppendValue(addrs, as);
						CFRelease(as);
					}
					plen = ipv6_prefix_len(ifa->ifa_netmask);
					pnum = CFNumberCreate(NULL, kCFNumberIntType, &plen);
					if (pnum != NULL) {
						CFArrayAppendValue(prefixes, pnum);
						CFRelease(pnum);
					}
					if (router6[0] != '\0' && (route_if6[0] == '\0' || strcmp(ifa->ifa_name, route_if6) == 0)) {
						CFStringRef	rs = CFStringCreateWithCString(NULL, router6, kCFStringEncodingUTF8);
						if (rs != NULL) {
							CFDictionarySetValue(ifd, CFSTR("Router"), rs);
							CFRelease(rs);
						}
					}
				}
			}
			CFRelease(ifk);
		}
		freeifaddrs(ifs);

		/* Commit per-interface IPv4 dicts */
		{
			CFIndex	n = CFDictionaryGetCount(v4_by_if);
			if (n > 0) {
				const void	**ks = malloc((size_t)n * sizeof(void *));
				const void	**vs = malloc((size_t)n * sizeof(void *));
				if (ks != NULL && vs != NULL) {
					CFIndex	i;
					CFDictionaryGetKeysAndValues(v4_by_if, ks, vs);
					for (i = 0; i < n; i++) {
						char		ifname[IFNAMSIZ], key_s[128];
						CFStringRef	ks_full;

						if (!cfstring_to_cstr((CFStringRef)ks[i], ifname, sizeof(ifname))) continue;
						snprintf(key_s, sizeof(key_s), "State:/Network/Interface/%s/IPv4", ifname);
						ks_full = CFStringCreateWithCString(NULL, key_s, kCFStringEncodingUTF8);
						if (ks_full != NULL) {
							store_set_system_plist(ks_full, (CFPropertyListRef)vs[i], seen);
							CFRelease(ks_full);
						}
					}
				}
				free(ks);
				free(vs);
			}
		}

		/* Commit per-interface IPv6 dicts */
		{
			CFIndex	n = CFDictionaryGetCount(v6_by_if);
			if (n > 0) {
				const void	**ks = malloc((size_t)n * sizeof(void *));
				const void	**vs = malloc((size_t)n * sizeof(void *));
				if (ks != NULL && vs != NULL) {
					CFIndex	i;
					CFDictionaryGetKeysAndValues(v6_by_if, ks, vs);
					for (i = 0; i < n; i++) {
						char		ifname[IFNAMSIZ], key_s[128];
						CFStringRef	ks_full;

						if (!cfstring_to_cstr((CFStringRef)ks[i], ifname, sizeof(ifname))) continue;
						snprintf(key_s, sizeof(key_s), "State:/Network/Interface/%s/IPv6", ifname);
						ks_full = CFStringCreateWithCString(NULL, key_s, kCFStringEncodingUTF8);
						if (ks_full != NULL) {
							store_set_system_plist(ks_full, (CFPropertyListRef)vs[i], seen);
							CFRelease(ks_full);
						}
					}
				}
				free(ks);
				free(vs);
			}
		}

		CFRelease(v4_by_if);
		CFRelease(v6_by_if);
	}

	if (primary_if4[0] != '\0') {
		CFStringRef	pif = CFStringCreateWithCString(NULL, primary_if4, kCFStringEncodingUTF8);

		global_v4 = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
						      &kCFTypeDictionaryValueCallBacks);
		if (pif != NULL) {
			CFDictionarySetValue(global_v4, CFSTR("PrimaryInterface"), pif);
			CFRelease(pif);
		}
		CFDictionarySetValue(global_v4, CFSTR("PrimaryService"), CFSTR("eden-primary"));
		if (router4[0] != '\0') {
			CFStringRef	rs = CFStringCreateWithCString(NULL, router4, kCFStringEncodingUTF8);
			if (rs != NULL) {
				CFDictionarySetValue(global_v4, CFSTR("Router"), rs);
				CFRelease(rs);
			}
		}
		store_set_system_plist(CFSTR("State:/Network/Global/IPv4"), global_v4, seen);
		CFRelease(global_v4);
	}

	if (primary_if6[0] != '\0') {
		CFStringRef	pif = CFStringCreateWithCString(NULL, primary_if6, kCFStringEncodingUTF8);

		global_v6 = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
						      &kCFTypeDictionaryValueCallBacks);
		if (pif != NULL) {
			CFDictionarySetValue(global_v6, CFSTR("PrimaryInterface"), pif);
			CFRelease(pif);
		}
		CFDictionarySetValue(global_v6, CFSTR("PrimaryService"), CFSTR("eden-primary"));
		if (router6[0] != '\0') {
			CFStringRef	rs = CFStringCreateWithCString(NULL, router6, kCFStringEncodingUTF8);
			if (rs != NULL) {
				CFDictionarySetValue(global_v6, CFSTR("Router"), rs);
				CFRelease(rs);
			}
		}
		store_set_system_plist(CFSTR("State:/Network/Global/IPv6"), global_v6, seen);
		CFRelease(global_v6);
	}

	/* 3. Proxies */
	proxies_dict = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
						 &kCFTypeDictionaryValueCallBacks);
	{
		int		zero = 0, one = 1;
		CFNumberRef	n0 = CFNumberCreate(NULL, kCFNumberIntType, &zero);
		CFNumberRef	n1 = CFNumberCreate(NULL, kCFNumberIntType, &one);

		if (n0 != NULL) {
			CFDictionarySetValue(proxies_dict, CFSTR("HTTPEnable"), n0);
			CFDictionarySetValue(proxies_dict, CFSTR("HTTPSEnable"), n0);
			CFRelease(n0);
		}
		if (n1 != NULL) {
			CFDictionarySetValue(proxies_dict, CFSTR("FTPPassive"), n1);
			CFRelease(n1);
		}
	}
	store_set_system_plist(CFSTR("State:/Network/Global/Proxies"), proxies_dict, seen);
	CFRelease(proxies_dict);

	/* 4. Hostnames */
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
	store_set_system_plist(CFSTR("Setup:/Network/HostNames"), host_dict, seen);
	store_set_system_plist(CFSTR("Setup:/System"), sys_dict, seen);
	CFRelease(host_dict);
	CFRelease(sys_dict);

	/* 5. Location (Setup: dictionary carrying CurrentSet) */
	{
		CFMutableDictionaryRef setup_dict =
			CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
						  &kCFTypeDictionaryValueCallBacks);
		if (setup_dict != NULL) {
			CFStringRef cur = copy_current_location();
			if (cur != NULL) {
				CFDictionarySetValue(setup_dict, CFSTR("CurrentSet"), cur);
				CFRelease(cur);
			}
			store_set_system_plist(CFSTR("Setup:"), setup_dict, seen);
			CFRelease(setup_dict);
		}
	}

	store_prune_stale_system_keys(seen);
	CFRelease(seen);
}

static void *
event_monitor_thread(void *arg)
{
	int	kq, rt_fd, etc_fd = -1, resolv_fd = -1;

	(void)arg;
	kq = kqueue();
	if (kq < 0) return NULL;

	rt_fd = socket(PF_ROUTE, SOCK_RAW, 0);
	if (rt_fd >= 0) {
		int		fl = fcntl(rt_fd, F_GETFL, 0);
		struct kevent	ev;

		if (fl >= 0) (void)fcntl(rt_fd, F_SETFL, fl | O_NONBLOCK);
		EV_SET(&ev, (uintptr_t)rt_fd, EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, NULL);
		(void)kevent(kq, &ev, 1, NULL, 0, NULL);
	}

	etc_fd = open("/etc", O_RDONLY | O_EVTONLY);
	if (etc_fd < 0) etc_fd = open("/etc", O_RDONLY);
	if (etc_fd >= 0) {
		struct kevent	ev;

		EV_SET(&ev, (uintptr_t)etc_fd, EVFILT_VNODE, EV_ADD | EV_ENABLE | EV_CLEAR,
		       NOTE_WRITE | NOTE_RENAME, 0, NULL);
		(void)kevent(kq, &ev, 1, NULL, 0, NULL);
	}

	resolv_fd = open(RESOLV_PATH, O_RDONLY | O_EVTONLY);
	if (resolv_fd < 0) resolv_fd = open(RESOLV_PATH, O_RDONLY);
	if (resolv_fd >= 0) {
		struct kevent	ev;

		EV_SET(&ev, (uintptr_t)resolv_fd, EVFILT_VNODE, EV_ADD | EV_ENABLE | EV_CLEAR,
		       NOTE_WRITE | NOTE_DELETE | NOTE_RENAME | NOTE_ATTRIB | NOTE_EXTEND, 0, NULL);
		(void)kevent(kq, &ev, 1, NULL, 0, NULL);
	}

	while (g_running) {
		struct kevent	evs[8];
		int		n = kevent(kq, NULL, 0, evs, 8, NULL);
		int		i, need_refresh = 0;

		if (n <= 0) {
			if (n < 0 && errno == EINTR) continue;
			break;
		}
		for (i = 0; i < n; i++) {
			if (rt_fd >= 0 && (int)evs[i].ident == rt_fd) {
				char	rbuf[2048];
				while (read(rt_fd, rbuf, sizeof(rbuf)) > 0) {
					/* drain all routing socket events */
				}
				need_refresh = 1;
			} else if (resolv_fd >= 0 && (int)evs[i].ident == resolv_fd) {
				if (evs[i].fflags & (NOTE_DELETE | NOTE_RENAME)) {
					close(resolv_fd);
					resolv_fd = open(RESOLV_PATH, O_RDONLY | O_EVTONLY);
					if (resolv_fd < 0) resolv_fd = open(RESOLV_PATH, O_RDONLY);
					if (resolv_fd >= 0) {
						struct kevent	ev;
						EV_SET(&ev, (uintptr_t)resolv_fd, EVFILT_VNODE,
						       EV_ADD | EV_ENABLE | EV_CLEAR,
						       NOTE_WRITE | NOTE_DELETE | NOTE_RENAME | NOTE_ATTRIB | NOTE_EXTEND,
						       0, NULL);
						(void)kevent(kq, &ev, 1, NULL, 0, NULL);
					}
				}
				need_refresh = 1;
			} else if (etc_fd >= 0 && (int)evs[i].ident == etc_fd) {
				if (resolv_fd < 0) {
					resolv_fd = open(RESOLV_PATH, O_RDONLY | O_EVTONLY);
					if (resolv_fd < 0) resolv_fd = open(RESOLV_PATH, O_RDONLY);
					if (resolv_fd >= 0) {
						struct kevent	ev;
						EV_SET(&ev, (uintptr_t)resolv_fd, EVFILT_VNODE,
						       EV_ADD | EV_ENABLE | EV_CLEAR,
						       NOTE_WRITE | NOTE_DELETE | NOTE_RENAME | NOTE_ATTRIB | NOTE_EXTEND,
						       0, NULL);
						(void)kevent(kq, &ev, 1, NULL, 0, NULL);
					}
				}
				need_refresh = 1;
			}
		}
		if (need_refresh) {
			send_internal_wakeup();
		}
	}

	if (resolv_fd >= 0) close(resolv_fd);
	if (etc_fd >= 0) close(etc_fd);
	if (rt_fd >= 0) close(rt_fd);
	close(kq);
	return NULL;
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
	if (CFEqual(key, CFSTR("Setup:/Network/Global/DNS")) && !g_setup_dns_active) {
		snapshot_auto_dns_from_resolv();
	}
	CFDictionarySetValue(g_store, key, val);
	CFSetAddValue(g_client_keys, key);
	if (is_session) {
		sc_session_t	*s = session_find(server);

		if (s != NULL) CFSetAddValue(s->session_keys, key);
	}
	if (CFEqual(key, CFSTR("Setup:/Network/Global/DNS"))) {
		g_setup_dns_active = 1;
		sync_setup_dns_to_resolv();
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
	if (CFEqual(ks, CFSTR("Setup:/Network/Global/DNS"))) {
		g_setup_dns_active = 0;
		sync_setup_dns_to_resolv();
	}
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
	if (s->notify_port != MACH_PORT_NULL && CFSetGetCount(s->changed_keys) > 0) {
		mach_msg_header_t	msg;

		memset(&msg, 0, sizeof(msg));
		msg.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
		msg.msgh_size = sizeof(msg);
		msg.msgh_remote_port = s->notify_port;
		msg.msgh_id = s->notify_msgid;
		(void)mach_msg(&msg, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
			       sizeof(msg), 0, MACH_PORT_NULL, 0, MACH_PORT_NULL);
	}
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
	if (in->msgh_id == CONFIGD_INTERNAL_REFRESH_MSGID) {
		if (g_running) refresh_system_keys(1);
		((mig_reply_error_t *)out)->RetCode = MIG_NO_REPLY;
		return TRUE;
	}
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
	pthread_t	mon_tid;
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
	g_system_keys = CFSetCreateMutable(NULL, 0, &kCFTypeSetCallBacks);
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

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &g_refresh_port);
	if (kr == KERN_SUCCESS) {
		(void)mach_port_insert_right(mach_task_self(), g_refresh_port, g_refresh_port,
					     MACH_MSG_TYPE_MAKE_SEND);
		(void)mach_port_move_member(mach_task_self(), g_refresh_port, g_portset);
	}

	if (pthread_create(&mon_tid, NULL, event_monitor_thread, NULL) == 0) {
		pthread_detach(mon_tid);
	}

	req = calloc(1, req_sz);
	rep = calloc(1, rep_sz);
	if (req == NULL || rep == NULL) return 1;

	fprintf(stderr, "configd: serving %s (event-driven PF_ROUTE)\n", svc);
	while (g_running) {
		mach_msg_option_t	opts = MACH_RCV_MSG | MACH_RCV_TRAILER_TYPE(MACH_MSG_TRAILER_FORMAT_0) |
					       MACH_RCV_TRAILER_ELEMENTS(MACH_RCV_TRAILER_AUDIT);

		kr = mach_msg(req, opts, 0, (mach_msg_size_t)req_sz, g_portset,
			      MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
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
