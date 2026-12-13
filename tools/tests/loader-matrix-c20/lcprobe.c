// SPDX-License-Identifier: MPL-2.0
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <unistd.h>

extern int classic_value(void);
extern int chained_value(void);
extern int weak_missing(void) __attribute__((weak_import));
extern int dup_value(void) __attribute__((weak_import));

typedef struct {
	uint32_t platform;
	uint32_t version;
} dyld_build_version_t;
extern bool dyld_minos_at_least(const struct mach_header *, dyld_build_version_t)
    __attribute__((weak_import));
extern bool dyld_sdk_at_least(const struct mach_header *, dyld_build_version_t)
    __attribute__((weak_import));
extern bool dyld_program_minos_at_least(dyld_build_version_t)
    __attribute__((weak_import));
extern uint32_t dyld_get_active_platform(void) __attribute__((weak_import));

static char g_dir[4096];

static dyld_build_version_t bv(uint32_t major)
{
	dyld_build_version_t b;
	b.platform = 1;
	b.version = major << 16;
	return b;
}

static void print_header(void)
{
	Dl_info info;
	const struct mach_header_64 *h = NULL;
	uint32_t platform = 0, minos = 0, sdk = 0;
	int chained = 0;
	if (dladdr((const void *)&print_header, &info))
		h = (const struct mach_header_64 *)info.dli_fbase;
	if (h) {
		const struct load_command *lc =
		    (const struct load_command *)(h + 1);
		for (uint32_t i = 0; i < h->ncmds; i++) {
			if (lc->cmd == LC_BUILD_VERSION) {
				const struct build_version_command *b =
				    (const void *)lc;
				platform = b->platform;
				minos = b->minos;
				sdk = b->sdk;
			}
			if (lc->cmd == LC_DYLD_CHAINED_FIXUPS)
				chained = 1;
			lc = (const struct load_command *)((const char *)lc +
			    lc->cmdsize);
		}
	}
	printf("LCP-hdr platform=%u minos=0x%08x sdk=0x%08x chained=%d\n",
	    platform, minos, sdk, chained);
	printf("LCP-libs classic=%d chained=%d weak-missing-null=%d dup-null=%d dup=%d\n",
	    classic_value(), chained_value(), &weak_missing == NULL,
	    &dup_value == NULL, &dup_value == NULL ? -1 : dup_value());
	printf("LCP-spi-null minos=%d sdk=%d prog=%d plat=%d\n",
	    &dyld_minos_at_least == NULL, &dyld_sdk_at_least == NULL,
	    &dyld_program_minos_at_least == NULL,
	    &dyld_get_active_platform == NULL);
	if (&dyld_minos_at_least != NULL) {
		char bits[32];
		for (uint32_t v = 11; v <= 27; v++)
			bits[v - 11] = dyld_minos_at_least(
			    (const struct mach_header *)h, bv(v)) ? '1' : '0';
		bits[17] = 0;
		printf("LCP-spi minos-ge17=%s sdk-ge26=%d sdk-ge27=%d prog-ge27=%d platform=%u\n",
		    bits, dyld_sdk_at_least((const struct mach_header *)h, bv(26)),
		    dyld_sdk_at_least((const struct mach_header *)h, bv(27)),
		    dyld_program_minos_at_least(bv(27)),
		    dyld_get_active_platform());
	} else {
		printf("LCP-spi minos-ge17=missing\n");
	}
	fflush(stdout);
}

static void sysctl_str(const char *name)
{
	char buf[256];
	memset(buf, 0, sizeof(buf));
	size_t len = sizeof(buf);
	errno = 0;
	int rc = sysctlbyname(name, buf, &len, NULL, 0);
	printf("LCP-sysctl %s rc=%d errno=%d val=%s\n", name, rc, errno,
	    rc == 0 ? buf : "");
}

static void sysctl_int64(const char *name)
{
	int64_t v = -1;
	size_t len = sizeof(v);
	errno = 0;
	int rc = sysctlbyname(name, &v, &len, NULL, 0);
	printf("LCP-sysctl %s rc=%d errno=%d val=%lld len=%zu\n", name, rc,
	    errno, (long long)v, len);
}

