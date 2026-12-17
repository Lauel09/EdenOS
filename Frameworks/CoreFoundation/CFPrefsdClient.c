/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * CFPrefsdClient.c — XPC client connecting CFPreferences to cfprefsd.
 * Talks the Eden cfprefsd wire contract (CoreServices/cfprefsd/main.c):
 *   CFPREFS_OP_GET=1, SET=2, SYNC=3, COPY_KEY_LIST=4, APP_VALUE=5.
 * Falls back cleanly to local CFXMLPreferencesDomain when cfprefsd is
 * unreachable (e.g. early boot).
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFBundle.h>
#include <CoreFoundation/CFPreferences.h>
#include <CoreFoundation/CFPropertyList.h>
#include <dispatch/dispatch.h>
#include <errno.h>
#include <mach/mach.h>
#include <mach/task.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xpc/xpc.h>

extern kern_return_t bootstrap_look_up(mach_port_t bp, const char *service_name, mach_port_t *sp);
extern xpc_endpoint_t xpc_endpoint_create_bs_from_port(mach_port_t port);

enum {
	CFPREFS_OP_GET           = 1,
	CFPREFS_OP_SET           = 2,
	CFPREFS_OP_SYNC          = 3,
	CFPREFS_OP_COPY_KEY_LIST = 4,
	CFPREFS_OP_APP_VALUE     = 5,
};

static pthread_mutex_t g_cfpd_lock = PTHREAD_MUTEX_INITIALIZER;
static xpc_connection_t g_cfpd_conn = NULL;
static dispatch_queue_t g_cfpd_queue = NULL;

static xpc_connection_t cfpd_get_conn(void) {
	pthread_mutex_lock(&g_cfpd_lock);
	if (g_cfpd_conn) {
		xpc_connection_t c = g_cfpd_conn;
		pthread_mutex_unlock(&g_cfpd_lock);
		return c;
	}

	mach_port_t bp = MACH_PORT_NULL, svc = MACH_PORT_NULL;
	if (task_get_special_port(mach_task_self(), TASK_BOOTSTRAP_PORT, &bp) == KERN_SUCCESS &&
	    MACH_PORT_VALID(bp)) {
		if (bootstrap_look_up(bp, "com.apple.cfprefsd.daemon", &svc) != KERN_SUCCESS) {
			svc = MACH_PORT_NULL;
		}
		if (svc == MACH_PORT_NULL &&
		    bootstrap_look_up(bp, "com.apple.cfprefsd.agent", &svc) != KERN_SUCCESS) {
			svc = MACH_PORT_NULL;
		}
	}

	if (svc == MACH_PORT_NULL) {
		pthread_mutex_unlock(&g_cfpd_lock);
		return NULL;
	}

	if (!g_cfpd_queue) {
		g_cfpd_queue = dispatch_queue_create("com.eden.cfprefsd.client", DISPATCH_QUEUE_SERIAL);
	}
	xpc_endpoint_t ep = xpc_endpoint_create_bs_from_port(svc);
	xpc_connection_t conn = NULL;
	if (ep) {
		conn = xpc_connection_create_from_endpoint(ep);
		xpc_release(ep);
	}
	if (conn) {
		xpc_connection_set_target_queue(conn, g_cfpd_queue);
		xpc_connection_set_event_handler(conn, ^(xpc_object_t event) {
			if (xpc_get_type(event) == XPC_TYPE_ERROR) {
				pthread_mutex_lock(&g_cfpd_lock);
				if (g_cfpd_conn == conn) {
					g_cfpd_conn = NULL;
				}
				pthread_mutex_unlock(&g_cfpd_lock);
			}
		});
		xpc_connection_resume(conn);
		g_cfpd_conn = conn;
	}
	pthread_mutex_unlock(&g_cfpd_lock);
	return conn;
}

static bool cfpd_resolve_domain(CFStringRef appName, char *buf, size_t sz) {
	if (!appName || !buf || sz == 0) return false;
	if (CFEqual(appName, kCFPreferencesAnyApplication)) {
		snprintf(buf, sz, ".GlobalPreferences");
		return true;
	}
	if (CFEqual(appName, kCFPreferencesCurrentApplication)) {
		CFBundleRef mb = CFBundleGetMainBundle();
		CFStringRef bid = mb ? CFBundleGetIdentifier(mb) : NULL;
		if (bid && CFStringGetCString(bid, buf, (CFIndex)sz, kCFStringEncodingUTF8) && buf[0]) {
			return true;
		}
		const char *prog = getprogname();
		if (prog && prog[0]) {
			snprintf(buf, sz, "%s", prog);
			return true;
		}
		snprintf(buf, sz, ".GlobalPreferences");
		return true;
	}
	return CFStringGetCString(appName, buf, (CFIndex)sz, kCFStringEncodingUTF8) && buf[0] != '\0';
}

