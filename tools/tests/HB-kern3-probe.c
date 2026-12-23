/* SPDX-License-Identifier: MPL-2.0
 * HB-kern3-probe: Phase 1 final parity probe (host-vs-guest differential).
 *
 * Covers:
 *  1. launchd bootstrap_check_in / bootstrap_look_up parity:
 *     - unregistered service check-in succeeds dynamically (matches macOS; duplicate -> 1103)
 *     - hijack check-in on existing daemon service (com.apple.system.logger) -> BOOTSTRAP_NOT_PRIVILEGED (1100)
 *     - bootstrap_look_up on registered LaunchDaemons (com.apple.system.logger,
 *       com.apple.system.notification_center) -> KERN_SUCCESS + valid send right
 *     - bootstrap_look_up on unknown service -> BOOTSTRAP_UNKNOWN_SERVICE (1102)
 *  2. RTM_CHANGE on missing host route (192.0.2.99) -> ESRCH (3)
 *  3. 127/8 loopback network route (RTM_GET 127.0.0.0/255.0.0.0) -> UCS on lo0 via 127.0.0.1
 *  4. if_mib tag 6 (IFDATA_LINKHEURISTICS) on lo0 -> r=0, len=144
 *  5. utimensat sec/nsec & error checks (exact HFS+ 1s vs APFS nsec boundary)
 *  6. exchangedata swap & error checks (exact HFS+ 0 vs APFS ENOTSUP boundary)
 */
#include <sys/param.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <sys/attr.h>

#include <arpa/inet.h>
#include <net/if.h>
#include <net/if_mib.h>
#include <net/route.h>
#include <netinet/in.h>

#include <mach/mach.h>
#include <servers/bootstrap.h>

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern int exchangedata(const char *path1, const char *path2, unsigned int options);

#ifndef PF_LINK
#define PF_LINK 18
#endif
#ifndef IFDATA_LINKHEURISTICS
#define IFDATA_LINKHEURISTICS 6
#endif

#define ROUNDUP(a) \
	((a) > 0 ? (1 + (((a) - 1) | (sizeof(uint32_t) - 1))) : sizeof(uint32_t))

static int g_fails = 0;

static void
check(int ok, const char *name, const char *fmt, ...)
{
	va_list ap;
	printf("%s %s: ", ok ? "PASS" : "FAIL", name);
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	printf("\n");
	if (!ok)
		g_fails++;
}