static void print_sysctls(void)
{
	sysctl_str("kern.ostype");
	sysctl_str("kern.osrelease");
	sysctl_str("kern.osversion");
	sysctl_str("kern.osproductversion");
	sysctl_str("hw.machine");
	sysctl_int64("hw.pagesize");
	{
		int32_t v = -1;
		size_t len = sizeof(v);
		errno = 0;
		int rc = sysctlbyname("hw.optional.arm64", &v, &len, NULL, 0);
		printf("LCP-sysctl hw.optional.arm64 rc=%d errno=%d val=%d len=%zu\n",
		    rc, errno, v, len);
	}
	int mib[2] = { CTL_HW, HW_PAGESIZE };
	int pv = -1;
	size_t plen = sizeof(pv);
	errno = 0;
	int rc = sysctl(mib, 2, &pv, &plen, NULL, 0);
	printf("LCP-sysctl hw.pagesize-mib rc=%d errno=%d val=%d\n", rc, errno, pv);
	printf("LCP-sysctl libsys getpagesize=%d sysconf=%ld\n", getpagesize(),
	    sysconf(_SC_PAGESIZE));
	fflush(stdout);
}

static const char *outcome_of(int status, char *buf, size_t n)
{
	if (WIFEXITED(status))
		snprintf(buf, n, "exited=%d", WEXITSTATUS(status));
	else if (WIFSIGNALED(status))
		snprintf(buf, n, "signaled=%d", WTERMSIG(status));
	else
		snprintf(buf, n, "status=0x%x", status);
	return buf;
}

static void child_path(char *out, size_t n, const char *rel)
{
	if (rel[0] == '/')
		snprintf(out, n, "%s", rel);
	else
		snprintf(out, n, "%s/%s", g_dir, rel);
}

static int find_sig(const char *p, off_t *sigoff, size_t *siglen)
{
	int fd = open(p, O_RDONLY);
	if (fd < 0)
		return -1;
	char buf[4096];
	ssize_t r = read(fd, buf, sizeof(buf));
	close(fd);
	if (r < 32)
		return -1;
	unsigned int *u = (unsigned int *)buf;
	unsigned int n = u[4];
	char *c = buf + 32;
	for (unsigned int i = 0; i < n; i++) {
		unsigned int cmd = *(unsigned int *)c;
		unsigned int sz = *(unsigned int *)(c + 4);
		if (cmd == LC_CODE_SIGNATURE) {
			*sigoff = *(unsigned int *)(c + 8);
			*siglen = *(unsigned int *)(c + 12);
			return 0;
		}
		if (sz == 0)
			break;
		c += sz;
	}
	return -2;
}

static void try_addsigs(const char *p)
{
	off_t mo = 0;
	size_t ml = 0;
	int r = find_sig(p, &mo, &ml);
	if (r != 0) {
		printf("LCP-addsig r=%d\n", r);
		fflush(stdout);
		return;
	}
	int fd = open(p, O_RDONLY);
	fsignatures_t s;
	memset(&s, 0, sizeof(s));
	s.fs_file_start = 0;
	s.fs_blob_start = (void *)(long)mo;
	s.fs_blob_size = ml;
	errno = 0;
	int fr = fcntl(fd, F_ADDFILESIGS, &s);
	printf("LCP-addsig rc=%d errno=%d\n", fr, errno);
	fflush(stdout);
	close(fd);
}

