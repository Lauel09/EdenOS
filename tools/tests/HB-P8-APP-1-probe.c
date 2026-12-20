/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-APP-1-probe.c -- In-guest probe for P8-APP-1:
 *   1. FREEDOM permissive sandbox_init_with_parameters (Chromium-style SBPL)
 *   2. container_system_path_for_identifier (+ group container path)
 *   3. MAP_JIT + pthread_jit_write_protect_np (silent no-op) +
 *      pthread_jit_write_protect_supported_np + sys_icache_invalidate
 *   4. XNU csops FREEDOM semantics (STATUS, ENTITLEMENTS_BLOB, CDHASH,
 *      IDENTITY, MARKINVALID, MARKKILL)
 *   5. Security.framework FREEDOM SecStaticCodeCreateWithPath (.app bundle),
 *      SecStaticCodeCheckValidity, SecCodeCopySelf, SecCodeCheckValidity
 *   6. Default soft RLIMIT_NOFILE >= 4096 + 2048 simultaneous FDs
 *   7. Crashpad-style Mach exception ports (task_set_exception_ports +
 *      MACH_EXCEPTION_CODES + EXC_BAD_ACCESS + thread_get_state + resume)
 */

#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include <errno.h>
#include <fcntl.h>
#include <libkern/OSCacheControl.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach/ndr.h>
#include <mach/thread_status.h>
#include <pthread.h>
#include <sandbox.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

/* csops syscall & constants (from <sys/codesign.h>) */
extern int csops(pid_t pid, unsigned int ops, void *useraddr, size_t usersize);

#define CS_OPS_STATUS            0
#define CS_OPS_MARKINVALID       1
#define CS_OPS_MARKHARD          2
#define CS_OPS_MARKKILL          3
#define CS_OPS_CDHASH            5
#define CS_OPS_ENTITLEMENTS_BLOB 7
#define CS_OPS_IDENTITY          11

#define CS_VALID                 0x00000001u
#define CS_ADHOC                 0x00000002u
#define CS_HARD                  0x00000100u
#define CS_KILL                  0x00000200u

/* libsystem_containermanager SPIs */
extern char *container_system_path_for_identifier(const char *persona,
    const char *identifier, uint64_t *error_out);
extern char *container_system_group_path_for_identifier(const char *persona,
    const char *identifier, uint64_t *error_out);

/* libsystem_pthread JIT SPIs */
extern void pthread_jit_write_protect_np(int enabled);
extern int pthread_jit_write_protect_supported_np(void);

/* sandbox SPIs */
extern int sandbox_init_with_parameters(const char *profile, uint64_t flags,
    const char *const parameters[], char **errorbuf);
extern void sandbox_free_error(char *errorbuf);

#ifndef MAP_JIT
#define MAP_JIT 0x0800
#endif

#ifndef errSecSuccess
#define errSecSuccess 0
#endif
#ifndef kSecCSDefaultFlags
#define kSecCSDefaultFlags 0
#endif

static int g_fails = 0;

#define CHECK(cond, name) do { \
	if (cond) { \
		printf("PASS: %s\n", (name)); \
	} else { \
		printf("FAIL: %s\n", (name)); \
		g_fails++; \
	} \
} while (0)

#define CHECKF(cond, name, fmt, ...) do { \
	if (cond) { \
		printf("PASS: %s (" fmt ")\n", (name), __VA_ARGS__); \
	} else { \
		printf("FAIL: %s (" fmt ")\n", (name), __VA_ARGS__); \
		g_fails++; \
	} \
} while (0)

/* -------------------------------------------------------------------------
 * 1. FREEDOM sandbox_init_with_parameters
 * ------------------------------------------------------------------------- */
