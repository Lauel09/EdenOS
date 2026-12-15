/* SPDX-License-Identifier: MPL-2.0
 *
 * scutil: SystemConfiguration command-line utility (EdenOS implementation).
 *
 * --dns prints the DNS configuration obtained with dns_configuration_copy()
 * using Apple's own dnsinfo log printer (dnsinfo_logging.h), so the output
 * shape is the one scutil --dns produces on macOS. The dynamic store is not
 * reachable without configd, so --show reports that honestly.
 *
 * --get/--set read and write the System/System (and System/Network/HostNames)
 * values of /Library/Preferences/SystemConfiguration/preferences.plist, the
 * same file the macOS SCPreferences APIs use.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <ifaddrs.h>
#include <mach/mach.h>
#include <net/if.h>
#include <netinet/in.h>
#include <servers/bootstrap.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <syslog.h>
#include <unistd.h>

#include <dnsinfo.h>
#include "config.h"

/* dnsinfo_logging.h needs only the sockaddr formatter from SCPrivate.h; the
 * SDK has no SystemConfiguration, so skip that header and provide it. */
#define _SCPRIVATE_H 1
void _SC_sockaddr_to_string(const struct sockaddr *address, char *buf, size_t bufLen);

static void sc_log(int level, const char *fmt, ...);
#define my_log sc_log
#include "dnsinfo_logging.h"

#define PREFS_PATH "/Library/Preferences/SystemConfiguration/preferences.plist"

static void
sc_log(int level, const char *fmt, ...)
{
	va_list		ap;
	CFStringRef	f, s;
	CFIndex		max;
	char		*buf;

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
		printf("%s\n", buf);
	}
	free(buf);
	CFRelease(s);
	return;
}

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

static int
same_subnet(const struct sockaddr *addr, const struct sockaddr *mask, const struct sockaddr *peer)
{
	if ((addr == NULL) || (mask == NULL) || (peer == NULL)) return 0;
	if ((addr->sa_family != peer->sa_family) || (mask->sa_family != peer->sa_family)) return 0;
	if (addr->sa_family == AF_INET) {
		const struct sockaddr_in	*a = (const struct sockaddr_in *)addr;
		const struct sockaddr_in	*m = (const struct sockaddr_in *)mask;
		const struct sockaddr_in	*p = (const struct sockaddr_in *)peer;

		return ((a->sin_addr.s_addr & m->sin_addr.s_addr) ==
			(p->sin_addr.s_addr & m->sin_addr.s_addr));
	}
	if (addr->sa_family == AF_INET6) {
		const struct sockaddr_in6	*a = (const struct sockaddr_in6 *)addr;
		const struct sockaddr_in6	*m = (const struct sockaddr_in6 *)mask;
		const struct sockaddr_in6	*p = (const struct sockaddr_in6 *)peer;
		int				i;

		for (i = 0; i < 16; i++) {
			if ((a->sin6_addr.s6_addr[i] & m->sin6_addr.s6_addr[i]) !=
			    (p->sin6_addr.s6_addr[i] & m->sin6_addr.s6_addr[i])) {
				return 0;
			}
		}
		return 1;
	}
	return 0;
}

/* Compares family and address only: getsockname() reports the ephemeral
 * source port, an interface address has port 0, and padding may differ. */
static int
same_address(const struct sockaddr *a, const struct sockaddr *b)
{
	if ((a == NULL) || (b == NULL) || (a->sa_family != b->sa_family)) return 0;
	if (a->sa_family == AF_INET) {
		return ((const struct sockaddr_in *)a)->sin_addr.s_addr ==
		       ((const struct sockaddr_in *)b)->sin_addr.s_addr;
	}
	if (a->sa_family == AF_INET6) {
		return memcmp(&((const struct sockaddr_in6 *)a)->sin6_addr,
			      &((const struct sockaddr_in6 *)b)->sin6_addr,
			      sizeof(struct in6_addr)) == 0;
	}
	return 0;
}

/* Finds the interface the kernel routes to this nameserver and whether the
 * server is on-link (same subnet as the interface address). */
