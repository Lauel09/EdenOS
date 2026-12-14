/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * C77 differential probe: arm64 export presence (from the macOS SDK .tbd
 * lists generated into C77-symbols.h), LC_ID_DYLIB versions of the five
 * Libsystem districts, and string/memory behaviour against reference
 * implementations. Run on the macOS host for the golden output and in the
 * EdenOS guest for parity.
 */

#include <dlfcn.h>
#include <errno.h>
#include <malloc/malloc.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "C77-symbols.h"

static void
print_version(const char *dist, const char *path)
{
	uint32_t n = _dyld_image_count();
	for (uint32_t i = 0; i < n; i++) {
		const char *name = _dyld_get_image_name(i);
		if (name == NULL)
			continue;
		size_t nl = strlen(name), pl = strlen(path);
		if (nl < pl || strcmp(name + nl - pl, path) != 0)
			continue;
		const struct mach_header *mh = _dyld_get_image_header(i);
		if (mh == NULL || mh->magic != MH_MAGIC_64)
			continue;
		const struct mach_header_64 *h64 = (const void *)mh;
		const uint8_t *p = (const uint8_t *)(h64 + 1);
		for (uint32_t c = 0; c < h64->ncmds; c++) {
			const struct load_command *lc = (const void *)p;
			if (lc->cmd == LC_ID_DYLIB) {
				const struct dylib_command *dc = (const void *)lc;
				uint32_t cv = dc->dylib.current_version;
				uint32_t cp = dc->dylib.compatibility_version;
				printf("VER %s current=%u.%u.%u compat=%u.%u.%u\n",
				    dist, cv >> 16, (cv >> 8) & 0xff, cv & 0xff,
				    cp >> 16, (cp >> 8) & 0xff, cp & 0xff);
				return;
			}
			p += lc->cmdsize;
		}
	}
	printf("VER %s NOTLOADED\n", dist);
}

static void
check_exports(void)
{
	for (const struct c77_dist *d = c77_dists; d->name; d++) {
		void *h = dlopen(d->path, RTLD_LAZY);
		unsigned ok = 0, total = 0;
		if (h == NULL) {
			printf("DLOPEN %s FAIL\n", d->name);
			continue;
		}
		for (const char *const *s = d->syms; *s; s++) {
			const char *cn = (*s)[0] == '_' ? *s + 1 : *s;
			total++;
			if (dlsym(h, cn) != NULL)
				ok++;
			else
				printf("SYM %s %s MISSING\n", d->name, *s);
		}
		printf("EXPORTS %s ok=%u total=%u\n", d->name, ok, total);
	}
}

typedef void (*pat_fn)(void *, const void *, size_t);
typedef void (*bz_fn)(void *, size_t);
typedef void *(*ms_fn)(void *, int, size_t);
typedef void *(*mm_fn)(void *, const void *, size_t);

#define GUARD 0xa5
#define OFF 32
#define BIG 256

static void
check_pattern(const char *name, pat_fn fn, const unsigned char *pat, size_t patlen)
{
	static const size_t lens[] = { 0, 1, 3, 4, 5, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 100 };
	unsigned bad = 0;
	for (size_t i = 0; i < sizeof lens / sizeof lens[0]; i++) {
		size_t len = lens[i];
		unsigned char buf[BIG], ref[BIG];
		memset(buf, GUARD, sizeof buf);
		memset(ref, GUARD, sizeof ref);
		fn(buf + OFF, pat, len);
		for (size_t j = 0; j < len; j++)
			ref[OFF + j] = pat[j % patlen];
		if (memcmp(buf, ref, sizeof buf) != 0) {
			printf("BEH %s len=%zu DIFF\n", name, len);
			bad++;
		}
	}
	printf("BEH %s checked=%u bad=%u\n", name,
	    (unsigned)(sizeof lens / sizeof lens[0]), bad);
}

