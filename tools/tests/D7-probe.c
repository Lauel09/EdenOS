/*
 * D7 export-gap behavioural probe.  Compiled identically for the macOS host
 * and the ravynOS guest; output must match line for line.  Every marker is
 * prefixed with "D7:" so a guest serial log can be grepped without anchors.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <dlfcn.h>

extern void *sbrk(int);
extern int os_variant_is_basesystem(void);
extern int os_boot_mode_query(void);
extern const char * const XPC_COALITION_INFO_KEY_NAME;
extern const char * const XPC_COALITION_INFO_KEY_BUNDLE_IDENTIFIER;
extern void *xpc_string_create_no_copy(const char *);
extern void *xpc_copy_entitlement_for_self(void);
extern const char *xpc_string_get_string_ptr(void *);
extern const void *xpc_get_type(void *);

#define ALTSTACK_SZ (64 * 1024)

int
main(void)
{
	void *p, *q;
	int e;

	setbuf(stdout, NULL);

	errno = 0;
	p = sbrk(0);
	e = errno;
	printf("D7:sbrk0 valid=%d errno=%d\n", p != (void *)-1 && p != NULL, e);

	errno = 0;
	q = sbrk(64);
	e = errno;
	printf("D7:sbrk64 eq0=%d errno=%d\n", q == p, e);

	errno = 0;
	q = sbrk(8 * 1024 * 1024);
	e = errno;
	printf("D7:sbrk8M fail=%d errno=%d\n", q == (void *)-1, e);

	stack_t ss, old;
	void *alt = malloc(ALTSTACK_SZ);
	memset(&ss, 0, sizeof(ss));
	ss.ss_sp = alt;
	ss.ss_size = ALTSTACK_SZ;
	ss.ss_flags = 0;
	memset(&old, 0, sizeof(old));
	errno = 0;
	int r = sigaltstack(&ss, &old);
	printf("D7:sigaltstack-set r=%d errno=%d old_size_zero=%d\n",
	    r, errno, old.ss_size == 0);
	memset(&old, 0, sizeof(old));
	r = sigaltstack(NULL, &old);
	printf("D7:sigaltstack-get r=%d size=%d flags=%d\n",
	    r, old.ss_size == ALTSTACK_SZ, old.ss_flags == 0);
	ss.ss_flags = SS_DISABLE;
	errno = 0;
	r = sigaltstack(&ss, NULL);
	printf("D7:sigaltstack-disable r=%d errno=%d\n", r, errno);

	printf("D7:os_variant_is_basesystem=%d\n", os_variant_is_basesystem());
	printf("D7:os_boot_mode_query=%d\n", os_boot_mode_query());

	printf("D7:coalition_key_name=%s\n", XPC_COALITION_INFO_KEY_NAME);
	printf("D7:coalition_key_bundle=%s\n",
	    XPC_COALITION_INFO_KEY_BUNDLE_IDENTIFIER);

	void *o = xpc_string_create_no_copy("d7string");
	/* XPC_TYPE_STRING is a private data symbol; resolve it at runtime so
	 * the same source links on the host SDK and in the guest sysroot. */
	const void **xstr = (const void **)dlsym(RTLD_DEFAULT, "XPC_TYPE_STRING");
	printf("D7:xpc_string_no_copy is_string=%d str=%s\n",
	    xstr && xpc_get_type(o) == *xstr,
	    xpc_string_get_string_ptr(o) ? xpc_string_get_string_ptr(o) : "(null)");
	printf("D7:xpc_copy_entitlement_self_null=%d\n",
	    xpc_copy_entitlement_for_self() == NULL);

	printf("D7:PROBE-DONE\n");
	return 0;
}