static void
test_sandbox_freedom(void)
{
	static const char chromium_sbpl[] =
	    "(version 1)\n"
	    ";; Chromium/Electron renderer-style SBPL profile\n"
	    "(deny default)\n"
	    "(import \"bsd.sb\")\n"
	    "(define (home-subpath rel) (subpath (string-append (param \"HOME_DIR\") rel)))\n"
	    "(let ((tmp (param \"TMP_DIR\")))\n"
	    "  (allow file-read* file-write* (subpath tmp)))\n"
	    "(allow file-read*\n"
	    "  (literal \"/dev/null\")\n"
	    "  (regex #\"^/System/Library/.*\")\n"
	    "  (require-all (subpath \"/usr/lib\") (vnode-type REGULAR-FILE)))\n"
	    "(allow mach-lookup\n"
	    "  (global-name \"com.apple.system.logger\")\n"
	    "  (local-name \"org.chromium.Mojo\"))\n"
	    "(define lp #\\()\n"
	    "(define rp #\\))\n"
	    "(allow process-exec* (subpath (param \"BUNDLE_PATH\")))\n"
	    "(allow sysctl-read (sysctl-name-prefix \"hw.\"))\n";

	const char *params[] = {
		"HOME_DIR", "/tmp",
		"TMP_DIR", "/tmp",
		"BUNDLE_PATH", "/Applications/Test.app",
		NULL
	};
	char *err = (char *)0xdeadbeef;
	int rc = sandbox_init_with_parameters(chromium_sbpl, 0, params, &err);
	CHECKF(rc == 0 && err == NULL, "sandbox.chromium_sbpl_accepted",
	    "rc=%d err=%s", rc, err ? err : "NULL");
	if (err) {
		sandbox_free_error(err);
	}

	/* Verify FREEDOM: file creation/write is never blocked after sandbox_init */
	const char *probe_file = "/tmp/p8_app1_sandbox_write.tmp";
	int fd = open(probe_file, O_CREAT | O_WRONLY | O_TRUNC, 0644);
	ssize_t nw = (fd >= 0) ? write(fd, "ok", 2) : -1;
	if (fd >= 0) {
		close(fd);
		unlink(probe_file);
	}
	CHECKF(fd >= 0 && nw == 2, "sandbox.freedom_allows_file_io",
	    "fd=%d nw=%zd errno=%d", fd, nw, errno);

	/* Unbalanced SBPL should still be rejected cleanly */
	err = NULL;
	rc = sandbox_init_with_parameters("(version 1) (deny default", 0, NULL, &err);
	CHECKF(rc == -1 && err != NULL, "sandbox.rejects_unbalanced_sbpl",
	    "rc=%d err=%s", rc, err ? err : "NULL");
	if (err) {
		sandbox_free_error(err);
	}
}

/* -------------------------------------------------------------------------
 * 2. container_system_path_for_identifier
 * ------------------------------------------------------------------------- */
static void
test_containermanager(void)
{
	uint64_t err = 999;
	char *path = container_system_path_for_identifier(NULL,
	    "com.eden.p8app1.test", &err);
	struct stat st;
	int is_dir = (path != NULL && stat(path, &st) == 0 && S_ISDIR(st.st_mode));
	int has_suffix = (path != NULL &&
	    strstr(path, "Library/Containers/com.eden.p8app1.test/Data") != NULL);
	CHECKF(path != NULL && err == 0 && is_dir && has_suffix,
	    "container.system_path_for_identifier",
	    "err=%llu path=%s is_dir=%d", (unsigned long long)err,
	    path ? path : "NULL", is_dir);

	if (path != NULL && is_dir) {
		char fpath[1024];
		snprintf(fpath, sizeof(fpath), "%s/probe.txt", path);
		int fd = open(fpath, O_CREAT | O_WRONLY | O_TRUNC, 0644);
		int ok = (fd >= 0 && write(fd, "p8", 2) == 2);
		if (fd >= 0) {
			close(fd);
			unlink(fpath);
		}
		CHECK(ok, "container.path_writable");
	}
	free(path);

	err = 999;
	char *gpath = container_system_group_path_for_identifier(NULL,
	    "group.com.eden.p8app1", &err);
	int gis_dir = (gpath != NULL && stat(gpath, &st) == 0 && S_ISDIR(st.st_mode));
	CHECKF(gpath != NULL && err == 0 && gis_dir,
	    "container.group_path_for_identifier",
	    "err=%llu path=%s", (unsigned long long)err,
	    gpath ? gpath : "NULL");
	free(gpath);
}

/* -------------------------------------------------------------------------
 * 3. MAP_JIT + pthread_jit_write_protect_np + sys_icache_invalidate
 * ------------------------------------------------------------------------- */