static xpc_object_t cfpd_make_req(int64_t op, const char *domain, CFStringRef user, CFStringRef host) {
	xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(req, "CFPreferencesOperation", op);
	xpc_dictionary_set_string(req, "CFPreferencesDomain", domain);
	bool any_user = (user != NULL && CFEqual(user, kCFPreferencesAnyUser));
	bool cur_host = (host != NULL && CFEqual(host, kCFPreferencesCurrentHost));
	xpc_dictionary_set_bool(req, "CFPreferencesAnyUser", any_user);
	xpc_dictionary_set_bool(req, "CFPreferencesCurrentHost", cur_host);
	if (!any_user) {
		const char *home = getenv("HOME");
		if (home && home[0] == '/') {
			xpc_dictionary_set_string(req, "CFPreferencesHomeDir", home);
		}
	}
	return req;
}

static xpc_object_t cfpd_send_sync(xpc_connection_t conn, xpc_object_t req) {
	xpc_object_t reply = xpc_connection_send_message_with_reply_sync(conn, req);
	if (!reply) return NULL;
	if (xpc_get_type(reply) != XPC_TYPE_DICTIONARY) {
		xpc_release(reply);
		return NULL;
	}
	return reply;
}

static CFDictionaryRef cfpd_decode_dict(xpc_object_t reply) {
	size_t plen = 0;
	const void *pdata = xpc_dictionary_get_data(reply, "CFPreferencesPayload", &plen);
	if (!pdata || plen == 0) return NULL;
	CFDataRef data = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)pdata, (CFIndex)plen);
	if (!data) return NULL;
	CFPropertyListRef plist = CFPropertyListCreateWithData(
		kCFAllocatorDefault, data, kCFPropertyListImmutable, NULL, NULL);
	CFRelease(data);
	if (!plist) return NULL;
	if (CFGetTypeID(plist) != CFDictionaryGetTypeID()) {
		CFRelease(plist);
		return NULL;
	}
	return (CFDictionaryRef)plist;
}

CFPropertyListRef _CFPrefsdCopyValue(CFStringRef key, CFStringRef appName,
                                     CFStringRef user, CFStringRef host,
                                     Boolean *handled) {
	if (handled) *handled = false;
	if (!key || !appName) return NULL;
	xpc_connection_t conn = cfpd_get_conn();
	if (!conn) return NULL;

	char domain[256];
	if (!cfpd_resolve_domain(appName, domain, sizeof(domain))) return NULL;

	xpc_object_t req = cfpd_make_req(CFPREFS_OP_GET, domain, user, host);
	xpc_object_t reply = cfpd_send_sync(conn, req);
	xpc_release(req);
	if (!reply) return NULL;

	int64_t err = xpc_dictionary_get_int64(reply, "CFPreferencesError");
	CFPropertyListRef result = NULL;
	if (err == 0) {
		CFDictionaryRef dict = cfpd_decode_dict(reply);
		if (dict) {
			CFTypeRef v = CFDictionaryGetValue(dict, key);
			if (v) result = CFRetain(v);
			CFRelease(dict);
		}
		if (handled) *handled = true;
	}
	xpc_release(reply);
	return result;
}

