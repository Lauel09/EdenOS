/*
 * D7 batch-2 host/guest parity probe.  Same source on host (Apple SDK) and
 * guest (ravynOS SDK); every output line is prefixed "D7:" for serial grep.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mach/mach_init.h>
#include <xpc/xpc.h>

extern int rootless_check_trusted(const char *);
extern int rootless_check_trusted_class(const char *, const char *);
extern int rootless_protected_volume(const char *);
extern int rootless_mkdir_restricted(const char *, unsigned int);
extern int rootless_restricted_environment(void);
extern void sandbox_free_error(char *);
/* Older guest SDK headers omit these two prototypes; both types exist there. */
extern boolean_t mach_task_is_self(task_name_t);
extern const char *xpc_type_get_name(xpc_type_t);
extern int posix_spawnattr_setarchpref_np(void *, size_t, int *, int *, size_t *);
extern void *xpc_pointer_create(void *, unsigned long);
extern void *xpc_pointer_get_value(void *);
extern int posix_spawnattr_init(void *);

int
main(void)
{
	void *attr;
	int cts[4] = { 0x01000007, 0x00000007, 0x0100000c, 0x0000000c };
	int css[4] = { 3, 3, 0, 0 };
	size_t used = 99;
	char *errbuf;
	int v = 1234;
	void *po;

	setbuf(stdout, NULL);

	printf("D7:task_is_self self=%d zero=%d\n",
	    mach_task_is_self(mach_task_self()), mach_task_is_self(0));

	attr = malloc(256);
	posix_spawnattr_init(attr);
	printf("D7:setarchpref_n0 r=%d used=%zu\n",
	    posix_spawnattr_setarchpref_np(attr, 0, NULL, NULL, &used), used);
	used = 99;
	printf("D7:setarchpref_n2 r=%d used=%zu\n",
	    posix_spawnattr_setarchpref_np(attr, 2, cts, css, &used), used);
	used = 99;
	printf("D7:setarchpref_n4 r=%d used=%zu\n",
	    posix_spawnattr_setarchpref_np(attr, 4, cts, css, &used), used);

	printf("D7:rootless_trusted usrbin=%d tmp=%d System=%d usrlocal=%d\n",
	    rootless_check_trusted("/usr/bin"), rootless_check_trusted("/tmp"),
	    rootless_check_trusted("/System"), rootless_check_trusted("/usr/local"));
	printf("D7:rootless_class usrbin=%d tmp=%d System=%d\n",
	    rootless_check_trusted_class("/usr/bin", "system"),
	    rootless_check_trusted_class("/tmp", "x"),
	    rootless_check_trusted_class("/System", "x"));
	printf("D7:rootless_protected_volume=%d restricted_env=%d\n",
	    rootless_protected_volume("/usr/bin"),
	    rootless_restricted_environment());
	printf("D7:rootless_mkdir_existing=%d\n",
	    rootless_mkdir_restricted("/tmp", 0755));

	errbuf = malloc(8);
	strcpy(errbuf, "x");
	sandbox_free_error(errbuf);
	printf("D7:sandbox_free_error ok=1\n");

	po = xpc_pointer_create(&v, 0);
	printf("D7:pointer value_eq=%d type=%s\n",
	    xpc_pointer_get_value(po) == &v,
	    xpc_type_get_name(xpc_get_type(po)));
	printf("D7:PROBE2-DONE\n");
	return 0;
}