static void
test_map_jit(void)
{
	int sup = pthread_jit_write_protect_supported_np();
#if defined(__arm64__) || defined(__aarch64__)
	CHECKF(sup == 1, "jit.write_protect_supported_np", "supported=%d", sup);
#else
	CHECKF(sup == 0 || sup == 1, "jit.write_protect_supported_np", "supported=%d", sup);
#endif

	/* Verify pthread_jit_write_protect_np is a silent no-op (0 stderr bytes over 10k calls) */
	int pfd[2];
	ssize_t stderr_bytes = -1;
	if (pipe(pfd) == 0) {
		int saved = dup(STDERR_FILENO);
		fflush(stderr);
		dup2(pfd[1], STDERR_FILENO);
		close(pfd[1]);
		for (int i = 0; i < 10000; i++) {
			pthread_jit_write_protect_np(0);
			pthread_jit_write_protect_np(1);
		}
		fflush(stderr);
		dup2(saved, STDERR_FILENO);
		close(saved);

		char sink[256];
		stderr_bytes = 0;
		for (;;) {
			ssize_t r = read(pfd[0], sink, sizeof(sink));
			if (r <= 0)
				break;
			stderr_bytes += r;
		}
		close(pfd[0]);
	}
	CHECKF(stderr_bytes == 0, "jit.write_protect_np_silent_noop",
	    "stderr_bytes=%zd", stderr_bytes);

	/* Allocate MAP_JIT RWX page, emit native code returning 42, flush icache, execute */
	void *page = mmap(NULL, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
	    MAP_PRIVATE | MAP_ANON | MAP_JIT, -1, 0);
	CHECKF(page != MAP_FAILED, "jit.mmap_map_jit_rwx",
	    "ptr=%p errno=%d", page, (page == MAP_FAILED) ? errno : 0);
	if (page != MAP_FAILED) {
		pthread_jit_write_protect_np(0);
#if defined(__arm64__) || defined(__aarch64__)
		uint32_t *insns = (uint32_t *)page;
		insns[0] = 0x52800540u; /* mov w0, #42 */
		insns[1] = 0xd65f03c0u; /* ret */
#elif defined(__x86_64__)
		static const uint8_t code[] = { 0xb8, 0x2a, 0x00, 0x00, 0x00, 0xc3 };
		memcpy(page, code, sizeof(code));
#else
#error Unsupported architecture
#endif
		pthread_jit_write_protect_np(1);
		sys_icache_invalidate(page, 4096);
		int (*fn)(void) = (int (*)(void))page;
		int val = fn();
		CHECKF(val == 42, "jit.execute_emitted_code", "ret=%d", val);
		munmap(page, 4096);
	}
}

/* -------------------------------------------------------------------------
 * 4. XNU csops FREEDOM semantics
 * ------------------------------------------------------------------------- */
static void
test_csops_freedom(void)
{
	uint32_t flags = 0;
	int rc = csops(getpid(), CS_OPS_STATUS, &flags, sizeof(flags));
	CHECKF(rc == 0 && (flags & CS_VALID) != 0 &&
	    (flags & (CS_KILL | CS_HARD)) == 0,
	    "csops.status_valid_no_kill", "rc=%d flags=0x%08x", rc, flags);

	uint8_t ent_buf[64];
	memset(ent_buf, 0xaa, sizeof(ent_buf));
	rc = csops(getpid(), CS_OPS_ENTITLEMENTS_BLOB, ent_buf, sizeof(ent_buf));
	CHECKF(rc == 0, "csops.entitlements_blob_ok", "rc=%d errno=%d",
	    rc, rc ? errno : 0);

	uint8_t cdhash[20];
	memset(cdhash, 0, sizeof(cdhash));
	rc = csops(getpid(), CS_OPS_CDHASH, cdhash, sizeof(cdhash));
	int any_nz = 0;
	for (size_t i = 0; i < sizeof(cdhash); i++) {
		if (cdhash[i] != 0)
			any_nz = 1;
	}
	CHECKF(rc == 0 && any_nz, "csops.cdhash_ok", "rc=%d nz=%d", rc, any_nz);

	uint8_t idbuf[128];
	memset(idbuf, 0, sizeof(idbuf));
	rc = csops(getpid(), CS_OPS_IDENTITY, idbuf, sizeof(idbuf));
	CHECKF(rc == 0, "csops.identity_ok", "rc=%d errno=%d",
	    rc, rc ? errno : 0);

	/* MARKINVALID and MARKKILL must be FREEDOM no-ops and never kill process */
	int rc_inv = csops(getpid(), CS_OPS_MARKINVALID, NULL, 0);
	int rc_kill = csops(getpid(), CS_OPS_MARKKILL, NULL, 0);
	uint32_t flags2 = 0;
	int rc_st2 = csops(getpid(), CS_OPS_STATUS, &flags2, sizeof(flags2));
	CHECKF(rc_inv == 0 && rc_kill == 0 && rc_st2 == 0 &&
	    (flags2 & CS_VALID) != 0 && (flags2 & CS_KILL) == 0,
	    "csops.markinvalid_markkill_noop",
	    "inv=%d kill=%d flags2=0x%08x", rc_inv, rc_kill, flags2);
}