CFDictionaryRef _CFPrefsdCopyMultiple(CFArrayRef keysToFetch, CFStringRef appName,
                                      CFStringRef user, CFStringRef host,
                                      Boolean *handled) {
	if (handled) *handled = false;
	if (!appName) return NULL;
	xpc_connection_t conn = cfpd_get_conn();
	if (!conn) return NULL;

	char domain[256];
	if (!cfpd_resolve_domain(appName, domain, sizeof(domain))) return NULL;

	xpc_object_t req = cfpd_make_req(CFPREFS_OP_GET, domain, user, host);
	xpc_object_t reply = cfpd_send_sync(conn, req);
	xpc_release(req);
	if (!reply) return NULL;

	int64_t err = xpc_dictionary_get_int64(reply, "CFPreferencesError");
	CFDictionaryRef result = NULL;
	if (err == 0) {
		CFDictionaryRef dict = cfpd_decode_dict(reply);
		if (dict) {
			if (!keysToFetch) {
				result = dict;
			} else {
				CFIndex cnt = CFArrayGetCount(keysToFetch);
				CFMutableDictionaryRef out = CFDictionaryCreateMutable(
					kCFAllocatorDefault, cnt,
					&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
				if (out) {
					for (CFIndex i = 0; i < cnt; i++) {
						CFStringRef k = (CFStringRef)CFArrayGetValueAtIndex(keysToFetch, i);
						CFTypeRef v = k ? CFDictionaryGetValue(dict, k) : NULL;
						if (v) CFDictionarySetValue(out, k, v);
					}
				}
				CFRelease(dict);
				result = out;
			}
		} else {
			result = CFDictionaryCreate(kCFAllocatorDefault, NULL, NULL, 0,
			                            &kCFTypeDictionaryKeyCallBacks,
			                            &kCFTypeDictionaryValueCallBacks);
		}
		if (handled) *handled = true;
	}
	xpc_release(reply);
	return result;
}

Boolean _CFPrefsdSetMultiple(CFDictionaryRef keysToSet, CFArrayRef keysToRemove,
                             CFStringRef appName, CFStringRef user, CFStringRef host) {
	if (!appName) return false;
	xpc_connection_t conn = cfpd_get_conn();
	if (!conn) return false;

	char domain[256];
	if (!cfpd_resolve_domain(appName, domain, sizeof(domain))) return false;

	xpc_object_t req = cfpd_make_req(CFPREFS_OP_SET, domain, user, host);
	CFDataRef payload = NULL;
	if (keysToSet && CFDictionaryGetCount(keysToSet) > 0) {
		payload = CFPropertyListCreateData(kCFAllocatorDefault, keysToSet,
		                                   kCFPropertyListBinaryFormat_v1_0, 0, NULL);
		if (payload) {
			xpc_dictionary_set_data(req, "CFPreferencesPayload",
			                        CFDataGetBytePtr(payload), (size_t)CFDataGetLength(payload));
		}
	}

	char **del_bufs = NULL;
	CFIndex del_cnt = 0;
	if (keysToRemove && (del_cnt = CFArrayGetCount(keysToRemove)) > 0) {
		xpc_object_t del_arr = xpc_array_create(NULL, 0);
		del_bufs = calloc((size_t)del_cnt, sizeof(char *));
		for (CFIndex i = 0; i < del_cnt; i++) {
			CFStringRef k = (CFStringRef)CFArrayGetValueAtIndex(keysToRemove, i);
			if (!k || CFGetTypeID(k) != CFStringGetTypeID()) continue;
			CFIndex max_sz = CFStringGetMaximumSizeForEncoding(
				CFStringGetLength(k), kCFStringEncodingUTF8) + 1;
			char *s = malloc((size_t)max_sz);
			if (s && CFStringGetCString(k, s, max_sz, kCFStringEncodingUTF8)) {
				del_bufs[i] = s;
				xpc_array_set_string(del_arr, XPC_ARRAY_APPEND, s);
			} else {
				free(s);
			}
		}
		xpc_dictionary_set_value(req, "CFPreferencesDeleteKeys", del_arr);
		xpc_release(del_arr);
	}

	xpc_object_t reply = cfpd_send_sync(conn, req);
	xpc_release(req);
	if (payload) CFRelease(payload);
	if (del_bufs) {
		for (CFIndex i = 0; i < del_cnt; i++) free(del_bufs[i]);
		free(del_bufs);
	}
	if (!reply) return false;
	int64_t err = xpc_dictionary_get_int64(reply, "CFPreferencesError");
	xpc_release(reply);
	return (err == 0);
}

Boolean _CFPrefsdSetValue(CFStringRef key, CFTypeRef value, CFStringRef appName,
                          CFStringRef user, CFStringRef host) {
	if (!key || !appName) return false;
	if (value) {
		const void *ks[1] = { key };
		const void *vs[1] = { value };
		CFDictionaryRef d = CFDictionaryCreate(kCFAllocatorDefault, ks, vs, 1,
		                                       &kCFTypeDictionaryKeyCallBacks,
		                                       &kCFTypeDictionaryValueCallBacks);
		if (!d) return false;
		Boolean ok = _CFPrefsdSetMultiple(d, NULL, appName, user, host);
		CFRelease(d);
		return ok;
	} else {
		const void *ks[1] = { key };
		CFArrayRef arr = CFArrayCreate(kCFAllocatorDefault, ks, 1, &kCFTypeArrayCallBacks);
		if (!arr) return false;
		Boolean ok = _CFPrefsdSetMultiple(NULL, arr, appName, user, host);
		CFRelease(arr);
		return ok;
	}
}

Boolean _CFPrefsdSynchronize(CFStringRef appName, CFStringRef user, CFStringRef host,
                             Boolean *handled) {
	if (handled) *handled = false;
	if (!appName) return false;
	xpc_connection_t conn = cfpd_get_conn();
	if (!conn) return false;

	char domain[256];
	if (!cfpd_resolve_domain(appName, domain, sizeof(domain))) return false;

	xpc_object_t req = cfpd_make_req(CFPREFS_OP_SYNC, domain, user, host);
	xpc_object_t reply = cfpd_send_sync(conn, req);
	xpc_release(req);
	if (!reply) return false;

	int64_t err = xpc_dictionary_get_int64(reply, "CFPreferencesError");
	xpc_release(reply);
	if (handled) *handled = true;
	return (err == 0);
}

CFArrayRef _CFPrefsdCopyKeyList(CFStringRef appName, CFStringRef user, CFStringRef host,
                                Boolean *handled) {
	if (handled) *handled = false;
	if (!appName) return NULL;
	xpc_connection_t conn = cfpd_get_conn();
	if (!conn) return NULL;

	char domain[256];
	if (!cfpd_resolve_domain(appName, domain, sizeof(domain))) return NULL;

	xpc_object_t req = cfpd_make_req(CFPREFS_OP_COPY_KEY_LIST, domain, user, host);
	xpc_object_t reply = cfpd_send_sync(conn, req);
	xpc_release(req);
	if (!reply) return NULL;

	int64_t err = xpc_dictionary_get_int64(reply, "CFPreferencesError");
	CFArrayRef result = NULL;
	if (err == 0) {
		xpc_object_t keys = xpc_dictionary_get_value(reply, "CFPreferencesKeyList");
		if (keys && xpc_get_type(keys) == XPC_TYPE_ARRAY) {
			size_t n = xpc_array_get_count(keys);
			if (n > 0) {
				CFMutableArrayRef arr = CFArrayCreateMutable(
					kCFAllocatorDefault, (CFIndex)n, &kCFTypeArrayCallBacks);
				for (size_t i = 0; i < n; i++) {
					const char *s = xpc_array_get_string(keys, i);
					if (s) {
						CFStringRef cs = CFStringCreateWithCString(
							kCFAllocatorDefault, s, kCFStringEncodingUTF8);
						if (cs) {
							CFArrayAppendValue(arr, cs);
							CFRelease(cs);
						}
					}
				}
				result = arr;
			}
		}
		if (handled) *handled = true;
	}
	xpc_release(reply);
	return result;
}

CFPropertyListRef _CFPrefsdCopyAppValue(CFStringRef key, CFStringRef appName,
                                        Boolean *handled) {
	if (handled) *handled = false;
	if (!key || !appName) return NULL;
	xpc_connection_t conn = cfpd_get_conn();
	if (!conn) return NULL;

	char domain[256];
	if (!cfpd_resolve_domain(appName, domain, sizeof(domain))) return NULL;
	char kbuf[512];
	if (!CFStringGetCString(key, kbuf, sizeof(kbuf), kCFStringEncodingUTF8)) return NULL;

	xpc_object_t req = cfpd_make_req(CFPREFS_OP_APP_VALUE, domain,
	                                 kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
	xpc_dictionary_set_string(req, "CFPreferencesKey", kbuf);
	xpc_object_t reply = cfpd_send_sync(conn, req);
	xpc_release(req);
	if (!reply) return NULL;

	int64_t err = xpc_dictionary_get_int64(reply, "CFPreferencesError");
	CFPropertyListRef result = NULL;
	if (err == 0) {
		size_t plen = 0;
		const void *pdata = xpc_dictionary_get_data(reply, "CFPreferencesPayload", &plen);
		if (pdata && plen > 0) {
			CFDataRef data = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)pdata, (CFIndex)plen);
			if (data) {
				result = CFPropertyListCreateWithData(
					kCFAllocatorDefault, data, kCFPropertyListImmutable, NULL, NULL);
				CFRelease(data);
			}
		}
		if (handled) *handled = true;
	} else if (err == -ENOENT) {
		if (handled) *handled = true;
	}
	xpc_release(reply);
	return result;
}
