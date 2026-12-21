/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-PERF-2-vm-jetsam-probe.c
 *
 * Dual-arch (arm64 + amd64) VM compressor, encrypted swap, R/O fallback,
 * and desktop Jetsam verification probe for EdenOS P8-PERF-2.
 */

#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <mach/vm_statistics.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

/* Standard XNU memorystatus_control ABI (portable across macOS & EdenOS SDKs) */
#ifndef SYS_memorystatus_control
#define SYS_memorystatus_control 440
#endif

#ifndef MEMORYSTATUS_CMD_GET_PRIORITY_LIST
#define MEMORYSTATUS_CMD_GET_PRIORITY_LIST 1
#endif

#ifndef MEMORYSTATUS_CMD_SET_PRIORITY_PROPERTIES
#define MEMORYSTATUS_CMD_SET_PRIORITY_PROPERTIES 2
#endif

#ifndef JETSAM_PRIORITY_IDLE
#define JETSAM_PRIORITY_IDLE 0
#endif
#ifndef JETSAM_PRIORITY_BACKGROUND
#define JETSAM_PRIORITY_BACKGROUND 3
#endif
#ifndef JETSAM_PRIORITY_FOREGROUND
#define JETSAM_PRIORITY_FOREGROUND 10
#endif
#ifndef JETSAM_PRIORITY_CRITICAL
#define JETSAM_PRIORITY_CRITICAL 19
#endif

typedef struct {
	int32_t priority;
	uint64_t user_data;
} probe_memstat_priority_props_t;

struct probe_xsw_usage {
	uint64_t xsu_total;
	uint64_t xsu_avail;
	uint64_t xsu_used;
	uint32_t xsu_pagesize;
	int      xsu_encrypted;
};

static int g_fails = 0;

static void
check_report(const char *name, bool ok, const char *detail)
{
	if (ok) {
		printf("PASS: %s (%s)\n", name, detail);
	} else {
		printf("FAIL: %s (%s)\n", name, detail);
		g_fails++;
	}
	fflush(stdout);
}

static int
sysctl_int(const char *name, int *out)
{
	size_t len = sizeof(*out);
	return sysctlbyname(name, out, &len, NULL, 0);
}

static int
sysctl_u64(const char *name, uint64_t *out)
{
	size_t len = sizeof(*out);
	return sysctlbyname(name, out, &len, NULL, 0);
}

static int
get_vmstat(vm_statistics64_data_t *st)
{
	mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
	kern_return_t kr = host_statistics64(mach_host_self(), HOST_VM_INFO64,
	    (host_info64_t)st, &count);
	return (kr == KERN_SUCCESS) ? 0 : -1;
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
static int
memstat_control_raw(uint32_t cmd, int32_t pid, uint32_t flags, void *buf, size_t bufsz)
{
	return (int)syscall(SYS_memorystatus_control, cmd, pid, flags, buf, bufsz);
}
#pragma clang diagnostic pop

static int
set_memstat_priority(pid_t pid, int32_t prio)
{
	probe_memstat_priority_props_t props;
	memset(&props, 0, sizeof(props));
	props.priority = prio;
	props.user_data = 0;
	return memstat_control_raw(MEMORYSTATUS_CMD_SET_PRIORITY_PROPERTIES,
	    pid, 0, &props, sizeof(props));
}

static pid_t
find_process_by_name(const char *target)
{
	int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0 };
	size_t size = 0;
	if (sysctl(mib, 4, NULL, &size, NULL, 0) != 0 || size == 0) {
		return -1;
	}
	struct kinfo_proc *procs = (struct kinfo_proc *)malloc(size);
	if (!procs) {
		return -1;
	}
	if (sysctl(mib, 4, procs, &size, NULL, 0) != 0) {
		free(procs);
		return -1;
	}
	size_t n = size / sizeof(struct kinfo_proc);
	pid_t found = -1;
	for (size_t i = 0; i < n; i++) {
		if (strcmp(procs[i].kp_proc.p_comm, target) == 0) {
			found = procs[i].kp_proc.p_pid;
			break;
		}
	}
	free(procs);
	return found;
}