static int
resolver_interface(const struct sockaddr *ns, unsigned int *if_index, char *if_name,
		   size_t if_name_len, int *is_direct)
{
	struct sockaddr_storage	ss, local;
	socklen_t		len, ss_len;
	int			fd, found = 0;
	struct ifaddrs		*ifs, *ifa;

	if (ns == NULL) return 0;
	memset(&ss, 0, sizeof(ss));
	if ((ns->sa_family == AF_INET) &&
	    ((ns->sa_len == 0) || (ns->sa_len == sizeof(struct sockaddr_in)))) {
		memcpy(&ss, ns, sizeof(struct sockaddr_in));
		((struct sockaddr_in *)&ss)->sin_port = htons(53);
		ss_len = sizeof(struct sockaddr_in);
	} else if ((ns->sa_family == AF_INET6) &&
		   ((ns->sa_len == 0) || (ns->sa_len == sizeof(struct sockaddr_in6)))) {
		memcpy(&ss, ns, sizeof(struct sockaddr_in6));
		((struct sockaddr_in6 *)&ss)->sin6_port = htons(53);
		ss_len = sizeof(struct sockaddr_in6);
	} else {
		return 0;
	}
	fd = socket(ss.ss_family, SOCK_DGRAM, 0);
	if (fd < 0) return 0;
	if (connect(fd, (struct sockaddr *)&ss, ss_len) < 0) {
		close(fd);
		return 0;
	}
	len = sizeof(local);
	if (getsockname(fd, (struct sockaddr *)&local, &len) < 0) {
		close(fd);
		return 0;
	}
	close(fd);
	if (getifaddrs(&ifs) != 0) return 0;
	for (ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
		if (!same_address(ifa->ifa_addr, (struct sockaddr *)&local)) continue;
		*if_index = if_nametoindex(ifa->ifa_name);
		if (*if_index == 0) continue;
		strlcpy(if_name, ifa->ifa_name, if_name_len);
		*is_direct = same_subnet(ifa->ifa_addr, ifa->ifa_netmask, ns);
		found = 1;
		break;
	}
	freeifaddrs(ifs);
	return found;
}

static void
enrich_resolvers(dns_config_t *config)
{
	int i;

	for (i = 0; i < config->n_resolver; i++) {
		dns_resolver_t	*r = config->resolver[i];
		unsigned int	if_index = 0;
		char		if_name[IF_NAMESIZE];
		int		is_direct = 0;

		/* dnsinfo stores a domain only for explicit resolver entries and
		 * no empty options string; normalize what libsystem_configuration
		 * synthesizes so the printed shape matches macOS. */
		if ((r->domain != NULL) && (r->n_search > 0) &&
		    (strcmp(r->domain, r->search[0]) == 0)) {
			free(r->domain);
			r->domain = NULL;
		}
		if ((r->options != NULL) && (r->options[0] == '\0')) {
			free(r->options);
			r->options = NULL;
		}
		if ((r->n_nameserver > 0) &&
		    resolver_interface(r->nameserver[0], &if_index, if_name,
				       sizeof(if_name), &is_direct)) {
			r->if_index = if_index;
			if (r->if_name == NULL) r->if_name = strdup(if_name);
			r->reach_flags = kSCNetworkReachabilityFlagsReachable;
			if (is_direct) {
				r->reach_flags |= kSCNetworkReachabilityFlagsIsDirect;
			}
		}
		r->flags |= DNS_RESOLVER_FLAGS_REQUEST_A_RECORDS;
	}
	return;
}

static void
show_dns(void)
{
	dns_config_t	*config;
	int		i;

	config = dns_configuration_copy();
	if (config == NULL) {
		printf("No DNS configuration available\n");
		exit(1);
	}
	enrich_resolvers(config);
	_dns_configuration_log(config, FALSE, NULL);
	if ((config->n_resolver > 0) && (config->resolver != NULL)) {
		sc_log(LOG_INFO, "%s", "");
		sc_log(LOG_INFO, "%s", "DNS configuration (for scoped queries)");
		for (i = 0; i < config->n_resolver; i++) {
			dns_resolver_t	*r = config->resolver[i];
			uint32_t	flags = r->flags;

			r->flags |= DNS_RESOLVER_FLAGS_SCOPED;
			_dns_resolver_log(config->version, r, i + 1, FALSE, NULL);
			r->flags = flags;
		}
	}
	dns_configuration_free(config);
	exit(0);
}