static void
check_bzero(const char *name, bz_fn fn)
{
	static const size_t lens[] = { 0, 1, 3, 4, 5, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 100 };
	unsigned bad = 0;
	for (size_t i = 0; i < sizeof lens / sizeof lens[0]; i++) {
		size_t len = lens[i];
		unsigned char buf[BIG], ref[BIG];
		memset(buf, GUARD, sizeof buf);
		memset(ref, GUARD, sizeof ref);
		memset(ref + OFF, 0, len);
		fn(buf + OFF, len);
		if (memcmp(buf, ref, sizeof buf) != 0) {
			printf("BEH %s len=%zu DIFF\n", name, len);
			bad++;
		}
	}
	printf("BEH %s checked=%u bad=%u\n", name,
	    (unsigned)(sizeof lens / sizeof lens[0]), bad);
}

static void
check_memset(const char *name, ms_fn fn)
{
	static const size_t lens[] = { 0, 1, 3, 4, 5, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 100 };
	static const int chars[] = { 0, 0x5a, 0xff };
	unsigned bad = 0, n = 0;
	for (size_t i = 0; i < sizeof lens / sizeof lens[0]; i++) {
		for (size_t k = 0; k < sizeof chars / sizeof chars[0]; k++) {
			size_t len = lens[i];
			unsigned char buf[BIG], ref[BIG];
			n++;
			memset(buf, GUARD, sizeof buf);
			memset(ref, GUARD, sizeof ref);
			memset(ref + OFF, chars[k], len);
			fn(buf + OFF, chars[k], len);
			if (memcmp(buf, ref, sizeof buf) != 0) {
				printf("BEH %s len=%zu ch=%d DIFF\n", name, len, chars[k]);
				bad++;
			}
		}
	}
	printf("BEH %s checked=%u bad=%u\n", name, n, bad);
}

static void
check_memmove(const char *name, mm_fn fn)
{
	static const size_t lens[] = { 0, 1, 3, 4, 5, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 100 };
	unsigned bad = 0, n = 0;
	for (size_t i = 0; i < sizeof lens / sizeof lens[0]; i++) {
		size_t len = lens[i];
		for (int dir = 0; dir < 2; dir++) {
			unsigned char buf[BIG], ref[BIG], tmp[BIG];
			size_t src = dir ? OFF : OFF + 16;
			size_t dst = dir ? OFF + 16 : OFF;
			n++;
			for (size_t j = 0; j < sizeof buf; j++)
				buf[j] = (unsigned char)(j * 7 + 3);
			memcpy(ref, buf, sizeof buf);
			memcpy(tmp, ref + src, len);
			memcpy(ref + dst, tmp, len);
			fn(buf + dst, buf + src, len);
			if (memcmp(buf, ref, sizeof buf) != 0) {
				printf("BEH %s len=%zu dir=%d DIFF\n", name, len, dir);
				bad++;
			}
		}
	}
	printf("BEH %s checked=%u bad=%u\n", name, n, bad);
}

static void
check_darwin(void)
{
	void *h = dlopen("/usr/lib/system/libsystem_darwin.dylib", RTLD_LAZY);
	if (h == NULL) {
		printf("BEH darwin DLOPEN_FAIL\n");
		return;
	}
	char *(*desc)(void) = (char *(*)(void))dlsym(h, "os_variant_copy_description");
	if (desc) {
		char *s = desc();
		printf("BEH os_variant_copy_description %s\n", s ? s : "(null)");
		free(s);
	} else {
		printf("BEH os_variant_copy_description NOSYM\n");
	}
	bool (*sto)(const char *, int64_t *) = (bool (*)(const char *, int64_t *))dlsym(h, "os_boot_arg_string_to_int");
	static const char *const vals[] = { "0", "1", "-1", "42", "0x10", "077", "abc", "", "123456789012" };
	for (size_t i = 0; sto && i < sizeof vals / sizeof vals[0]; i++) {
		int64_t v = -999;
		bool r = sto(vals[i], &v);
		printf("BEH os_boot_arg_string_to_int \"%s\" r=%d v=%lld\n", vals[i], (int)r, (long long)v);
	}
}

static void
check_pthread(void)
{
	printf("BEH pthread_main_np %d\n", pthread_main_np());
	pthread_t self = pthread_self();
	printf("BEH pthread_get_stacksize_np_pos %d\n", pthread_get_stacksize_np(self) > 0);
	printf("BEH pthread_get_stackaddr_np_pos %d\n", pthread_get_stackaddr_np(self) != NULL);
}