static void run_mmap_case(const char *name, const char *rel, int prot,
    int flags, size_t sz, long offmode, int addsigs)
{
	char path[4352];
	child_path(path, sizeof(path), rel);
	pid_t pid = fork();
	if (pid == 0) {
		if (addsigs)
			try_addsigs(path);
		int fd = open(path, O_RDONLY);
		if (fd < 0) {
			printf("LCP-mmap-%s: open errno=%d\n", name, errno);
			fflush(stdout);
			_exit(90);
		}
		struct stat st;
		if (fstat(fd, &st) != 0) {
			printf("LCP-mmap-%s: fstat errno=%d\n", name, errno);
			fflush(stdout);
			_exit(91);
		}
		off_t off = offmode;
		size_t len = sz == 0 ? (size_t)st.st_size : sz;
		if (offmode == -2) {
			off_t mo = 0;
			size_t ml = 0;
			off = find_sig(path, &mo, &ml) == 0
			    ? (mo + 16383) & ~(off_t)16383
			    : 16384;
			len = 4096;
		}
		void *m = mmap(NULL, len, prot, flags, fd, off);
		if (m == MAP_FAILED) {
			printf("LCP-mmap-%s: failed errno=%d\n", name, errno);
			fflush(stdout);
			_exit(92);
		}
		printf("LCP-mmap-%s: ok\n", name);
		fflush(stdout);
		_exit(93);
	}
	int status = 0;
	waitpid(pid, &status, 0);
	char ob[64];
	printf("LCP-mmapcall-%s: %s\n", name, outcome_of(status, ob, sizeof(ob)));
	fflush(stdout);
}

