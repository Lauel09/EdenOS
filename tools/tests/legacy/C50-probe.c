/*
 * C50: differential probe for the libsystem_pthread/libsystem_info export
 * gaps named by the C29 audit.  Same source builds against the host SDK and
 * against the Eden sysroot; output is compared line by line.
 *
 * Deterministic and < 2 s: no sleeps beyond a 2 ms cond timedwait, and every
 * value printed is independent of addresses, port names or timing.
 *
 * Golden host output: tools/tests/C50-probe.host.txt (macOS arm64).
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <dlfcn.h>
#include <errno.h>
#include <mach/mach.h>
#include <netdb.h>
#include <ifaddrs.h>
#include <pthread.h>
#include <pwd.h>
#include <grp.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef unsigned long pp_t;

static int
present(const char *name)
{
	return dlsym(RTLD_DEFAULT, name) != NULL;
}

#define CHECK(name) printf("  %s=%d\n", name, present(name))

static void
hexdump64_masked(const char *tag, const void *p, unsigned mask_word,
    unsigned long mask_expect)
{
	const uint64_t *q = p;

	printf("%s", tag);
	for (unsigned i = 0; i < 8; i++) {
		if (i == mask_word) {
			printf(" %s", (unsigned long)q[i] == mask_expect ?
			    "PORT" : "OTHER");
		} else {
			printf(" %016llx", (unsigned long long)q[i]);
		}
	}
	printf("\n");
}

int
main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	printf("[exports]\n");
	/* dlsym takes the C name; the .tbd lists the Mach-O name, one
	 * underscore longer (e.g. _pthread_attr_setworkinterval_np <- C
	 * pthread_attr_setworkinterval_np). */
	CHECK("pthread_attr_setworkinterval_np");
	CHECK("pthread_create_with_workgroup_np");
	CHECK("pthread_install_workgroup_functions_np");
	CHECK("pthread_cond_timedwait_relative_np");
	CHECK("pthread_jit_write_protect_np");
	CHECK("_pthread_qos_class_and_override_encode");
	CHECK("_pthread_qos_class_and_override_decode");
	CHECK("_pthread_sched_pri_encode");
	CHECK("_pthread_sched_pri_decode");
	CHECK("_pthread_workqueue_add_cooperativethreads");
	CHECK("_pthread_workqueue_allow_send_signals");
	CHECK("_pthread_yield_to_enqueuer_4dispatch");
	CHECK("__pthread_late_init");
	CHECK("_pthread_mutex_enable_legacy_mode");
	CHECK("_ds_running");
	CHECK("si_module_allows_caching");
	CHECK("si_set_path_check");

	printf("[qos_encode]\n");
	{
		pp_t (*fn)(unsigned, int, unsigned long, unsigned) =
		    (pp_t (*)(unsigned, int, unsigned long, unsigned))
		    dlsym(RTLD_DEFAULT, "_pthread_qos_class_and_override_encode");
		unsigned qcs[] = { 0x21, 0x15, 0x05, 0x00 };
		int rps[] = { 0, -1, -5, 5, 255 };
		if (fn == NULL) {
			printf("  absent\n");
		} else {
			for (unsigned i = 0; i < sizeof(qcs) / sizeof(qcs[0]); i++)
				for (unsigned j = 0; j < sizeof(rps) / sizeof(rps[0]); j++)
					printf("  enc(%#x,%d)=%#llx ovr=%#llx\n", qcs[i],
					    rps[j], (unsigned long long)fn(qcs[i], rps[j], 0, 0),
					    (unsigned long long)fn(qcs[i], rps[j], 0, 0x21));
		}
	}

	printf("[qos_decode]\n");
	{
		unsigned (*dec)(pp_t, int *, unsigned long *, unsigned *) =
		    (unsigned (*)(pp_t, int *, unsigned long *, unsigned *))
		    dlsym(RTLD_DEFAULT, "_pthread_qos_class_and_override_decode");
		pp_t (*enc)(unsigned, int, unsigned long, unsigned) =
		    (pp_t (*)(unsigned, int, unsigned long, unsigned))
		    dlsym(RTLD_DEFAULT, "_pthread_qos_class_and_override_encode");
		if (dec == NULL || enc == NULL) {
			printf("  absent\n");
		} else {
			pp_t vals[] = { 0, enc(0x21, -5, 0, 0x15), enc(0x15, 0, 0x80000000, 0x11), 0x80001500, 0x1500 };
			for (unsigned i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
				int rp = 1234; unsigned long fl = 1234; unsigned ovr = 1234;
				unsigned qc = dec(vals[i], &rp, &fl, &ovr);
				printf("  dec(%#llx)=%#x rp=%d fl=%#lx ovr=%#x\n",
				    (unsigned long long)vals[i], qc, rp, fl, ovr);
				printf("  dec_null=%#x\n", dec(vals[i], NULL, NULL, NULL));
			}
		}
	}

	printf("[sched_pri]\n");
	{
		pp_t (*enc)(int, unsigned long) = (pp_t (*)(int, unsigned long))
		    dlsym(RTLD_DEFAULT, "_pthread_sched_pri_encode");
		int (*dec)(pp_t, unsigned long *) = (int (*)(pp_t, unsigned long *))
		    dlsym(RTLD_DEFAULT, "_pthread_sched_pri_decode");
		if (enc == NULL || dec == NULL) {
			printf("  absent\n");
		} else {
			int pris[] = { 0, 1, 31, 47, 63, 64, 255, 256, 65535 };
			for (unsigned i = 0; i < sizeof(pris) / sizeof(pris[0]); i++) {
				pp_t e = enc(pris[i], 0);
				unsigned long fl = 1234;
				printf("  enc(%d)=%#llx dec=%d fl=%#lx\n", pris[i],
				    (unsigned long long)e, dec(e, &fl), fl);
			}
			unsigned long fl = 1234;
			printf("  dec(0x80001500)=%d fl=%#lx\n", dec(0x80001500, &fl), fl);
			printf("  dec(0)=%d\n", dec(0, NULL));
		}
	}

	printf("[attr_setworkinterval]\n");
	{
		int (*fn)(pthread_attr_t *, unsigned) =
		    (int (*)(pthread_attr_t *, unsigned))
		    dlsym(RTLD_DEFAULT, "pthread_attr_setworkinterval_np");
		if (fn == NULL) {
			printf("  absent\n");
		} else {
			pthread_attr_t attr;
			memset(&attr, 0xAA, sizeof(attr));
			printf("  init=%d size=%zu\n", pthread_attr_init(&attr), sizeof(attr));
			unsigned port = mach_thread_self();
			printf("  set(port)=%d\n", fn(&attr, port));
			hexdump64_masked("  after", &attr, 6, port);
			printf("  set(null)=%d\n", fn(&attr, 0));
			pthread_attr_t bad;
			memset(&bad, 0, sizeof(bad));
			printf("  set(badattr)=%d\n", fn(&bad, port));
			printf("  destroy=%d\n", pthread_attr_destroy(&attr));
		}
	}

	printf("[late_init]\n");
	{
		void (*fn)(const char **, const char **, const void *) =
		    (void (*)(const char **, const char **, const void *))
		    dlsym(RTLD_DEFAULT, "__pthread_late_init");
		if (fn == NULL) {
			printf("  absent\n");
		} else {
			fn(NULL, NULL, NULL);
			printf("  called\n");
		}
	}

	printf("[mutex_enable_legacy_mode]\n");
	{
		void (*fn)(void) = (void (*)(void))
		    dlsym(RTLD_DEFAULT, "_pthread_mutex_enable_legacy_mode");
		if (fn == NULL) {
			printf("  absent\n");
		} else {
			pthread_mutex_t m1, m2;
			memset(&m1, 0, sizeof(m1));
			pthread_mutex_init(&m1, NULL);
			uint32_t s1 = ((const uint32_t *)&m1)[0];
			fn();
			memset(&m2, 0, sizeof(m2));
			pthread_mutex_init(&m2, NULL);
			uint32_t s2 = ((const uint32_t *)&m2)[0];
			printf("  m1sig=%08x m2sig=%08x\n", s1, s2);
			printf("  m1 lock=%d unlock=%d\n", pthread_mutex_lock(&m1),
			    pthread_mutex_unlock(&m1));
			printf("  m2 lock=%d unlock=%d\n", pthread_mutex_lock(&m2),
			    pthread_mutex_unlock(&m2));
		}
	}

	printf("[workqueue]\n");
	{
		int (*add)(int, pp_t) = (int (*)(int, pp_t))
		    dlsym(RTLD_DEFAULT, "_pthread_workqueue_add_cooperativethreads");
		int (*allow)(int) = (int (*)(int))
		    dlsym(RTLD_DEFAULT, "_pthread_workqueue_allow_send_signals");
		int (*yield)(unsigned long, void *, unsigned) =
		    (int (*)(unsigned long, void *, unsigned))
		    dlsym(RTLD_DEFAULT, "_pthread_yield_to_enqueuer_4dispatch");
		printf("  add(1,0)=%d\n", add != NULL ? add(1, 0) : -1);
		printf("  allow(0)=%d\n", allow != NULL ? allow(0) : -1);
		printf("  yield(0,NULL,1)=%d\n", yield != NULL ? yield(0, NULL, 1) : -1);
	}

	printf("[workgroup]\n");
	{
		/*
		 * Host _pthread_create_with_workgroup_np crashes (SIGSEGV) when no
		 * workgroup vtable is installed, so calling it in the parent would
		 * kill the probe.  Presence is the comparable fact; the guest's
		 * EINVAL return is covered by the unit path, not this golden.
		 */
		printf("  present create=%d install=%d\n",
		    present("pthread_create_with_workgroup_np"),
		    present("pthread_install_workgroup_functions_np"));
	}

	printf("[nocancel]\n");
	{
		int (*pub_join)(pthread_t, void **) = (int (*)(pthread_t, void **))
		    dlsym(RTLD_DEFAULT, "pthread_join");
		int (*nc_join)(pthread_t, void **) = (int (*)(pthread_t, void **))
		    dlsym(RTLD_DEFAULT, "pthread_join$NOCANCEL");
		printf("  join present pub=%d nc=%d\n", pub_join != NULL, nc_join != NULL);
		printf("  join(bad)=%d nc=%d\n", pub_join((pthread_t)1, NULL),
		    nc_join((pthread_t)1, NULL));
	}

	printf("[jit_write_protect]\n");
	{
		int (*prot)(int) = (int (*)(int))
		    dlsym(RTLD_DEFAULT, "pthread_jit_write_protect_np");
		int (*sup)(void) = (int (*)(void))
		    dlsym(RTLD_DEFAULT, "pthread_jit_write_protect_supported_np");
		if (prot == NULL) {
			printf("  absent\n");
		} else {
			printf("  supported=%d\n", sup != NULL ? sup() : -1);
			prot(1);
			prot(0);
			printf("  toggle ok\n");
		}
	}

	printf("[info]\n");
	{
		int (*ds)(void) = (int (*)(void))dlsym(RTLD_DEFAULT, "_ds_running");
		int (*cache)(void *) = (int (*)(void *))
		    dlsym(RTLD_DEFAULT, "si_module_allows_caching");
		void (*path)(void (*)(const char *, const char *)) =
		    (void (*)(void (*)(const char *, const char *)))
		    dlsym(RTLD_DEFAULT, "si_set_path_check");
		printf("  ds_running_present=%d\n", ds != NULL);
		printf("  allows(NULL)=%d\n", cache != NULL ? cache(NULL) : -1);
		if (path != NULL) {
			path(NULL);
			printf("  set(NULL) ok\n");
		}
	}

	printf("[lookup]\n");
	{
		struct passwd *pw = getpwnam("root");
		struct group *gr = getgrnam("wheel");
		struct ifaddrs *ifa = NULL;
		struct addrinfo hints, *res = NULL;
		memset(&hints, 0, sizeof(hints));
		hints.ai_family = AF_UNSPEC;
		printf("  getpwnam(root)=%d uid0=%d\n", pw != NULL,
		    pw != NULL ? pw->pw_uid == 0 : -1);
		printf("  getgrnam(wheel)=%d\n", gr != NULL);
		printf("  getifaddrs=%d\n", getifaddrs(&ifa));
		printf("  loopback=%d\n", ifa != NULL ?
		    (ifa->ifa_name != NULL && strcmp(ifa->ifa_name, "lo0") == 0) : -1);
		if (ifa != NULL) freeifaddrs(ifa);
		printf("  getaddrinfo(localhost)=%d\n",
		    getaddrinfo("localhost", NULL, &hints, &res));
		if (res != NULL) freeaddrinfo(res);
	}

	printf("[end]\n");
	return 0;
}
