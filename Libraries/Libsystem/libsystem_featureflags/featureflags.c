/*
 * libsystem_featureflags — the _os_feature_enabled_* SPI.
 *
 * ABI: SDK .../usr/lib/libSystem.tbd, install name
 *   /usr/lib/system/libsystem_featureflags.dylib (current version 101),
 *   exports __os_feature_enabled_impl and __os_feature_enabled_simple_impl.
 * Behavior: Apple: apple-oss-distributions/Libsystem featureflags/
 *   Libsystem.plist (plist layout) and WebKit's public Apple SPI header
 *   Source/WebKit/Platform/spi/mac/QuarantineSPI.h-style FeatureFlagsSPI.h;
 *   host probes (2026-11-24) show that a feature key present in a domain
 *   plist is enabled unless its "Enabled" value is false, and that an
 *   unknown domain/feature is false for both entry points (the simple
 *   entry point's status argument does not override that).
 *
 * ravynOS ships no domain plists, so every lookup falls through to Apple's
 * "feature absent" default (false).  The plist reader is kept so that a
 * later lane can stage Apple's domain plists without an ABI change.
 */
#define _DARWIN_C_SOURCE
#include <fcntl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define FF_LOCAL "/Library/Preferences/FeatureFlags/Domain/%s.plist"
#define FF_SYSTEM "/System/Library/FeatureFlags/Domain/%s.plist"

static char *
read_plist(const char *domain, int local)
{
	char path[1024];
	int n = snprintf(path, sizeof(path), local ? FF_LOCAL : FF_SYSTEM, domain);
	if (n <= 0 || (size_t)n >= sizeof(path))
		return NULL;
	int fd = open(path, O_RDONLY);
	if (fd < 0)
		return NULL;
	struct stat sb;
	if (fstat(fd, &sb) != 0 || sb.st_size <= 0 || sb.st_size > (1 << 22)) {
		close(fd);
		return NULL;
	}
	char *buf = malloc((size_t)sb.st_size + 1);
	if (buf == NULL) {
		close(fd);
		return NULL;
	}
	ssize_t got = read(fd, buf, (size_t)sb.st_size);
	close(fd);
	if (got <= 0) {
		free(buf);
		return NULL;
	}
	buf[got] = '\0';
	return buf;
}

/* Return the value of feature in one plist, or -1 when the key is absent. */
static int
plist_value(const char *buf, const char *feature)
{
	if (buf == NULL || feature == NULL || *feature == '\0')
		return -1;
	const char *p = buf;
	size_t flen = strlen(feature);
	for (;;) {
		p = strstr(p, "<key>");
		if (p == NULL)
			return -1;
		p += 5;
		if (strncmp(p, feature, flen) != 0 || strncmp(p + flen, "</key>", 6) != 0) {
			p += flen;
			continue;
		}
		const char *v = p + flen + 6;
		/* A bare <true/> / <false/> is a complete (old-style) entry. */
		if (strncmp(v, "<true/>", 7) == 0)
			return 1;
		if (strncmp(v, "<false/>", 8) == 0)
			return 0;
		const char *dict = strstr(v, "<dict>");
		if (dict == NULL)
			return 1;
		const char *end = strstr(dict, "</dict>");
		if (end != NULL && strstr(dict, "<key>Enabled</key>") != NULL) {
			const char *enabled = strstr(dict, "<key>Enabled</key>");
			if (enabled != NULL && enabled < end &&
			    strncmp(enabled + 18, "<false/>", 8) == 0)
				return 0;
		}
		return 1;
	}
}

static bool
feature_enabled(const char *domain, const char *feature)
{
	if (domain == NULL || *domain == '\0' || feature == NULL || *feature == '\0')
		return false;
	/* Host plists in /Library override those in /System. */
	char *local = read_plist(domain, 1);
	int v = plist_value(local, feature);
	free(local);
	if (v >= 0)
		return (bool)v;
	char *system = read_plist(domain, 0);
	v = plist_value(system, feature);
	free(system);
	return v > 0;
}

bool
_os_feature_enabled_impl(const char *domain, const char *feature)
{
	return feature_enabled(domain, feature);
}

bool
_os_feature_enabled_simple_impl(const char *domain, const char *feature, bool status)
{
	(void)status;	/* host probe: an unknown feature is false for either status */
	return feature_enabled(domain, feature);
}
