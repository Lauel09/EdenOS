/*
 * C4-feature-probe.c — host/guest parity probe for the libsystem feature-flag
 * SPIs.  Resolves the symbols at runtime so the same binary builds against the
 * Apple host SDK and the ravynOS SDK.  Fixed, hard-coded pairs keep output
 * byte-identical; no argv, no environment dependence.
 */
#include <dlfcn.h>
#include <stdbool.h>
#include <stdio.h>

typedef bool (*feature2_t)(const char *, const char *);
typedef bool (*feature3_t)(const char *, const char *, bool);

struct pair { const char *domain; const char *feature; };

static const struct pair pairs[] = {
	{ "C4NoSuchDomain", "NoSuchFeature" },
	{ "objc4", "C4NoSuchFeature" },
	{ "libmalloc", "C4NoSuchFeature" },
	{ "WebKit", "C4NoSuchFeature" },
	{ "AppKit", "C4NoSuchFeature" },
	{ "CoreFoundation", "C4NoSuchFeature" },
};

int
main(void)
{
	feature2_t enabled = (feature2_t)dlsym(RTLD_DEFAULT, "_os_feature_enabled_impl");
	feature3_t simple = (feature3_t)dlsym(RTLD_DEFAULT, "_os_feature_enabled_simple_impl");

	printf("C4-FEATURE-BEG\n");
	printf("impl=%s simple=%s\n", enabled ? "yes" : "no", simple ? "yes" : "no");
	for (unsigned i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++) {
		bool a = enabled ? enabled(pairs[i].domain, pairs[i].feature) : false;
		bool af = simple ? simple(pairs[i].domain, pairs[i].feature, false) : false;
		bool at = simple ? simple(pairs[i].domain, pairs[i].feature, true) : false;
		printf("%s/%s impl=%d simple_f=%d simple_t=%d\n",
		    pairs[i].domain, pairs[i].feature, (int)a, (int)af, (int)at);
	}
	printf("C4-FEATURE-END\n");
	return 0;
}