static CFMutableDictionaryRef
prefs_copy(void)
{
	CFDataRef		data;
	CFMutableDictionaryRef	dict = NULL;
	CFPropertyListRef	plist;
	int			fd;
	off_t			size;
	UInt8			*buf;

	fd = open(PREFS_PATH, O_RDONLY);
	if (fd < 0) return NULL;
	size = lseek(fd, 0, SEEK_END);
	if (size <= 0) { close(fd); return NULL; }
	if (lseek(fd, 0, SEEK_SET) != 0) { close(fd); return NULL; }
	buf = malloc((size_t)size);
	if (buf == NULL) { close(fd); return NULL; }
	if (read(fd, buf, (size_t)size) != size) {
		close(fd);
		free(buf);
		return NULL;
	}
	close(fd);
	data = CFDataCreate(NULL, buf, (CFIndex)size);
	free(buf);
	if (data == NULL) return NULL;
	plist = CFPropertyListCreateWithData(NULL, data, kCFPropertyListMutableContainersAndLeaves,
					    NULL, NULL);
	CFRelease(data);
	if ((plist != NULL) && (CFGetTypeID(plist) == CFDictionaryGetTypeID())) {
		dict = (CFMutableDictionaryRef)plist;
	} else if (plist != NULL) {
		CFRelease(plist);
	}
	return dict;
}

static int
prefs_save(CFDictionaryRef dict)
{
	CFDataRef	data;
	int		fd;
	const UInt8	*buf;
	CFIndex		len;
	char		tmp[sizeof(PREFS_PATH) + 16];

	data = CFPropertyListCreateData(NULL, dict, kCFPropertyListXMLFormat_v1_0, 0, NULL);
	if (data == NULL) return -1;
	snprintf(tmp, sizeof(tmp), "%s.tmp", PREFS_PATH);
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) {
		CFRelease(data);
		return -1;
	}
	buf = CFDataGetBytePtr(data);
	len = CFDataGetLength(data);
	if (write(fd, buf, (size_t)len) != len) {
		close(fd);
		unlink(tmp);
		CFRelease(data);
		return -1;
	}
	fsync(fd);
	close(fd);
	if (rename(tmp, PREFS_PATH) != 0) {
		unlink(tmp);
		CFRelease(data);
		return -1;
	}
	CFRelease(data);
	return 0;
}

static CFStringRef
pref_parent_path(const char *pref)
{
	if (!strcmp(pref, "ComputerName")) return CFSTR("/System/System");
	if (!strcmp(pref, "HostName")) return CFSTR("/System/System");
	if (!strcmp(pref, "LocalHostName")) return CFSTR("/System/Network/HostNames");
	return NULL;
}

static CFMutableDictionaryRef
prefs_dict_at(CFMutableDictionaryRef root, CFStringRef path, int create)
{
	CFArrayRef		parts;
	CFMutableDictionaryRef	dict = root;
	CFIndex			i;

	parts = CFStringCreateArrayBySeparatingStrings(NULL, path, CFSTR("/"));
	for (i = 0; i < CFArrayGetCount(parts); i++) {
		CFStringRef		key = CFArrayGetValueAtIndex(parts, i);
		CFMutableDictionaryRef	next;

		if (CFStringGetLength(key) == 0) continue;
		next = (CFMutableDictionaryRef)CFDictionaryGetValue(dict, key);
		if ((next == NULL) && create) {
			next = CFDictionaryCreateMutable(NULL, 0,
							 &kCFTypeDictionaryKeyCallBacks,
							 &kCFTypeDictionaryValueCallBacks);
			CFDictionarySetValue(dict, key, next);
			CFRelease(next);
		}
		if ((next == NULL) || (CFGetTypeID(next) != CFDictionaryGetTypeID())) {
			dict = NULL;
			break;
		}
		dict = next;
	}
	CFRelease(parts);
	return dict;
}