static void
fill_compressible_page(uint8_t *page, size_t page_sz, uint32_t seed)
{
	/*
	 * 75% structured/repeating words (WKdm friendly) +
	 * 25% mixed byte patterns (exercises CMODE_HYB LZ4 fallback).
	 */
	uint32_t *w = (uint32_t *)page;
	size_t words = page_sz / sizeof(uint32_t);
	if ((seed & 3) != 3) {
		uint32_t base = 0x4544454Eu ^ (seed & 0xFFu);
		for (size_t i = 0; i < words; i++) {
			w[i] = base + (uint32_t)(i & 0xFu);
		}
	} else {
		/* Mixed semi-compressible ASCII/structured stream for LZ4 */
		static const char phrase[] =
		    "EdenOS-P8-PERF-2-VM-Compressor-Hybrid-WKdm-LZ4-Page-";
		size_t plen = sizeof(phrase) - 1;
		for (size_t off = 0; off < page_sz; off += 64) {
			size_t chunk = (page_sz - off < 64) ? (page_sz - off) : 64;
			for (size_t j = 0; j < chunk; j++) {
				page[off + j] = (uint8_t)phrase[(j + seed) % plen];
			}
		}
		w[0] = seed;
		w[words - 1] = seed ^ 0xA5A55A5Au;
	}
}

static void
run_fg_helper(int ready_fd, int stop_fd)
{
	size_t hold_sz = 4 * 1024 * 1024;
	uint8_t *buf = (uint8_t *)mmap(NULL, hold_sz, PROT_READ | PROT_WRITE,
	    MAP_PRIVATE | MAP_ANON, -1, 0);
	if (buf != MAP_FAILED) {
		for (size_t off = 0; off < hold_sz; off += 4096) {
			buf[off] = (uint8_t)(off >> 12);
		}
	}
	char ok = 'R';
	(void)write(ready_fd, &ok, 1);
	close(ready_fd);

	/* Stay alive until parent closes stop_fd */
	char tmp = 0;
	while (read(stop_fd, &tmp, 1) > 0) {
		/* wait */
	}
	if (buf != MAP_FAILED) {
		munmap(buf, hold_sz);
	}
	_exit(0);
}

static void
run_bg_helper(int event_fd, int ready_fd)
{
	/* Allocate a small compressible footprint so Jetsam/pressure sees us */
	size_t hold_sz = 32 * 1024 * 1024;
	uint8_t *buf = (uint8_t *)mmap(NULL, hold_sz, PROT_READ | PROT_WRITE,
	    MAP_PRIVATE | MAP_ANON, -1, 0);
	if (buf != MAP_FAILED) {
		for (size_t off = 0; off < hold_sz; off += 4096) {
			fill_compressible_page(buf + off, 4096, (uint32_t)(off >> 12));
		}
	}

	dispatch_queue_t q = dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
	dispatch_source_t src = dispatch_source_create(
	    DISPATCH_SOURCE_TYPE_MEMORYPRESSURE,
	    0,
	    DISPATCH_MEMORYPRESSURE_WARN | DISPATCH_MEMORYPRESSURE_CRITICAL,
	    q);

	if (src) {
		dispatch_source_set_event_handler(src, ^{
			unsigned long flags = dispatch_source_get_data(src);
			char msg[64];
			int n = snprintf(msg, sizeof(msg), "PRESSURE:%lu\n", flags);
			if (n > 0) {
				(void)write(event_fd, msg, (size_t)n);
			}
			_exit(0);
		});
		dispatch_resume(src);
	}

	char ok = 'R';
	(void)write(ready_fd, &ok, 1);
	close(ready_fd);

	/* Wait up to 90s for memory pressure event or parent termination */
	sleep(90);
	_exit(2);
}

int
main(int argc, char **argv)
{
	bool host_mode = false;
	bool ro_check = false;
	size_t stress_mb = 1536;

	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--host") == 0) {
			host_mode = true;
		} else if (strcmp(argv[i], "--ro-check") == 0) {
			ro_check = true;
		} else if (strncmp(argv[i], "--stress-mb=", 12) == 0) {
			stress_mb = (size_t)strtoul(argv[i] + 12, NULL, 10);
		}
	}

	const char *arch =
#if defined(__arm64__)
	    "arm64";
#elif defined(__x86_64__)
	    "x86_64";
#else
	    "unknown";