static void
check_malloc(void)
{
	void *p = malloc(64);
	malloc_zone_t *z = malloc_zone_from_ptr(p);
	printf("BEH malloc_zone_from_ptr_nonnull %d\n", z != NULL);
	if (z)
		printf("BEH malloc_size %d\n", (int)(malloc_size(p) >= 64));
	free(p);
	printf("BEH malloc_size_null %d\n", (int)malloc_size(NULL));
}

static void
check_c(void)
{
	char buf[64];
	int n = snprintf(buf, sizeof buf, "%d/%s/%.2f/%#x", 42, "abc", 3.14159, 255);
	printf("BEH snprintf n=%d s=%s\n", n, buf);
	errno = 0;
	double d = strtod("1.5e3xyz", NULL);
	printf("BEH strtod %.1f\n", d);
	char *e = NULL;
	long v = strtol("0x1f", &e, 0);
	printf("BEH strtol %ld rest=%s\n", v, e ? e : "(null)");
}

int
main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	check_exports();
	print_version("platform", "/usr/lib/system/libsystem_platform.dylib");
	print_version("pthread", "/usr/lib/system/libsystem_pthread.dylib");
	print_version("c", "/usr/lib/system/libsystem_c.dylib");
	print_version("darwin", "/usr/lib/system/libsystem_darwin.dylib");
	print_version("malloc", "/usr/lib/system/libsystem_malloc.dylib");
	void *hp = dlopen("/usr/lib/system/libsystem_platform.dylib", RTLD_LAZY);
	if (hp) {
		pat_fn p4 = (pat_fn)dlsym(RTLD_DEFAULT, "memset_pattern4");
		pat_fn p8 = (pat_fn)dlsym(RTLD_DEFAULT, "memset_pattern8");
		pat_fn p16 = (pat_fn)dlsym(RTLD_DEFAULT, "memset_pattern16");
		pat_fn pp4 = (pat_fn)dlsym(hp, "_platform_memset_pattern4");
		pat_fn pp8 = (pat_fn)dlsym(hp, "_platform_memset_pattern8");
		pat_fn pp16 = (pat_fn)dlsym(hp, "_platform_memset_pattern16");
		bz_fn bz = (bz_fn)dlsym(RTLD_DEFAULT, "bzero");
		bz_fn pbz = (bz_fn)dlsym(hp, "_platform_bzero");
		ms_fn ms = (ms_fn)dlsym(hp, "_platform_memset");
		mm_fn mm = (mm_fn)dlsym(hp, "_platform_memmove");
		mm_fn pmm = (mm_fn)dlsym(RTLD_DEFAULT, "memmove");
		static const unsigned char pat4[] = { 0x01, 0x23, 0x45, 0x67 };
		static const unsigned char pat8[] = { 1, 2, 3, 4, 5, 6, 7, 8 };
		static const unsigned char pat16[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
		if (p4) check_pattern("memset_pattern4", p4, pat4, 4); else printf("BEH memset_pattern4 NOSYM\n");
		if (p8) check_pattern("memset_pattern8", p8, pat8, 8); else printf("BEH memset_pattern8 NOSYM\n");
		if (p16) check_pattern("memset_pattern16", p16, pat16, 16); else printf("BEH memset_pattern16 NOSYM\n");
		if (pp4) check_pattern("_platform_memset_pattern4", pp4, pat4, 4);
		if (pp8) check_pattern("_platform_memset_pattern8", pp8, pat8, 8);
		if (pp16) check_pattern("_platform_memset_pattern16", pp16, pat16, 16);
		if (bz) check_bzero("bzero", bz); else printf("BEH bzero NOSYM\n");
		if (pbz) check_bzero("_platform_bzero", pbz);
		if (ms) check_memset("_platform_memset", ms);
		if (mm) check_memmove("_platform_memmove", mm);
		if (pmm) check_memmove("memmove", pmm);
	}
	check_darwin();
	check_pthread();
	check_malloc();
	check_c();
	printf("C77-DONE\n");
	return 0;
}