static int
prefs_get(const char *pref)
{
	CFStringRef		path = pref_parent_path(pref);
	CFMutableDictionaryRef	root, dict;
	CFStringRef		key, value;
	char			buf[1024];

	if (path == NULL) {
		fprintf(stderr, "scutil: unsupported preference %s\n", pref);
		return 1;
	}
	root = prefs_copy();
	if (root == NULL) {
		fprintf(stderr, "%s: not set\n", pref);
		return 1;
	}
	dict = prefs_dict_at(root, path, 0);
	key = CFStringCreateWithCString(NULL, pref, kCFStringEncodingUTF8);
	value = (dict != NULL) ? (CFStringRef)CFDictionaryGetValue(dict, key) : NULL;
	CFRelease(key);
	if ((value != NULL) && (CFGetTypeID(value) == CFStringGetTypeID())) {
		CFStringGetCString(value, buf, sizeof(buf), kCFStringEncodingUTF8);
		printf("%s\n", buf);
	} else {
		fprintf(stderr, "%s: not set\n", pref);
		value = NULL;
	}
	CFRelease(root);
	return value != NULL ? 0 : 1;
}

static int
prefs_set(const char *pref, const char *value)
{
	CFStringRef		path = pref_parent_path(pref);
	CFMutableDictionaryRef	root, dict;
	CFStringRef		key, val;
	int			rc;

	if (path == NULL) {
		fprintf(stderr, "scutil: unsupported preference %s\n", pref);
		return 1;
	}
	if (geteuid() != 0) {
		fprintf(stderr, "Permission denied.\n");
		return 1;
	}
	root = prefs_copy();
	if (root == NULL) {
		fprintf(stderr, "Could not open prefs\n");
		return 1;
	}
	dict = prefs_dict_at(root, path, 1);
	key = CFStringCreateWithCString(NULL, pref, kCFStringEncodingUTF8);
	if (value == NULL) {
		char	line[1024];

		if (fgets(line, sizeof(line), stdin) == NULL) line[0] = '\0';
		line[strcspn(line, "\n")] = '\0';
		val = CFStringCreateWithCString(NULL, line, kCFStringEncodingUTF8);
	} else {
		val = CFStringCreateWithCString(NULL, value, kCFStringEncodingUTF8);
	}
	if ((dict == NULL) || (val == NULL)) {
		fprintf(stderr, "%s: could not set\n", pref);
		CFRelease(root);
		return 1;
	}
	CFDictionarySetValue(dict, key, val);
	rc = prefs_save(root);
	CFRelease(val);
	CFRelease(key);
	CFRelease(root);
	if (rc != 0) {
		fprintf(stderr, "%s: could not save prefs\n", pref);
		return 1;
	}
	return 0;
}

static void
print_indent(int indent)
{
	int	i;

	for (i = 0; i < indent; i++) putchar(' ');
}