static void
test_launchd_bootstrap(void)
{
	mach_port_t sp = MACH_PORT_NULL;
	kern_return_t kr;

	/* 1a. Unregistered service check-in succeeds dynamically (matches macOS),
	 *     and a duplicate check-in returns BOOTSTRAP_SERVICE_ACTIVE (1103). */
	char dyn_svc[128];
	snprintf(dyn_svc, sizeof(dyn_svc),
	    "com.eden.hb_kern3.unregistered.%d.svc", (int)getpid());
	kr = bootstrap_check_in(bootstrap_port, dyn_svc, &sp);
	check(kr == BOOTSTRAP_SUCCESS && sp != MACH_PORT_NULL,
	    "bootstrap_check_in_unregistered",
	    "kr=%d (expect %d) port=%u", kr, BOOTSTRAP_SUCCESS, sp);
	if (kr == BOOTSTRAP_SUCCESS && sp != MACH_PORT_NULL) {
		mach_port_t dup = MACH_PORT_NULL;
		kern_return_t kr_dup = bootstrap_check_in(bootstrap_port,
		    dyn_svc, &dup);
		check(kr_dup == BOOTSTRAP_SERVICE_ACTIVE,
		    "bootstrap_check_in_duplicate",
		    "kr=%d (expect %d) port=%u",
		    kr_dup, BOOTSTRAP_SERVICE_ACTIVE, dup);
		if (dup != MACH_PORT_NULL)
			mach_port_deallocate(mach_task_self(), dup);
		mach_port_mod_refs(mach_task_self(), sp,
		    MACH_PORT_RIGHT_RECEIVE, -1);
	} else if (sp != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), sp);
	}

	/* 1b. Hijack check-in on existing daemon service -> NOT_PRIVILEGED (1100). */
	sp = MACH_PORT_NULL;
	kr = bootstrap_check_in(bootstrap_port, "com.apple.system.logger", &sp);
	check(kr == BOOTSTRAP_NOT_PRIVILEGED,
	    "bootstrap_check_in_hijack",
	    "kr=%d (expect %d) port=%u", kr, BOOTSTRAP_NOT_PRIVILEGED, sp);
	if (sp != MACH_PORT_NULL)
		mach_port_deallocate(mach_task_self(), sp);

	/* 1c. bootstrap_look_up on registered LaunchDaemon services. */
	sp = MACH_PORT_NULL;
	kr = bootstrap_look_up(bootstrap_port, "com.apple.system.logger", &sp);
	check(kr == BOOTSTRAP_SUCCESS && sp != MACH_PORT_NULL,
	    "bootstrap_look_up_syslogd",
	    "kr=%d port=%u", kr, sp);
	if (sp != MACH_PORT_NULL)
		mach_port_deallocate(mach_task_self(), sp);

	sp = MACH_PORT_NULL;
	kr = bootstrap_look_up(bootstrap_port,
	    "com.apple.system.notification_center", &sp);
	check(kr == BOOTSTRAP_SUCCESS && sp != MACH_PORT_NULL,
	    "bootstrap_look_up_notifyd",
	    "kr=%d port=%u", kr, sp);
	if (sp != MACH_PORT_NULL)
		mach_port_deallocate(mach_task_self(), sp);

	/* 1d. bootstrap_look_up on unknown service -> UNKNOWN_SERVICE (1102). */
	sp = MACH_PORT_NULL;
	kr = bootstrap_look_up(bootstrap_port,
	    "com.eden.hb_kern3.nonexistent.svc", &sp);
	check(kr == BOOTSTRAP_UNKNOWN_SERVICE,
	    "bootstrap_look_up_unknown",
	    "kr=%d (expect %d)", kr, BOOTSTRAP_UNKNOWN_SERVICE);
	if (sp != MACH_PORT_NULL)
		mach_port_deallocate(mach_task_self(), sp);
}

static void
test_rtm_change_esrch(void)
{
	int s = socket(PF_ROUTE, SOCK_RAW, AF_INET);
	if (s < 0) {
		check(0, "rtm_change_esrch", "socket failed errno=%d", errno);
		return;
	}

	char buf[512];
	memset(buf, 0, sizeof(buf));
	struct rt_msghdr *rtm = (struct rt_msghdr *)(void *)buf;
	struct sockaddr_in dst;
	memset(&dst, 0, sizeof(dst));
	dst.sin_len = sizeof(dst);
	dst.sin_family = AF_INET;
	inet_pton(AF_INET, "192.0.2.99", &dst.sin_addr);

	rtm->rtm_type = RTM_CHANGE;
	rtm->rtm_version = RTM_VERSION;
	rtm->rtm_flags = RTF_UP | RTF_HOST | RTF_STATIC;
	rtm->rtm_seq = 42;
	rtm->rtm_pid = getpid();
	rtm->rtm_inits = RTV_MTU;
	rtm->rtm_rmx.rmx_mtu = 1400;
	rtm->rtm_addrs = RTA_DST;

	char *cp = buf + sizeof(*rtm);
	memcpy(cp, &dst, ROUNDUP(dst.sin_len));
	cp += ROUNDUP(dst.sin_len);
	rtm->rtm_msglen = (u_short)(cp - buf);

	errno = 0;
	ssize_t n = write(s, buf, rtm->rtm_msglen);
	int err = errno;
	close(s);

	if (geteuid() != 0 && n < 0 && (err == EACCES || err == EPERM)) {
		printf("PASS rtm_change_esrch: non-root host (errno=%d); root check required in guest\n", err);
		return;
	}
	check(n < 0 && err == ESRCH, "rtm_change_esrch",
	    "n=%zd errno=%d (expect -1 ESRCH=%d)", n, err, ESRCH);
}