static void run_mprotect_case(const char *name, int anon)
{
	pid_t pid = fork();
	if (pid == 0) {
		void *m;
		if (anon) {
			m = mmap(NULL, 16384, PROT_READ,
			    MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		} else {
			char path[4352];
			child_path(path, sizeof(path), "variants/signed");
			int fd = open(path, O_RDONLY);
			if (fd < 0)
				_exit(90);
			m = mmap(NULL, 16384, PROT_READ, MAP_PRIVATE, fd, 0);
		}
		if (m == MAP_FAILED) {
			printf("LCP-mprot-%s: mmap errno=%d\n", name, errno);
			fflush(stdout);
			_exit(92);
		}
		errno = 0;
		int rc = mprotect(m, 16384, PROT_READ | PROT_EXEC);
		printf("LCP-mprot-%s: rc=%d errno=%d\n", name, rc, errno);
		fflush(stdout);
		_exit(rc == 0 ? 94 : 95);
	}
	int status = 0;
	waitpid(pid, &status, 0);
	char ob[64];
	printf("LCP-mprotcall-%s: %s\n", name, outcome_of(status, ob, sizeof(ob)));
	fflush(stdout);
}

static void print_mmaps(void)
{
	run_mmap_case("fresh-signed-rx", "variants/signed", PROT_READ | PROT_EXEC,
	    MAP_PRIVATE, 0, 0, 0);
	run_mmap_case("fresh-signed-rx-shared", "variants/signed",
	    PROT_READ | PROT_EXEC, MAP_SHARED, 0, 0, 0);
	run_mmap_case("fresh-signed-r", "variants/signed", PROT_READ,
	    MAP_PRIVATE, 0, 0, 0);
	run_mmap_case("fresh-signed-xonly", "variants/signed", PROT_EXEC,
	    MAP_PRIVATE, 16384, 0, 0);
	run_mmap_case("fresh-tampered-rx", "variants/tampered",
	    PROT_READ | PROT_EXEC, MAP_PRIVATE, 0, 0, 0);
	run_mmap_case("fresh-brokensig-rx", "variants/brokensig",
	    PROT_READ | PROT_EXEC, MAP_PRIVATE, 0, 0, 0);
	run_mmap_case("fresh-unsigned-rx", "variants/unsigned",
	    PROT_READ | PROT_EXEC, MAP_PRIVATE, 0, 0, 0);
	run_mmap_case("fresh-text-rx", "textfile", PROT_READ | PROT_EXEC,
	    MAP_PRIVATE, 16384, 0, 0);
	run_mmap_case("fresh-devnull-rx", "/dev/null", PROT_READ | PROT_EXEC,
	    MAP_PRIVATE, 16384, 0, 0);
	run_mprotect_case("fresh-signed-rx", 0);
	run_mprotect_case("anon-rx", 1);
	run_mmap_case("addsig-signed-rx", "variants/signed",
	    PROT_READ | PROT_EXEC, MAP_PRIVATE, 0, 0, 1);
	run_mmap_case("addsig-signed-rx-offbeyond", "variants/signed",
	    PROT_READ | PROT_EXEC, MAP_PRIVATE, 16384, -2, 1);
	run_mmap_case("addsig-tampered-rx", "variants/tampered",
	    PROT_READ | PROT_EXEC, MAP_PRIVATE, 0, 0, 1);
	run_mmap_case("addsig-brokensig-rx", "variants/brokensig",
	    PROT_READ | PROT_EXEC, MAP_PRIVATE, 0, 0, 1);
	run_mmap_case("addsig-unsigned-rx", "variants/unsigned",
	    PROT_READ | PROT_EXEC, MAP_PRIVATE, 0, 0, 1);
}

static void run_dlopen_case(const char *name, const char *rel, const char *sym)
{
	char path[4352];
	child_path(path, sizeof(path), rel);
	pid_t pid = fork();
	if (pid == 0) {
		void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
		if (h == NULL) {
			char *err = dlerror();
			const char *base = strrchr(rel, '/');
			base = base ? base + 1 : rel;
			printf("LCP-dlopen-%s: null err-nonnull=%d err-unsigned=%d err-signature=%d err-name=%d\n",
			    name, err != NULL,
			    err != NULL && strstr(err, "unsigned") != NULL,
			    err != NULL && strstr(err, "signature") != NULL,
			    err != NULL && strstr(err, base) != NULL);
			fflush(stdout);
			_exit(96);
		}
		int (*fn)(void) = (int (*)(void))dlsym(h, sym);
		printf("LCP-dlopen-%s: ok sym=%d val=%d\n", name, fn != NULL,
		    fn ? fn() : -1);
		fflush(stdout);
		_exit(dlclose(h) == 0 ? 97 : 98);
	}
	int status = 0;
	waitpid(pid, &status, 0);
	char ob[64];
	printf("LCP-dlopencall-%s: %s\n", name, outcome_of(status, ob, sizeof(ob)));
	fflush(stdout);
}

extern char **environ;

static void run_exec_case(const char *name, const char *rel)
{
	char path[4352];
	child_path(path, sizeof(path), rel);
	pid_t pid = fork();
	if (pid == 0) {
		char *args[] = { path, NULL };
		execve(path, args, environ);
		_exit(127);
	}
	int status = 0;
	waitpid(pid, &status, 0);
	char ob[64];
	printf("LCP-exec-%s: %s\n", name, outcome_of(status, ob, sizeof(ob)));
	fflush(stdout);
}

static void print_execs(void)
{
	run_exec_case("signed", "variants/signed");
	run_exec_case("tampered", "variants/tampered");
	run_exec_case("brokensig", "variants/brokensig");
	run_exec_case("unsigned", "variants/unsigned");
}

static void print_dlopens(void)
{
	run_dlopen_case("signed", "dlvars/signed", "dlvar_value");
	run_dlopen_case("tampered", "dlvars/tampered", "dlvar_value");
	run_dlopen_case("brokensig", "dlvars/brokensig", "dlvar_value");
	run_dlopen_case("unsigned", "dlvars/unsigned", "dlvar_value");
	run_dlopen_case("chained", "libdlchain.dylib", "dlchain_value");
	run_dlopen_case("classic", "libdlclass.dylib", "dlclass_value");
	run_dlopen_case("textfile", "textfile", "dlvar_value");
	run_dlopen_case("missing", "libnope.dylib", "dlvar_value");
}

int main(int argc, char **argv)
{
	uint32_t sz = sizeof(g_dir);
	if (_NSGetExecutablePath(g_dir, &sz) != 0)
		snprintf(g_dir, sizeof(g_dir), "%s", argv[0]);
	char *slash = strrchr(g_dir, '/');
	if (slash)
		*slash = 0;
	setvbuf(stdout, NULL, _IONBF, 0);
	print_header();
	if (argc > 1 && strcmp(argv[1], "full") == 0) {
		print_sysctls();
		print_mmaps();
		print_execs();
		print_dlopens();
	}
	printf("LCP-END\n");
	return 0;
}