/* -------------------------------------------------------------------------
 * 5. Security.framework FREEDOM SecStaticCodeCreateWithPath (.app bundle)
 * ------------------------------------------------------------------------- */
static int
copy_file(const char *src, const char *dst)
{
	int in_fd = open(src, O_RDONLY);
	if (in_fd < 0)
		return -1;
	int out_fd = open(dst, O_CREAT | O_WRONLY | O_TRUNC, 0755);
	if (out_fd < 0) {
		close(in_fd);
		return -1;
	}
	char buf[8192];
	ssize_t n;
	while ((n = read(in_fd, buf, sizeof(buf))) > 0) {
		if (write(out_fd, buf, (size_t)n) != n) {
			close(in_fd);
			close(out_fd);
			return -1;
		}
	}
	close(in_fd);
	close(out_fd);
	return (n < 0) ? -1 : 0;
}

static void
test_security_codesign_freedom(const char *self_path)
{
	const char *app = "/tmp/P8App1Test.app";
	const char *contents = "/tmp/P8App1Test.app/Contents";
	const char *macos = "/tmp/P8App1Test.app/Contents/MacOS";
	const char *plist = "/tmp/P8App1Test.app/Contents/Info.plist";
	const char *exec_dst = "/tmp/P8App1Test.app/Contents/MacOS/P8App1Test";

	mkdir(app, 0755);
	mkdir(contents, 0755);
	mkdir(macos, 0755);

	int pfd = open(plist, O_CREAT | O_WRONLY | O_TRUNC, 0644);
	if (pfd >= 0) {
		static const char plist_xml[] =
		    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		    "<plist version=\"1.0\"><dict>\n"
		    "  <key>CFBundleIdentifier</key><string>com.eden.p8app1.testapp</string>\n"
		    "  <key>CFBundleExecutable</key><string>P8App1Test</string>\n"
		    "</dict></plist>\n";
		(void)write(pfd, plist_xml, sizeof(plist_xml) - 1);
		close(pfd);
	}
	(void)copy_file(self_path, exec_dst);

	CFURLRef url = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault,
	    (const UInt8 *)app, (CFIndex)strlen(app), true);
	SecStaticCodeRef sc = NULL;
	OSStatus st = SecStaticCodeCreateWithPath(url, kSecCSDefaultFlags, &sc);
	CHECKF(st == errSecSuccess && sc != NULL,
	    "security.static_code_create_app_bundle", "st=%d sc=%p", (int)st, (void *)sc);

	if (sc != NULL) {
		OSStatus vst = SecStaticCodeCheckValidity(sc, kSecCSDefaultFlags, NULL);
		CHECKF(vst == errSecSuccess, "security.static_code_check_validity_null",
		    "st=%d", (int)vst);

		SecRequirementRef req = NULL;
		OSStatus rst = SecRequirementCreateWithString(
		    CFSTR("anchor apple generic"), kSecCSDefaultFlags, &req);
		OSStatus vrst = (rst == errSecSuccess && req != NULL)
		    ? SecStaticCodeCheckValidity(sc, kSecCSDefaultFlags, req)
		    : rst;
		CHECKF(rst == errSecSuccess && vrst == errSecSuccess,
		    "security.static_code_check_validity_anchor_apple_generic",
		    "rst=%d vrst=%d", (int)rst, (int)vrst);
		if (req)
			CFRelease(req);
		CFRelease(sc);
	}
	if (url)
		CFRelease(url);

	SecCodeRef self_code = NULL;
	OSStatus sst = SecCodeCopySelf(kSecCSDefaultFlags, &self_code);
	OSStatus svst = (sst == errSecSuccess && self_code != NULL)
	    ? SecCodeCheckValidity(self_code, kSecCSDefaultFlags, NULL)
	    : sst;
	CHECKF(sst == errSecSuccess && svst == errSecSuccess,
	    "security.code_copy_self_and_validate",
	    "sst=%d svst=%d", (int)sst, (int)svst);
	if (self_code)
		CFRelease(self_code);

	unlink(exec_dst);
	unlink(plist);
	rmdir(macos);
	rmdir(contents);
	rmdir(app);
}