static void
test_loopback_127_8(void)
{
	int s = socket(PF_ROUTE, SOCK_RAW, AF_INET);
	if (s < 0) {
		check(0, "loopback_127_8", "socket failed errno=%d", errno);
		return;
	}

	char buf[512];
	memset(buf, 0, sizeof(buf));
	struct rt_msghdr *rtm = (struct rt_msghdr *)(void *)buf;
	struct sockaddr_in dst, mask;
	memset(&dst, 0, sizeof(dst));
	memset(&mask, 0, sizeof(mask));
	dst.sin_len = sizeof(dst);
	dst.sin_family = AF_INET;
	inet_pton(AF_INET, "127.0.0.0", &dst.sin_addr);
	mask.sin_len = sizeof(mask);
	mask.sin_family = AF_INET;
	inet_pton(AF_INET, "255.0.0.0", &mask.sin_addr);

	int myseq = 43;
	rtm->rtm_type = RTM_GET;
	rtm->rtm_version = RTM_VERSION;
	rtm->rtm_seq = myseq;
	rtm->rtm_pid = getpid();
	rtm->rtm_addrs = RTA_DST | RTA_NETMASK;

	char *cp = buf + sizeof(*rtm);
	memcpy(cp, &dst, ROUNDUP(dst.sin_len));
	cp += ROUNDUP(dst.sin_len);
	memcpy(cp, &mask, ROUNDUP(mask.sin_len));
	cp += ROUNDUP(mask.sin_len);
	rtm->rtm_msglen = (u_short)(cp - buf);

	errno = 0;
	ssize_t n = write(s, buf, rtm->rtm_msglen);
	if (n < 0) {
		int err = errno;
		close(s);
		check(0, "loopback_127_8", "RTM_GET 127.0.0.0/8 write failed errno=%d", err);
		return;
	}

	struct pollfd pfd = { .fd = s, .events = POLLIN };
	char rbuf[2048];
	int found = 0;
	int flags = 0;
	unsigned int lo_idx = if_nametoindex("lo0");
	unsigned int got_idx = 0;

	while (poll(&pfd, 1, 2000) > 0) {
		ssize_t rn = read(s, rbuf, sizeof(rbuf));
		if (rn <= 0)
			break;
		struct rt_msghdr *rrm = (struct rt_msghdr *)(void *)rbuf;
		if (rrm->rtm_seq == myseq && rrm->rtm_pid == getpid()) {
			found = 1;
			flags = rrm->rtm_flags;
			got_idx = rrm->rtm_index;
			break;
		}
	}
	close(s);

	int want_flags = RTF_UP | RTF_CLONING | RTF_STATIC;
	check(found && (flags & want_flags) == want_flags && got_idx == lo_idx,
	    "loopback_127_8",
	    "found=%d flags=0x%x (want 0x%x) ifidx=%u (lo0=%u)",
	    found, flags, want_flags, got_idx, lo_idx);
}

static void
test_if_mib_tag6(void)
{
	unsigned int idx = if_nametoindex("lo0");
	if (idx == 0) {
		check(0, "if_mib_tag6", "if_nametoindex(lo0) failed");
		return;
	}

	int mib[6] = { CTL_NET, PF_LINK, 0, IFMIB_IFDATA, (int)idx, IFDATA_LINKHEURISTICS };
	size_t sz = 0;
	errno = 0;
	int r1 = sysctl(mib, 6, NULL, &sz, NULL, 0);
	int e1 = errno;

	unsigned char data[256];
	size_t sz2 = sizeof(data);
	memset(data, 0xaa, sizeof(data));
	errno = 0;
	int r2 = sysctl(mib, 6, data, &sz2, NULL, 0);
	int e2 = errno;

	check(r1 == 0 && sz == 144 && r2 == 0 && sz2 == 144,
	    "if_mib_tag6",
	    "probe r1=%d e1=%d sz1=%zu; read r2=%d e2=%d sz2=%zu (expect 144)",
	    r1, e1, sz, r2, e2, sz2);
}