#endif

	printf("=== HB-P8-PERF-2-vm-jetsam-probe (arch=%s mode=%s) ===\n",
	    arch, host_mode ? "host" : (ro_check ? "ro-check" : "guest"));
	fflush(stdout);

	/* 1. Basic VM & kernel sysctls */
	int comp_mode = -1;
	int maxvnodes = -1;
	int pagesize = 0;
	uint64_t memsize = 0;
	char detail[256];

	int rc_cm = sysctl_int("vm.compressor_mode", &comp_mode);
	int rc_vn = sysctl_int("kern.maxvnodes", &maxvnodes);
	(void)sysctl_int("hw.pagesize", &pagesize);
	(void)sysctl_u64("hw.memsize", &memsize);
	if (pagesize <= 0) {
		pagesize = (int)getpagesize();
	}

	printf("INFO: arch=%s pagesize=%d memsize_MiB=%llu vm.compressor_mode=%d kern.maxvnodes=%d\n",
	    arch, pagesize, (unsigned long long)(memsize / (1024ULL * 1024ULL)),
	    comp_mode, maxvnodes);

	if (ro_check) {
		snprintf(detail, sizeof(detail), "vm.compressor_mode=%d expected=2", comp_mode);
		check_report("vm_compressor_mode_ro_fallback", rc_cm == 0 && comp_mode == 2, detail);
	} else {
		snprintf(detail, sizeof(detail), "vm.compressor_mode=%d expected=4", comp_mode);
		check_report("vm_compressor_mode_with_swap", rc_cm == 0 && comp_mode == 4, detail);
	}

	snprintf(detail, sizeof(detail), "kern.maxvnodes=%d required>=16384", maxvnodes);
	check_report("kern_maxvnodes", rc_vn == 0 && maxvnodes >= 16384, detail);

	/* 2. Idle system RSS check */
	vm_statistics64_data_t vm_idle;
	memset(&vm_idle, 0, sizeof(vm_idle));
	int rc_vm = get_vmstat(&vm_idle);
	uint64_t idle_anon_wired_pages = (uint64_t)vm_idle.internal_page_count +
	    (uint64_t)vm_idle.wire_count + (uint64_t)vm_idle.compressor_page_count;
	double idle_rss_mib = ((double)idle_anon_wired_pages * (double)pagesize) / (1024.0 * 1024.0);
	printf("INFO: idle_rss_MiB=%.2f (internal=%u wire=%u compressor=%u active=%u free=%u)\n",
	    idle_rss_mib, vm_idle.internal_page_count, vm_idle.wire_count,
	    vm_idle.compressor_page_count, vm_idle.active_count, vm_idle.free_count);

	if (host_mode) {
		snprintf(detail, sizeof(detail), "host baseline idle_rss=%.2f MiB (informational)", idle_rss_mib);
		check_report("idle_rss_baseline", rc_vm == 0, detail);
	} else {
		snprintf(detail, sizeof(detail), "idle_rss=%.2f MiB required<256.00 MiB", idle_rss_mib);
		check_report("idle_rss_under_256mib", rc_vm == 0 && idle_rss_mib < 256.0, detail);
	}

	/* 3. Swapfile / swapusage baseline */
	struct probe_xsw_usage xsw;
	memset(&xsw, 0, sizeof(xsw));
	size_t xsw_len = sizeof(xsw);
	int rc_xsw = sysctlbyname("vm.swapusage", &xsw, &xsw_len, NULL, 0);
	printf("INFO: swapusage_before total=%llu MiB used=%llu MiB encrypted=%d (rc=%d)\n",
	    (unsigned long long)(xsw.xsu_total / (1024ULL * 1024ULL)),
	    (unsigned long long)(xsw.xsu_used / (1024ULL * 1024ULL)),
	    xsw.xsu_encrypted, rc_xsw);

	/* 4. Host mode ends cleanly after recording memorystatus priority list baseline */
	if (host_mode) {
		int plist_sz = memstat_control_raw(MEMORYSTATUS_CMD_GET_PRIORITY_LIST,
		    0, 0, NULL, 0);
		snprintf(detail, sizeof(detail), "get_priority_list_rc=%d errno=%d", plist_sz, errno);
		check_report("host_memorystatus_query", plist_sz >= 0 || errno == EPERM, detail);
		printf("HB-P8-PERF-2-PROBE: %s FAILS=%d\n", (g_fails == 0) ? "PASS" : "FAIL", g_fails);
		return (g_fails == 0) ? 0 : 1;
	}

	/* In --ro-check mode, run a lighter 256 MiB compression test to confirm mode 2 works without hang/spam */
	if (ro_check) {
		size_t ro_mb = 256;
		size_t chunk_sz = 32 * 1024 * 1024;
		size_t nchunks = ro_mb / 32;
		uint8_t **chunks = (uint8_t **)calloc(nchunks, sizeof(uint8_t *));
		for (size_t c = 0; c < nchunks; c++) {
			chunks[c] = (uint8_t *)mmap(NULL, chunk_sz, PROT_READ | PROT_WRITE,
			    MAP_PRIVATE | MAP_ANON, -1, 0);
			if (chunks[c] != MAP_FAILED) {
				for (size_t off = 0; off < chunk_sz; off += (size_t)pagesize) {
					fill_compressible_page(chunks[c] + off, (size_t)pagesize,
					    (uint32_t)(c * 8192 + (off / (size_t)pagesize)));
				}
			}
		}
		int post_cm = -1;
		(void)sysctl_int("vm.compressor_mode", &post_cm);
		for (size_t c = 0; c < nchunks; c++) {
			if (chunks[c] && chunks[c] != MAP_FAILED) {
				munmap(chunks[c], chunk_sz);
			}
		}
		free(chunks);
		snprintf(detail, sizeof(detail), "post_stress vm.compressor_mode=%d", post_cm);
		check_report("ro_fallback_no_hang", post_cm == 2, detail);
		printf("HB-P8-PERF-2-PROBE: %s FAILS=%d\n", (g_fails == 0) ? "PASS" : "FAIL", g_fails);
		return (g_fails == 0) ? 0 : 1;
	}

	/* 5. Check live WindowServer / SkyLightServer PID if running */
	pid_t ws_pid = find_process_by_name("WindowServer");
	if (ws_pid < 0) {
		ws_pid = find_process_by_name("SkyLightServer");
	}
	printf("INFO: live_windowserver_pid=%d\n", (int)ws_pid);

	/* 6. Spawn protected foreground helper (JETSAM_PRIORITY_FOREGROUND) */
	int fg_ready[2], fg_stop[2];
	if (pipe(fg_ready) != 0 || pipe(fg_stop) != 0) {
		check_report("spawn_fg_pipes", false, "pipe() failed");
		return 1;
	}
	pid_t fg_pid = fork();
	if (fg_pid == 0) {
		close(fg_ready[0]);
		close(fg_stop[1]);
		run_fg_helper(fg_ready[1], fg_stop[0]);
	}
	close(fg_ready[1]);
	close(fg_stop[0]);
	char rbyte = 0;
	(void)read(fg_ready[0], &rbyte, 1);
	close(fg_ready[0]);

	int rc_fg_prio = set_memstat_priority(fg_pid, JETSAM_PRIORITY_FOREGROUND);
	snprintf(detail, sizeof(detail), "pid=%d prio=%d rc=%d errno=%d",
	    (int)fg_pid, JETSAM_PRIORITY_FOREGROUND, rc_fg_prio, (rc_fg_prio == 0) ? 0 : errno);
	check_report("memorystatus_set_foreground_priority", rc_fg_prio == 0, detail);

	/* Also protect self at FOREGROUND so stress driver completes */
	(void)set_memstat_priority(getpid(), JETSAM_PRIORITY_FOREGROUND);

	/* 7. Spawn idle/background helper listening to DISPATCH_SOURCE_TYPE_MEMORYPRESSURE */
	int bg_ev[2], bg_ready[2];
	if (pipe(bg_ev) != 0 || pipe(bg_ready) != 0) {
		check_report("spawn_bg_pipes", false, "pipe() failed");
		return 1;
	}
	int flags = fcntl(bg_ev[0], F_GETFL, 0);
	fcntl(bg_ev[0], F_SETFL, flags | O_NONBLOCK);

	pid_t bg_pid = fork();
	if (bg_pid == 0) {
		close(bg_ev[0]);
		close(bg_ready[0]);
		run_bg_helper(bg_ev[1], bg_ready[1]);
	}
	close(bg_ev[1]);
	close(bg_ready[1]);
	rbyte = 0;
	(void)read(bg_ready[0], &rbyte, 1);
	close(bg_ready[0]);

	int rc_bg_prio = set_memstat_priority(bg_pid, JETSAM_PRIORITY_IDLE);
	snprintf(detail, sizeof(detail), "pid=%d prio=%d rc=%d errno=%d",
	    (int)bg_pid, JETSAM_PRIORITY_IDLE, rc_bg_prio, (rc_bg_prio == 0) ? 0 : errno);
	check_report("memorystatus_set_idle_priority", rc_bg_prio == 0, detail);

	/* 8. 1.5 GiB anonymous dirty-memory pressure stress */
	vm_statistics64_data_t vm_before;
	memset(&vm_before, 0, sizeof(vm_before));
	(void)get_vmstat(&vm_before);

	size_t chunk_mb = 64;
	size_t chunk_sz = chunk_mb * 1024 * 1024;
	size_t base_chunks = (stress_mb + chunk_mb - 1) / chunk_mb;
	/*
	 * On lean 2 GiB guests (idle RSS < 256 MiB), 1.5 GiB can still fit
	 * inside physical RAM before vm_pageout_scan starts compressing.
	 * Allow extending past 1.5 GiB (up to 3.0 GiB) until > 60,000 pages
	 * have been compressed, exercising both CMODE_HYB and swapfile0.
	 */
	size_t max_chunks = (3072 + chunk_mb - 1) / chunk_mb;
	if (max_chunks < base_chunks) {
		max_chunks = base_chunks;
	}
	uint8_t **chunks = (uint8_t **)calloc(max_chunks, sizeof(uint8_t *));
	size_t nchunks = 0;

	uint64_t peak_comp_pages = 0;
	uint64_t peak_compressions_delta = 0;
	uint64_t peak_swapouts = 0;
	bool bg_pressure_seen = false;
	bool bg_exited = false;
	int bg_status = 0;

	printf("INFO: starting >=%zu MiB anonymous dirty-memory pressure stress (chunk=%zu MiB, cap=%zu MiB)\n",
	    stress_mb, chunk_mb, max_chunks * chunk_mb);
	fflush(stdout);

	for (size_t c = 0; c < max_chunks; c++) {
		if (c >= base_chunks && peak_compressions_delta > 60000) {
			break;
		}
		nchunks = c + 1;
		chunks[c] = (uint8_t *)mmap(NULL, chunk_sz, PROT_READ | PROT_WRITE,
		    MAP_PRIVATE | MAP_ANON, -1, 0);
		if (chunks[c] == MAP_FAILED) {
			printf("INFO: mmap stopped at chunk %zu (%zu MiB), errno=%d\n",
			    c, c * chunk_mb, errno);
			break;
		}
		for (size_t off = 0; off < chunk_sz; off += (size_t)pagesize) {
			fill_compressible_page(chunks[c] + off, (size_t)pagesize,
			    (uint32_t)(c * 16384 + (off / (size_t)pagesize)));
		}

		vm_statistics64_data_t vm_cur;
		if (get_vmstat(&vm_cur) == 0) {
			if (vm_cur.compressor_page_count > peak_comp_pages) {
				peak_comp_pages = vm_cur.compressor_page_count;
			}
			uint64_t cdelta = (vm_cur.compressions >= vm_before.compressions) ?
			    (vm_cur.compressions - vm_before.compressions) : 0;
			if (cdelta > peak_compressions_delta) {
				peak_compressions_delta = cdelta;
			}
			if (vm_cur.swapouts > peak_swapouts) {
				peak_swapouts = vm_cur.swapouts;
			}
		}

		/* Poll background helper pressure event & exit */
		char evbuf[128];
		ssize_t rn = read(bg_ev[0], evbuf, sizeof(evbuf) - 1);
		if (rn > 0) {
			evbuf[rn] = '\0';
			if (strstr(evbuf, "PRESSURE:") != NULL) {
				bg_pressure_seen = true;
			}
		}
		if (!bg_exited) {
			pid_t w = waitpid(bg_pid, &bg_status, WNOHANG);
			if (w == bg_pid) {
				bg_exited = true;
			}
		}
	}

	/* Brief settle window for compressor/swapout & pressure delivery */
	for (int t = 0; t < 6; t++) {
		usleep(250000);
		vm_statistics64_data_t vm_cur;
		if (get_vmstat(&vm_cur) == 0) {
			if (vm_cur.compressor_page_count > peak_comp_pages) {
				peak_comp_pages = vm_cur.compressor_page_count;
			}
			uint64_t cdelta = (vm_cur.compressions >= vm_before.compressions) ?
			    (vm_cur.compressions - vm_before.compressions) : 0;
			if (cdelta > peak_compressions_delta) {
				peak_compressions_delta = cdelta;
			}
			if (vm_cur.swapouts > peak_swapouts) {
				peak_swapouts = vm_cur.swapouts;
			}
		}
		char evbuf[128];
		ssize_t rn = read(bg_ev[0], evbuf, sizeof(evbuf) - 1);
		if (rn > 0) {
			evbuf[rn] = '\0';
			if (strstr(evbuf, "PRESSURE:") != NULL) {
				bg_pressure_seen = true;
			}
		}
		if (!bg_exited) {
			pid_t w = waitpid(bg_pid, &bg_status, WNOHANG);
			if (w == bg_pid) {
				bg_exited = true;
			}
		}
	}

	/* Check swapfile & vm.swapusage at peak */
	struct stat swst;
	bool swapfile0_exists = (stat("/private/var/vm/swapfile0", &swst) == 0);
	memset(&xsw, 0, sizeof(xsw));
	xsw_len = sizeof(xsw);
	(void)sysctlbyname("vm.swapusage", &xsw, &xsw_len, NULL, 0);

	double peak_comp_mib = ((double)peak_comp_pages * (double)pagesize) / (1024.0 * 1024.0);
	double compressed_input_mib = ((double)peak_compressions_delta * (double)pagesize) / (1024.0 * 1024.0);

	printf("INFO: peak_compressions_pages=%llu (%.2f MiB input) peak_compressor_pages=%llu (%.2f MiB resident) swapouts=%llu\n",
	    (unsigned long long)peak_compressions_delta, compressed_input_mib,
	    (unsigned long long)peak_comp_pages, peak_comp_mib,
	    (unsigned long long)peak_swapouts);
	printf("INFO: swapfile0_exists=%d swapusage_peak total=%llu MiB used=%llu MiB encrypted=%d\n",
	    swapfile0_exists ? 1 : 0,
	    (unsigned long long)(xsw.xsu_total / (1024ULL * 1024ULL)),
	    (unsigned long long)(xsw.xsu_used / (1024ULL * 1024ULL)),
	    xsw.xsu_encrypted);

	/* 9. Check protected foreground helper & WindowServer survival BEFORE freeing */
	bool fg_alive = (kill(fg_pid, 0) == 0);
	snprintf(detail, sizeof(detail), "fg_pid=%d alive=%d", (int)fg_pid, fg_alive ? 1 : 0);
	check_report("foreground_process_survived", fg_alive, detail);

	if (ws_pid > 0) {
		bool ws_alive = (kill(ws_pid, 0) == 0);
		snprintf(detail, sizeof(detail), "ws_pid=%d alive=%d", (int)ws_pid, ws_alive ? 1 : 0);
		check_report("windowserver_survived", ws_alive, detail);
	} else {
		check_report("windowserver_survived", true, "headless guest (no WindowServer running)");
	}

	/* 10. Verify compressed pages > 50,000 */
	uint64_t effective_compressed_pages = (peak_compressions_delta > peak_comp_pages) ?
	    peak_compressions_delta : peak_comp_pages;
	snprintf(detail, sizeof(detail),
	    "compressions=%llu compressor_pages=%llu (%.2f MiB resident, %.2f MiB compressed input) required>50000",
	    (unsigned long long)peak_compressions_delta,
	    (unsigned long long)peak_comp_pages,
	    peak_comp_mib, compressed_input_mib);
	check_report("compressed_pages_over_50000", effective_compressed_pages > 50000, detail);

	/* 11. Verify background helper received pressure event or exited cleanly before foreground impacted */
	bool bg_handled = bg_pressure_seen || bg_exited;
	snprintf(detail, sizeof(detail), "pressure_event=%d exited=%d status=0x%x",
	    bg_pressure_seen ? 1 : 0, bg_exited ? 1 : 0, bg_status);
	check_report("background_pressure_or_clean_reclaim", bg_handled, detail);

	/* 12. Free stress buffers and clean up helpers */
	for (size_t c = 0; c < nchunks; c++) {
		if (chunks[c] && chunks[c] != MAP_FAILED) {
			munmap(chunks[c], chunk_sz);
		}
	}
	free(chunks);

	close(fg_stop[1]);
	int fg_st = 0;
	(void)waitpid(fg_pid, &fg_st, 0);

	close(bg_ev[0]);
	if (!bg_exited) {
		kill(bg_pid, SIGTERM);
		(void)waitpid(bg_pid, &bg_status, 0);
	}

	/* Verify vm.compressor_mode stayed 4 on writable root */
	int post_cm = -1;
	(void)sysctl_int("vm.compressor_mode", &post_cm);
	snprintf(detail, sizeof(detail), "post_stress vm.compressor_mode=%d expected=4", post_cm);
	check_report("vm_compressor_mode_stable", post_cm == 4, detail);

	printf("HB-P8-PERF-2-PROBE: %s FAILS=%d\n", (g_fails == 0) ? "PASS" : "FAIL", g_fails);
	fflush(stdout);
	return (g_fails == 0) ? 0 : 1;
}