/* -------------------------------------------------------------------------
 * 6. RLIMIT_NOFILE >= 4096 default soft limit + 2048 simultaneous FDs
 * ------------------------------------------------------------------------- */
static void
test_rlimit_nofile(void)
{
	struct rlimit rl;
	int rc = getrlimit(RLIMIT_NOFILE, &rl);
	int max_ok = (rl.rlim_max == RLIM_INFINITY || rl.rlim_max >= 65536);
	CHECKF(rc == 0 && rl.rlim_cur >= 4096 && max_ok,
	    "rlimit.nofile_default_ge_4096",
	    "rc=%d cur=%llu max=%llu", rc,
	    (unsigned long long)rl.rlim_cur, (unsigned long long)rl.rlim_max);

	/* Open 1024 pipes (2048 simultaneous FDs) without calling setrlimit */
	int fds[1024][2];
	int opened = 0;
	for (int i = 0; i < 1024; i++) {
		if (pipe(fds[i]) != 0)
			break;
		opened++;
	}
	for (int i = 0; i < opened; i++) {
		close(fds[i][0]);
		close(fds[i][1]);
	}
	CHECKF(opened == 1024, "rlimit.open_2048_simultaneous_fds",
	    "pipes=%d (fds=%d)", opened, opened * 2);
}

/* -------------------------------------------------------------------------
 * 7. Crashpad-style Mach exception ports (MACH_EXCEPTION_CODES)
 * ------------------------------------------------------------------------- */
#pragma pack(push, 4)
typedef struct {
	mach_msg_header_t Head;
	mach_msg_body_t msgh_body;
	mach_msg_port_descriptor_t thread;
	mach_msg_port_descriptor_t task;
	NDR_record_t NDR;
	exception_type_t exception;
	mach_msg_type_number_t codeCnt;
	int64_t code[2];
	mach_msg_trailer_t trailer;
} p8_mach_exc_req_t;

typedef struct {
	mach_msg_header_t Head;
	NDR_record_t NDR;
	kern_return_t RetCode;
} p8_mach_exc_reply_t;
#pragma pack(pop)

static void *g_guard_page = NULL;
static volatile int g_worker_resumed = 0;

static void *
faulting_worker(void *arg)
{
	(void)arg;
	/* Trigger controlled EXC_BAD_ACCESS on PROT_NONE guard page */
	*(volatile uint32_t *)g_guard_page = 0x12345678u;
	g_worker_resumed = 1;
	return NULL;
}