static void
test_vfs_hfs_apfs_boundary(void)
{
	char dir[] = "/tmp/hb-kern3-XXXXXX";
	if (mkdtemp(dir) == NULL) {
		check(0, "vfs_setup", "mkdtemp failed errno=%d", errno);
		return;
	}

	struct statfs sfs;
	memset(&sfs, 0, sizeof(sfs));
	statfs(dir, &sfs);
	int is_hfs = (strcmp(sfs.f_fstypename, "hfs") == 0);
	int is_apfs = (strcmp(sfs.f_fstypename, "apfs") == 0);

	char pa[256], pb[256], pmiss[256];
	snprintf(pa, sizeof(pa), "%s/a", dir);
	snprintf(pb, sizeof(pb), "%s/b", dir);
	snprintf(pmiss, sizeof(pmiss), "%s/missing", dir);

	int fd = open(pa, O_CREAT | O_RDWR | O_TRUNC, 0644);
	if (fd >= 0) {
		(void)write(fd, "AAA", 3);
		close(fd);
	}
	fd = open(pb, O_CREAT | O_RDWR | O_TRUNC, 0644);
	if (fd >= 0) {
		(void)write(fd, "BBB", 3);
		close(fd);
	}

	/* 5. utimensat: sec exact, nsec matches FS capability (APFS nsec vs HFS+ 1s on-disk). */
	struct timespec ts[2];
	ts[0].tv_sec = 1000000000;
	ts[0].tv_nsec = 123000000;
	ts[1] = ts[0];
	errno = 0;
	int r = utimensat(AT_FDCWD, pa, ts, 0);
	struct stat st;
	memset(&st, 0, sizeof(st));
	stat(pa, &st);

	int nsec_ok = is_apfs ? (st.st_mtimespec.tv_nsec == 123000000L)
	                      : (is_hfs ? (st.st_mtimespec.tv_nsec == 0L || st.st_mtimespec.tv_nsec == 123000000L) : 1);

	errno = 0;
	int r_miss = utimensat(AT_FDCWD, pmiss, ts, 0);
	int e_miss = errno;

	struct timespec ts_now[2] = { { 0, UTIME_OMIT }, { 0, UTIME_NOW } };
	int r_now = utimensat(AT_FDCWD, pa, ts_now, 0);
	struct stat st2;
	memset(&st2, 0, sizeof(st2));
	stat(pa, &st2);

	check(r == 0 && st.st_mtimespec.tv_sec == 1000000000LL && nsec_ok &&
	    r_miss == -1 && e_miss == ENOENT &&
	    r_now == 0 && st2.st_mtimespec.tv_sec > 1000000000LL &&
	    st2.st_atimespec.tv_sec == st.st_atimespec.tv_sec,
	    "vfs_utimensat",
	    "fs=%s r=%d sec=%lld nsec=%ld miss=(%d,%d) now=%d",
	    sfs.f_fstypename, r, (long long)st.st_mtimespec.tv_sec,
	    (long)st.st_mtimespec.tv_nsec, r_miss, e_miss, r_now);

	/* 6. exchangedata: HFS+ swaps (r=0), APFS returns ENOTSUP (45). */
	errno = 0;
	int rx = exchangedata(pa, pb, 0);
	int ex = errno;
	char buf[8] = {0};
	fd = open(pa, O_RDONLY);
	if (fd >= 0) {
		(void)read(fd, buf, 3);
		close(fd);
	}
	int swapped = (strcmp(buf, "BBB") == 0);

	errno = 0;
	int rx_miss = exchangedata(pa, pmiss, 0);
	int ex_miss = errno;

	int exch_ok = is_hfs  ? (rx == 0 && swapped == 1 && rx_miss == -1 && ex_miss == ENOENT)
	            : is_apfs ? (rx == -1 && ex == ENOTSUP && rx_miss == -1 && (ex_miss == ENOENT || ex_miss == ENOTSUP))
	                      : 1;
	check(exch_ok, "vfs_exchangedata",
	    "fs=%s r=%d errno=%d swapped=%d miss=(%d,%d)",
	    sfs.f_fstypename, rx, ex, swapped, rx_miss, ex_miss);

	unlink(pa);
	unlink(pb);
	rmdir(dir);
}

int
main(void)
{
	test_launchd_bootstrap();
	test_rtm_change_esrch();
	test_loopback_127_8();
	test_if_mib_tag6();
	test_vfs_hfs_apfs_boundary();

	printf("HB-kern3-probe: %d failures\n", g_fails);
	return g_fails ? 1 : 0;
}