static void
sc_print_value(CFTypeRef obj, int indent)
{
	if (obj == NULL) {
		printf("<null>\n");
		return;
	}
	CFTypeID	tid = CFGetTypeID(obj);

	if (tid == CFStringGetTypeID()) {
		char	buf[1024];

		if (CFStringGetCString((CFStringRef)obj, buf, sizeof(buf), kCFStringEncodingUTF8)) {
			printf("%s\n", buf);
		} else {
			printf("<string>\n");
		}
	} else if (tid == CFNumberGetTypeID()) {
		long long	v = 0;

		if (CFNumberGetValue((CFNumberRef)obj, kCFNumberLongLongType, &v)) {
			printf("%lld\n", v);
		} else {
			double	d = 0;

			CFNumberGetValue((CFNumberRef)obj, kCFNumberDoubleType, &d);
			printf("%g\n", d);
		}
	} else if (tid == CFBooleanGetTypeID()) {
		printf("%s\n", CFBooleanGetValue((CFBooleanRef)obj) ? "TRUE" : "FALSE");
	} else if (tid == CFArrayGetTypeID()) {
		CFArrayRef	arr = (CFArrayRef)obj;
		CFIndex		i, n = CFArrayGetCount(arr);

		printf("<array> {\n");
		for (i = 0; i < n; i++) {
			print_indent(indent + 2);
			printf("%ld : ", (long)i);
			sc_print_value(CFArrayGetValueAtIndex(arr, i), indent + 2);
		}
		print_indent(indent);
		printf("}\n");
	} else if (tid == CFDictionaryGetTypeID()) {
		CFDictionaryRef	dict = (CFDictionaryRef)obj;
		CFIndex		i, n = CFDictionaryGetCount(dict);

		printf("<dictionary> {\n");
		if (n > 0) {
			const void	**ks = malloc((size_t)n * sizeof(void *));
			const void	**vs = malloc((size_t)n * sizeof(void *));

			if (ks != NULL && vs != NULL) {
				CFDictionaryGetKeysAndValues(dict, ks, vs);
				for (i = 0; i < n; i++) {
					char	kbuf[512];

					print_indent(indent + 2);
					if (CFGetTypeID(ks[i]) == CFStringGetTypeID() &&
					    CFStringGetCString((CFStringRef)ks[i], kbuf, sizeof(kbuf), kCFStringEncodingUTF8)) {
						printf("%s : ", kbuf);
					} else {
						printf("<key> : ");
					}
					sc_print_value(vs[i], indent + 2);
				}
			}
			free(ks);
			free(vs);
		}
		print_indent(indent);
		printf("}\n");
	} else if (tid == CFDataGetTypeID()) {
		CFIndex	len = CFDataGetLength((CFDataRef)obj);

		printf("<data> 0x(%ld bytes)\n", (long)len);
	} else {
		printf("<CFType %lu>\n", (unsigned long)tid);
	}
}

static int
dynamic_store_open(mach_port_t *session_out)
{
	const char	*svc = getenv("CONFIGD_SERVICE_NAME");
	mach_port_t	server = MACH_PORT_NULL;
	mach_port_t	session = MACH_PORT_NULL;
	int		status = -1;
	kern_return_t	kr;

	if (svc == NULL || svc[0] == '\0') svc = SCD_SERVER;
	kr = bootstrap_look_up(bootstrap_port, svc, &server);
	if (kr != KERN_SUCCESS) {
		fprintf(stderr, "scutil: could not reach %s (%s)\n", svc, bootstrap_strerror(kr));
		return -1;
	}
	kr = configopen(server, "scutil", 6, NULL, 0, &session, &status);
	mach_port_deallocate(mach_task_self(), server);
	if (kr != KERN_SUCCESS || status != 0 || session == MACH_PORT_NULL) {
		fprintf(stderr, "scutil: configopen failed (kr=%d status=%d)\n", kr, status);
		return -1;
	}
	*session_out = session;
	return 0;
}

static int
dynamic_store_show(const char *key)
{
	mach_port_t		session = MACH_PORT_NULL;
	xmlDataOut_t		data = NULL;
	mach_msg_type_number_t	dataCnt = 0;
	int			inst = 0, status = -1;
	kern_return_t		kr;
	CFDataRef		cfdata;
	CFPropertyListRef	plist;

	if (dynamic_store_open(&session) != 0) return 1;
	kr = configget(session, key, (mach_msg_type_number_t)strlen(key),
		       &data, &dataCnt, &inst, &status);
	mach_port_deallocate(mach_task_self(), session);
	if (kr != KERN_SUCCESS) {
		fprintf(stderr, "scutil: configget failed (kr=%d)\n", kr);
		return 1;
	}
	if (status != 0 || data == NULL || dataCnt == 0) {
		if (data != NULL && dataCnt > 0) {
			vm_deallocate(mach_task_self(), (vm_address_t)data, dataCnt);
		}
		fprintf(stderr, "  No such key\n");
		return 1;
	}
	cfdata = CFDataCreateWithBytesNoCopy(NULL, (const UInt8 *)data, (CFIndex)dataCnt, kCFAllocatorNull);
	plist = (cfdata != NULL)
		? CFPropertyListCreateWithData(NULL, cfdata, kCFPropertyListImmutable, NULL, NULL)
		: NULL;
	if (cfdata != NULL) CFRelease(cfdata);
	vm_deallocate(mach_task_self(), (vm_address_t)data, dataCnt);
	if (plist == NULL) {
		fprintf(stderr, "scutil: failed to decode value for %s\n", key);
		return 1;
	}
	sc_print_value(plist, 0);
	CFRelease(plist);
	return 0;
}