static void
test_crashpad_exception_ports(void)
{
	mach_port_t exc_port = MACH_PORT_NULL;
	kern_return_t kr;

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &exc_port);
	CHECKF(kr == KERN_SUCCESS && exc_port != MACH_PORT_NULL,
	    "crashpad.mach_port_allocate", "kr=%d port=0x%x", kr, exc_port);
	if (kr != KERN_SUCCESS)
		return;

	kr = mach_port_insert_right(mach_task_self(), exc_port, exc_port,
	    MACH_MSG_TYPE_MAKE_SEND);
	CHECKF(kr == KERN_SUCCESS, "crashpad.mach_port_insert_send", "kr=%d", kr);

	kr = task_set_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS,
	    exc_port,
	    (exception_behavior_t)(EXCEPTION_DEFAULT | MACH_EXCEPTION_CODES),
	    THREAD_STATE_NONE);
	CHECKF(kr == KERN_SUCCESS, "crashpad.task_set_exception_ports", "kr=%d", kr);

	g_guard_page = mmap(NULL, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
	CHECKF(g_guard_page != MAP_FAILED, "crashpad.mmap_guard_page",
	    "ptr=%p", g_guard_page);
	if (g_guard_page == MAP_FAILED)
		return;

	g_worker_resumed = 0;
	pthread_t th;
	int prc = pthread_create(&th, NULL, faulting_worker, NULL);
	CHECKF(prc == 0, "crashpad.spawn_faulting_thread", "rc=%d", prc);
	if (prc != 0)
		return;

	p8_mach_exc_req_t req;
	memset(&req, 0, sizeof(req));
	kr = mach_msg(&req.Head, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
	    sizeof(req), exc_port, 5000, MACH_PORT_NULL);
	int got_64bit = (kr == KERN_SUCCESS && req.Head.msgh_id == 2405 &&
	    req.exception == EXC_BAD_ACCESS && req.codeCnt >= 2);
	int addr_match = (got_64bit &&
	    (uint64_t)req.code[1] == (uint64_t)(uintptr_t)g_guard_page);
	CHECKF(got_64bit && addr_match, "crashpad.recv_mach_exception_64bit",
	    "kr=%d id=%d exc=%d cnt=%u fault=0x%llx want=0x%llx",
	    kr, req.Head.msgh_id, req.exception, req.codeCnt,
	    (unsigned long long)req.code[1],
	    (unsigned long long)(uintptr_t)g_guard_page);

	if (kr == KERN_SUCCESS) {
		/* Inspect faulting thread state just like Crashpad does */
		kern_return_t gkr;
#if defined(__arm64__) || defined(__aarch64__)
		arm_thread_state64_t ts;
		mach_msg_type_number_t cnt = ARM_THREAD_STATE64_COUNT;
		gkr = thread_get_state(req.thread.name, ARM_THREAD_STATE64,
		    (thread_state_t)&ts, &cnt);
		uint64_t pc = (uint64_t)ts.__pc;
#elif defined(__x86_64__)
		x86_thread_state64_t ts;
		mach_msg_type_number_t cnt = x86_THREAD_STATE64_COUNT;
		gkr = thread_get_state(req.thread.name, x86_THREAD_STATE64,
		    (thread_state_t)&ts, &cnt);
		uint64_t pc = (uint64_t)ts.__rip;
#endif
		CHECKF(gkr == KERN_SUCCESS && pc != 0,
		    "crashpad.thread_get_state",
		    "kr=%d pc=0x%llx", gkr, (unsigned long long)pc);

		/* Unprotect guard page so the resumed store completes cleanly */
		int mrc = mprotect(g_guard_page, 4096, PROT_READ | PROT_WRITE);
		CHECKF(mrc == 0, "crashpad.mprotect_unblock", "rc=%d", mrc);

		/* Reply with KERN_SUCCESS to resume the faulting thread */
		p8_mach_exc_reply_t rep;
		memset(&rep, 0, sizeof(rep));
		rep.Head.msgh_bits =
		    MACH_MSGH_BITS(MACH_MSGH_BITS_REMOTE(req.Head.msgh_bits), 0);
		rep.Head.msgh_size = sizeof(rep);
		rep.Head.msgh_remote_port = req.Head.msgh_remote_port;
		rep.Head.msgh_local_port = MACH_PORT_NULL;
		rep.Head.msgh_id = req.Head.msgh_id + 100;
		rep.NDR = NDR_record;
		rep.RetCode = KERN_SUCCESS;
		kern_return_t rkr = mach_msg(&rep.Head, MACH_SEND_MSG,
		    sizeof(rep), 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE,
		    MACH_PORT_NULL);
		CHECKF(rkr == KERN_SUCCESS, "crashpad.reply_resume", "kr=%d", rkr);

		mach_port_deallocate(mach_task_self(), req.thread.name);
		mach_port_deallocate(mach_task_self(), req.task.name);
	}

	pthread_join(th, NULL);
	uint32_t written = *(volatile uint32_t *)g_guard_page;
	CHECKF(g_worker_resumed == 1 && written == 0x12345678u,
	    "crashpad.worker_resumed_cleanly",
	    "resumed=%d val=0x%08x", g_worker_resumed, written);

	/* Clear task exception port and clean up */
	(void)task_set_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS,
	    MACH_PORT_NULL, EXCEPTION_DEFAULT, THREAD_STATE_NONE);
	mach_port_mod_refs(mach_task_self(), exc_port, MACH_PORT_RIGHT_RECEIVE, -1);
	mach_port_deallocate(mach_task_self(), exc_port);
	munmap(g_guard_page, 4096);
	g_guard_page = NULL;
}

int
main(int argc, char **argv)
{
	(void)argc;
	setvbuf(stdout, NULL, _IOLBF, 0);
	printf("=== HB-P8-APP-1-probe start (pid=%d) ===\n", getpid());

	test_sandbox_freedom();
	test_containermanager();
	test_map_jit();
	test_csops_freedom();
	test_security_codesign_freedom(argv[0]);
	test_rlimit_nofile();
	test_crashpad_exception_ports();

	printf("=== HB-P8-APP-1-probe done FAILS=%d ===\n", g_fails);
	return g_fails == 0 ? 0 : 1;
}
