/*
 * C64: libsystem_c export gaps vs host SDK .tbd (arm64-macos), the
 * INFO_NEEDED set left by C29/C55. Host-probed (macOS 26 arm64,
 * fork-isolated dlsym probes, out/C64/explore*.c):
 *   strtoencf16/32/64/64x(out,s,sp) write encoded float bits to out
 *   (16: u16 half, 32: u32, 64/64x: u64 double bits in first 8 bytes);
 *   no-number -> 0 with *sp==s; NULL sp accepted.
 *   open_with_subsystem(path,flags,mode,sub) == open(path,flags,mode),
 *   stat_with_subsystem(path,&st,sub) == stat(path,&st); sub unused.
 *   _subsystem_init(sub) returns 0, reads sub->name (strlen), writes
 *   nothing; NULL is accepted.
 *   ___xlocale_C_collate: refcount 1, free_extra NULL, encoding "C".
 *   _libc_set_introspection_hooks(NULL) returns normally.
 *   __os_debug_log_error_offset is a text label: a wrapper forcing
 *   level LOG_ERR (3) into _os_debug_log_write.
 *   __collate_lookup (Mach-O) signature not established by probing
 *   (host faults under every tried signature); aliased to the
 *   __collate_lookup implementation in locale/FreeBSD/collate.c.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

extern void __collate_lookup(const unsigned char *, int *, int *, int *);
extern void _os_debug_log_error_str(char *);
extern double strtod(const char *, char **);
extern float strtof(const char *, char **);
extern int open(const char *, int, ...);
extern int stat(const char *, struct stat *);

/* Mach-O __collate_lookup (C _collate_lookup). */
void
_collate_lookup(const unsigned char *t, int *len, int *prim, int *sec)
{
	__collate_lookup(t, len, prim, sec);
}

/* Mach-O __os_debug_log_error_offset (C _os_debug_log_error_offset):
 * host bytes are a wrapper forcing level LOG_ERR (3); the in-tree
 * _os_debug_log_error_str is exactly that body. */
void
_os_debug_log_error_offset(char *msg)
{
	_os_debug_log_error_str(msg);
}

static int c64_subsystem_inited;

/* Mach-O __subsystem_init (C _subsystem_init). Host probe: also marks
 * subsystem state initialized (libc_set_introspection_hooks faults
 * before the first call, works after even with a NULL argument). */
long
_subsystem_init(void *subsystem)
{
	c64_subsystem_inited = 1;
	if (subsystem != NULL) {
		const char *name = *(const char *const *)subsystem;
		if (name != NULL)
			(void)strlen(name);
	}
	return 0;
}

/* Mach-O _libc_set_introspection_hooks (C libc_set_introspection_hooks).
 * Host asserts on version/size fields and dereferences hook pointers
 * from a large versioned struct dyld populates; Eden dyld never calls
 * this. Retain the pointer like the host install path. */
static void *c64_introspection_hooks;

void
libc_set_introspection_hooks(void *hooks)
{
	if (!c64_subsystem_inited) {
		/* Host faults (SIGSEGV) installing hooks before any
		 * _subsystem_init call; reproduce the signal. */
		raise(SIGSEGV);
		return;
	}
	if (hooks == NULL)
		return;
	c64_introspection_hooks = hooks;
}

/* Mach-O _open_with_subsystem / _stat_with_subsystem. Host probe:
 * subsystem argument is unused and other flags behave as open(2),
 * but O_CREAT is rejected with EINVAL and creates nothing. */
int
open_with_subsystem(const char *path, int flags, int mode, void *subsystem)
{
	(void)subsystem;
	if (flags & O_CREAT) {
		errno = EINVAL;
		return -1;
	}
	return open(path, flags, mode);
}

int
stat_with_subsystem(const char *path, struct stat *st, void *subsystem)
{
	(void)subsystem;
	return stat(path, st);
}

/* strtoencfXX: void f(void *out, const char *s, char **sp). */
static uint16_t
c64_float_to_half(float f)
{
	uint32_t x, sign, mant;
	int exp;

	memcpy(&x, &f, sizeof x);
	sign = (x >> 16) & 0x8000u;
	mant = x & 0x7fffffu;
	if (((x >> 23) & 0xff) == 0xff)
		return (uint16_t)(sign | 0x7c00u | (mant != 0 ? 0x0200u : 0));
	exp = (int)((x >> 23) & 0xff) - 112;
	if (exp >= 31)
		return (uint16_t)(sign | 0x7c00u);
	if (exp <= 0) {
		uint32_t m, half_mant, rem, halfway;
		int shift;

		if (exp < -10)
			return (uint16_t)sign;
		shift = 14 - exp;
		m = mant | 0x800000u;
		half_mant = m >> shift;
		rem = m & ((1u << shift) - 1u);
		halfway = 1u << (shift - 1);
		if (rem > halfway || (rem == halfway && (half_mant & 1u)))
			half_mant++;
		return (uint16_t)(sign | half_mant);
	}
	{
		uint32_t half_mant = mant >> 13;
		uint32_t rem = mant & 0x1fffu;

		if (rem > 0x1000u || (rem == 0x1000u && (half_mant & 1u)))
			half_mant++;
		return (uint16_t)(sign | ((uint32_t)exp << 10) | half_mant);
	}
}

void
strtoencf16(void *out, const char *s, char **sp)
{
	uint16_t h = c64_float_to_half(strtof(s, sp));
	memcpy(out, &h, sizeof h);
}

void
strtoencf32(void *out, const char *s, char **sp)
{
	float f = strtof(s, sp);
	memcpy(out, &f, sizeof f);
}

void
strtoencf64(void *out, const char *s, char **sp)
{
	double d = strtod(s, sp);
	memcpy(out, &d, sizeof d);
}

/* Host writes only the first 8 bytes (upper half untouched). */
void
strtoencf64x(void *out, const char *s, char **sp)
{
	double d = strtod(s, sp);
	memcpy(out, &d, sizeof d);
}

/* Mach-O ___xlocale_C_collate (C __xlocale_C_collate). Layout mirrors
 * locale/xlocale_private.h struct __xlocale_st_collate (2 weights in
 * this tree; host macOS 26 uses 10-weight info, first fields agree). */
struct c64_collate_info {
	uint8_t directive[2];
	uint8_t flags;
	uint8_t bits;
	int32_t undef_pri[2];
	int32_t subst_count[2];
	int32_t chain_count;
	int32_t large_pri_count;
};
struct c64_xlocale_collate {
	int32_t refcount;
	void *free_extra;
	char encoding[32];
	struct c64_collate_info info;
	void *substitute_table[2];
	void *chain_pri_table;
	void *large_char_pri_table;
	struct {
		int32_t pri[2];
	} char_pri_table[256];
};

struct c64_xlocale_collate __xlocale_C_collate = {
	.refcount = 1,
	.free_extra = NULL,
	.encoding = "C",
};
