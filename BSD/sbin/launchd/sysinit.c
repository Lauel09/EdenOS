/*
 * Copyright (c) 2026 ravynOS. All rights reserved.
 *
 * PID 1 system identity initialization (kern.hostname / kern.osversion /
 * kern.osproductversion).
 *
 * Apple: the system launchd initializes these at boot.  In Apple's
 * open-source launchd (support/launchctl.c):
 *   - system_specific_bootstrap() sets kern.hostname to "localhost" when no
 *     name has been configured;
 *   - do_sysversion_sysctl() / copySystemBuildVersion() set kern.osversion
 *     from /System/Library/CoreServices/SystemVersion.plist.
 * The XNU sysctl handler for kern.osproductversion (kern_sysctl.c) documents
 * that the value "Can only ever be set by launchd, and only once at boot".
 * The ravyn launchd port omitted this initialization, leaving all three
 * sysctls empty (PROGRESS.md defect 3; Z5/Z6 cross-lane requests).
 *
 * This is a ravyn-original helper so the Apple-derived launchd sources stay
 * untouched apart from a single call site.  It deliberately avoids a
 * CoreFoundation dependency: PID 1 launchd here links only libSystem, and
 * CoreFoundation is not safe before launchd has finished setting up its Mach
 * bootstrap.  The SystemVersion.plist XML is a fixed, small, trusted file.
 */
#include <sys/types.h>
#include <sys/sysctl.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SYSTEMVERSION_PLIST      "/System/Library/CoreServices/SystemVersion.plist"
#define EDEN_MIN_MAXFILES        122880
#define EDEN_MIN_MAXFILESPERPROC 61440

static int
sysctl_get_string(const char *name, char *buf, size_t buflen)
{
	size_t len = buflen;

	buf[0] = '\0';
	if (sysctlbyname(name, buf, &len, NULL, 0) == -1)
		return -1;
	if (len == 0)
		buf[0] = '\0';
	return 0;
}

static int
sysctl_set_string(const char *name, const char *value)
{
	return sysctlbyname(name, NULL, NULL, value, strlen(value) + 1);
}

static void
sysctl_raise_int_min(const char *name, int min_value)
{
	int cur = 0;
	size_t len = sizeof(cur);

	if (sysctlbyname(name, &cur, &len, NULL, 0) == 0 && len == sizeof(cur) &&
	    cur < min_value)
		(void)sysctlbyname(name, NULL, NULL, &min_value, sizeof(min_value));
}

/*
 * Extract the value of <key>KEY</key><string>VALUE</string> from an XML
 * property list.  Whitespace between the tags is tolerated.
 */
static int
plist_string_value(const char *plist, const char *key, char *value, size_t vallen)
{
	char needle[128];
	const char *p, *end;
	size_t len;
	int n;

	n = snprintf(needle, sizeof(needle), "<key>%s</key>", key);
	if (n <= 0 || (size_t)n >= sizeof(needle))
		return -1;
	p = strstr(plist, needle);
	if (p == NULL)
		return -1;
	p += strlen(needle);
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
		p++;
	if (strncmp(p, "<string>", 8) != 0)
		return -1;
	p += 8;
	end = strstr(p, "</string>");
	if (end == NULL)
		return -1;
	len = (size_t)(end - p);
	if (len == 0 || len >= vallen)
		return -1;
	memcpy(value, p, len);
	value[len] = '\0';
	return 0;
}

static char *
read_systemversion_plist(void)
{
	FILE *fp;
	char *buf;
	long len;

	fp = fopen(SYSTEMVERSION_PLIST, "r");
	if (fp == NULL)
		return NULL;
	if (fseek(fp, 0, SEEK_END) != 0 || (len = ftell(fp)) < 0 || len > 64 * 1024 ||
	    fseek(fp, 0, SEEK_SET) != 0) {
		fclose(fp);
		return NULL;
	}
	buf = malloc((size_t)len + 1);
	if (buf == NULL) {
		fclose(fp);
		return NULL;
	}
	if (fread(buf, 1, (size_t)len, fp) != (size_t)len) {
		free(buf);
		fclose(fp);
		return NULL;
	}
	buf[len] = '\0';
	fclose(fp);
	return buf;
}

void
ravyn_pid1_sysinit(void)
{
	char cur[256];
	char value[128];
	char *plist;

	/* Apple default when no hostname is configured. */
	if (sysctl_get_string("kern.hostname", cur, sizeof(cur)) == 0 && cur[0] == '\0')
		(void)sysctl_set_string("kern.hostname", "localhost");

	/*
	 * Raise open-file limits to match macOS defaults so setrlimit(RLIMIT_NOFILE)
	 * above OPEN_MAX (10240) succeeds. Raise kern.maxfiles before
	 * kern.maxfilesperproc and never lower higher kernel values.
	 */
	sysctl_raise_int_min("kern.maxfiles", EDEN_MIN_MAXFILES);
	sysctl_raise_int_min("kern.maxfilesperproc", EDEN_MIN_MAXFILESPERPROC);

	plist = read_systemversion_plist();
	if (plist == NULL)
		return;

	/* Only fill values the kernel left empty, as Apple's launchd does. */
	if (sysctl_get_string("kern.osversion", cur, sizeof(cur)) == 0 && cur[0] == '\0' &&
	    plist_string_value(plist, "ProductBuildVersion", value, sizeof(value)) == 0)
		(void)sysctl_set_string("kern.osversion", value);
	if (sysctl_get_string("kern.osproductversion", cur, sizeof(cur)) == 0 && cur[0] == '\0' &&
	    plist_string_value(plist, "ProductVersion", value, sizeof(value)) == 0)
		(void)sysctl_set_string("kern.osproductversion", value);

	free(plist);
}