static int
dynamic_store_list(const char *pattern)
{
	mach_port_t		session = MACH_PORT_NULL;
	xmlDataOut_t		data = NULL;
	mach_msg_type_number_t	dataCnt = 0;
	int			status = -1;
	kern_return_t		kr;
	CFDataRef		cfdata;
	CFPropertyListRef	plist;
	const char		*pat = (pattern != NULL && pattern[0] != '\0') ? pattern : ".*";

	if (dynamic_store_open(&session) != 0) return 1;
	kr = configlist(session, pat, (mach_msg_type_number_t)strlen(pat), 1,
			&data, &dataCnt, &status);
	mach_port_deallocate(mach_task_self(), session);
	if (kr != KERN_SUCCESS || status != 0 || data == NULL || dataCnt == 0) {
		if (data != NULL && dataCnt > 0) {
			vm_deallocate(mach_task_self(), (vm_address_t)data, dataCnt);
		}
		fprintf(stderr, "scutil: configlist failed (kr=%d status=%d)\n", kr, status);
		return 1;
	}
	cfdata = CFDataCreateWithBytesNoCopy(NULL, (const UInt8 *)data, (CFIndex)dataCnt, kCFAllocatorNull);
	plist = (cfdata != NULL)
		? CFPropertyListCreateWithData(NULL, cfdata, kCFPropertyListImmutable, NULL, NULL)
		: NULL;
	if (cfdata != NULL) CFRelease(cfdata);
	vm_deallocate(mach_task_self(), (vm_address_t)data, dataCnt);
	if (plist == NULL || CFGetTypeID(plist) != CFArrayGetTypeID()) {
		if (plist != NULL) CFRelease(plist);
		return 1;
	}
	{
		CFArrayRef	arr = (CFArrayRef)plist;
		CFIndex		i, n = CFArrayGetCount(arr);

		for (i = 0; i < n; i++) {
			char	buf[512];

			if (CFStringGetCString((CFStringRef)CFArrayGetValueAtIndex(arr, i),
					       buf, sizeof(buf), kCFStringEncodingUTF8)) {
				printf("  subKey [%ld] = %s\n", (long)i, buf);
			}
		}
	}
	CFRelease(plist);
	return 0;
}

static void
usage(const char *prog)
{
	fprintf(stderr,
		"usage: %s --dns\n"
		"       %s --get ComputerName|HostName|LocalHostName\n"
		"       %s --set ComputerName|HostName|LocalHostName [newval]\n"
		"       %s --show dynamic-store-key\n"
		"       %s --list [regex-pattern]\n",
		prog, prog, prog, prog, prog);
	exit(1);
}

int
main(int argc, char *argv[])
{
	static const struct option	longopts[] = {
		{ "dns",  no_argument,       NULL, 0 },
		{ "get",  required_argument, NULL, 0 },
		{ "set",  required_argument, NULL, 0 },
		{ "show", required_argument, NULL, 0 },
		{ "list", optional_argument, NULL, 0 },
		{ NULL,   0,                 NULL, 0 }
	};
	int	opt, opti;

	while ((opt = getopt_long(argc, argv, "", longopts, &opti)) != -1) {
		switch (opt) {
		case 0 :
			if (!strcmp(longopts[opti].name, "dns")) {
				show_dns();
			} else if (!strcmp(longopts[opti].name, "get")) {
				return prefs_get(optarg);
			} else if (!strcmp(longopts[opti].name, "set")) {
				return prefs_set(optarg, (optind < argc) ? argv[optind] : NULL);
			} else if (!strcmp(longopts[opti].name, "show")) {
				return dynamic_store_show(optarg);
			} else if (!strcmp(longopts[opti].name, "list")) {
				const char *pat = optarg ? optarg : (optind < argc ? argv[optind] : ".*");
				return dynamic_store_list(pat);
			}
			break;
		default :
			usage(argv[0]);
		}
	}
	usage(argv[0]);
	return 1;
}
