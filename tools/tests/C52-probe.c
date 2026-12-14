/* SPDX-License-Identifier: MPL-2.0 */
/* C52 differential probe: libsystem_kernel named wrappers (CANON Phase 1).
 * Same source on host Mac (golden C52-probe.host.txt) and Eden guest.
 * Deterministic: prints errno numbers, lengths, booleans only. */
#define _GNU_SOURCE 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <sys/attr.h>
#include <copyfile.h>
#include <dlfcn.h>
#include <mach/mach.h>
#include <libproc.h>

extern char **environ;
extern int clonefile(const char *, const char *, int);
extern int clonefileat(int, const char *, int, const char *, int);
extern ssize_t preadv(int, const struct iovec *, int, off_t);
extern ssize_t pwritev(int, const struct iovec *, int, off_t);
#ifndef POSIX_SPAWN_WAITPID
#define POSIX_SPAWN_WAITPID 0x0040
#endif
extern int task_read_for_pid(mach_port_name_t, int, mach_port_name_t *);
__attribute__((weak_import)) extern int __preadv_nocancel(void) __asm__("___preadv_nocancel");
__attribute__((weak_import)) extern int __pwritev_nocancel(void) __asm__("___pwritev_nocancel");
__attribute__((weak_import)) extern int __fstat(void) __asm__("___fstat");
__attribute__((weak_import)) extern int __lstat(void) __asm__("___lstat");
__attribute__((weak_import)) extern int __stat(void) __asm__("___stat");
__attribute__((weak_import)) extern int __fstatfs(void) __asm__("___fstatfs");
__attribute__((weak_import)) extern int __statfs(void) __asm__("___statfs");
__attribute__((weak_import)) extern int __getfsstat(void) __asm__("___getfsstat");
__attribute__((weak_import)) extern int __execve(void) __asm__("___execve");
__attribute__((weak_import)) extern int __openat_dprotected_np(void) __asm__("___openat_dprotected_np");
__attribute__((weak_import)) extern int w_openat_dprotected(void) __asm__("_openat_dprotected_np");
__attribute__((weak_import)) extern int __proc_info_extended_id(void) __asm__("___proc_info_extended_id");
__attribute__((weak_import)) extern int __debug_syscall_reject(void) __asm__("___debug_syscall_reject");
__attribute__((weak_import)) extern int w_debug_syscall_reject(void) __asm__("_debug_syscall_reject");
__attribute__((weak_import)) extern int mach_vm_reclaim_try_enter(void) __asm__("_mach_vm_reclaim_try_enter");
__attribute__((weak_import)) extern int mach_eventlink_create(void) __asm__("_mach_eventlink_create");
__attribute__((weak_import)) extern int os_channel_create(void) __asm__("_os_channel_create");
__attribute__((weak_import)) extern int exclaves_boot(void) __asm__("_exclaves_boot");
__attribute__((weak_import)) extern int w_clonefile(void) __asm__("_clonefile");
__attribute__((weak_import)) extern int w_getattrlistbulk(void) __asm__("_getattrlistbulk");
__attribute__((weak_import)) extern int w_proc_pidpath(void) __asm__("_proc_pidpath");
__attribute__((weak_import)) extern int w_getarchpref(void) __asm__("_posix_spawnattr_getarchpref_np");
__attribute__((weak_import)) extern int w_setnosmt(void) __asm__("_posix_spawnattr_setnosmt_np");
__attribute__((weak_import)) extern int w_setcsm(void) __asm__("_posix_spawnattr_set_csm_np");
__attribute__((weak_import)) extern int posix_spawnattr_set_conclave_id_np(void) __asm__("_posix_spawnattr_set_conclave_id_np");
__attribute__((weak_import)) extern int posix_spawnattr_set_launch_type_np(void) __asm__("_posix_spawnattr_set_launch_type_np");
__attribute__((weak_import)) extern int posix_spawnattr_set_platform_np(void) __asm__("_posix_spawnattr_set_platform_np");
__attribute__((weak_import)) extern int posix_spawnattr_set_ptrauth_task_port_np(void) __asm__("_posix_spawnattr_set_ptrauth_task_port_np");
__attribute__((weak_import)) extern int posix_spawnattr_set_alt_rosetta_np(void) __asm__("_posix_spawnattr_set_alt_rosetta_np");
__attribute__((weak_import)) extern int mach_msg2_trap(void) __asm__("_mach_msg2_trap");
__attribute__((weak_import)) extern int exc_server(void) __asm__("_exc_server");
__attribute__((weak_import)) extern char ___kernelVersionString[];
__attribute__((weak_import)) extern int ___kernelVersionNumber;


#define P(...) do { printf(__VA_ARGS__); putchar('\n'); fflush(stdout); } while (0)
#define B(x) ((x) ? 1 : 0)

static void mkfile(const char *p, const char *data) {
	int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd >= 0) { (void)!write(fd, data, strlen(data)); close(fd); }
}
static int slurp(const char *p, char *buf, size_t n) {
	int fd = open(p, O_RDONLY);
	if (fd < 0) return -1;
	ssize_t r = read(fd, buf, n - 1);
	close(fd);
	if (r < 0) return -1;
	buf[r] = 0;
	return (int)r;
}

int main(void) {
	char buf[4096];
	struct stat st1, st2;
	int rc, e;

	/* clonefile */
	mkfile("src.txt", "hello-clone");
	errno = 0; rc = clonefile("src.txt", "dst.txt", 0); e = errno;
	P("clonefile.ok rc=%d errno=%d", rc, e);
	P("clonefile.content eq=%d", B(slurp("dst.txt", buf, sizeof buf) == 11 && strcmp(buf, "hello-clone") == 0));
	if (stat("src.txt", &st1) == 0 && stat("dst.txt", &st2) == 0)
		P("clonefile.inode_diff=%d size_eq=%d", B(st1.st_ino != st2.st_ino), B(st1.st_size == st2.st_size));
	errno = 0; rc = clonefile(NULL, "x.txt", 0); e = errno;
	P("clonefile.nullsrc rc=%d errno=%d", rc, e);
	errno = 0; rc = clonefile("src.txt", NULL, 0); e = errno;
	P("clonefile.nulldst rc=%d errno=%d", rc, e);
	errno = 0; rc = clonefile("nope.txt", "y.txt", 0); e = errno;
	P("clonefile.missing rc=%d errno=%d", rc, e);
	errno = 0; rc = clonefile("src.txt", "z.txt", (int)0x80000000); e = errno;
	P("clonefile.badflags rc=%d errno=%d", rc, e);
	mkdir("srcdir", 0755);
	errno = 0; rc = clonefile("srcdir", "dirdst", 0); e = errno;
	P("clonefile.dirsrc rc=%d errno=%d", rc, e);

	/* clonefileat */
	int dfd = open(".", O_RDONLY);
	errno = 0; rc = clonefileat(dfd, "src.txt", AT_FDCWD, "dst2.txt", 0); e = errno;
	/* note: args are (olddirfd, oldpath, newdirfd, newpath, flags) */
	P("clonefileat.basic rc=%d errno=%d exists=%d", rc, e, B(access("dst2.txt", F_OK) == 0));
	errno = 0; rc = clonefileat(9999, "src.txt", AT_FDCWD, "dst3.txt", 0); e = errno;
	P("clonefileat.badoldfd rc=%d errno=%d", rc, e);
	errno = 0; rc = clonefileat(dfd, NULL, AT_FDCWD, "d.txt", 0); e = errno;
	P("clonefileat.nullold rc=%d errno=%d", rc, e);
	close(dfd);

	/* getattrlist */
	{
		struct attrlist al; memset(&al, 0, sizeof al);
		al.bitmapcount = ATTR_BIT_MAP_COUNT;
		al.commonattr = ATTR_CMN_NAME | ATTR_CMN_OBJTYPE | ATTR_CMN_OBJID;
		char abuf[1024];
		errno = 0; rc = getattrlist("src.txt", &al, abuf, sizeof abuf, 0); e = errno;
		uint32_t got_objtype = 0;
		if (rc >= 0) {
			struct attrreference *ref = (struct attrreference *)(abuf + sizeof(uint32_t));
			(void)ref;
			struct { uint32_t length; uint32_t objtype; } *h = (void *)abuf;
			got_objtype = h->objtype;
		}
		P("getattrlist.ok rc=%d errno=%d objtype=%u", rc, e, got_objtype);
		errno = 0; rc = getattrlist("src.txt", NULL, abuf, sizeof abuf, 0); e = errno;
		P("getattrlist.nullalist rc=%d errno=%d", rc, e);
		errno = 0; rc = getattrlist("src.txt", &al, NULL, 0, 0); e = errno;
		P("getattrlist.zerobuf rc=%d errno=%d", rc, e);
		errno = 0; rc = getattrlist("nope.txt", &al, abuf, sizeof abuf, 0); e = errno;
		P("getattrlist.missing rc=%d errno=%d", rc, e);
		errno = 0; rc = getattrlist("src.txt", &al, abuf, sizeof abuf, 0x80000000); e = errno;
		P("getattrlist.badopt rc=%d errno=%d", rc, e);
	}
	/* getattrlistbulk */
	{
		struct attrlist al; memset(&al, 0, sizeof al);
		al.bitmapcount = ATTR_BIT_MAP_COUNT;
		al.commonattr = ATTR_CMN_NAME;
		char abuf[4096];
		int d = open(".", O_RDONLY);
		errno = 0; ssize_t r = getattrlistbulk(d, &al, abuf, sizeof abuf, 0); e = errno;
		P("getattrlistbulk.ok n=%zd errno=%d", r, e);
		errno = 0; r = getattrlistbulk(9999, &al, abuf, sizeof abuf, 0); e = errno;
		P("getattrlistbulk.badfd n=%zd errno=%d", r, e);
		errno = 0; r = getattrlistbulk(d, NULL, abuf, sizeof abuf, 0); e = errno;
		P("getattrlistbulk.nullalist n=%zd errno=%d", r, e);
		errno = 0; r = getattrlistbulk(d, &al, NULL, 0, 0); e = errno;
		P("getattrlistbulk.zerobuf n=%zd errno=%d", r, e);
		close(d);
	}

	/* copyfile */
	{
		copyfile_state_t st = copyfile_state_alloc();
		errno = 0; rc = copyfile("src.txt", "cp.txt", st, COPYFILE_ALL); e = errno;
		P("copyfile.ok rc=%d errno=%d content=%d", rc, e,
		  B(slurp("cp.txt", buf, sizeof buf) == 11 && strcmp(buf, "hello-clone") == 0));
		errno = 0; rc = copyfile("nope.txt", "cp2.txt", st, COPYFILE_ALL); e = errno;
		P("copyfile.missing rc=%d errno=%d", rc, e);
		errno = 0; rc = copyfile("src.txt", "cp3.txt", NULL, COPYFILE_ALL); e = errno;
		P("copyfile.nullstate rc=%d errno=%d", rc, e);
		errno = 0; rc = copyfile("src.txt", "cp4.txt", st, 0x80000000); e = errno;
		P("copyfile.badflags rc=%d errno=%d", rc, e);
		copyfile_state_free(st);
	}

	/* F_GETPATH */
	{
		int fd = open("src.txt", O_RDONLY);
		char pb[1024]; memset(pb, 0, sizeof pb);
		errno = 0; rc = fcntl(fd, F_GETPATH, pb); e = errno;
		const char *slash = strrchr(pb, '/');
		P("f_getpath.file rc=%d errno=%d tail_is_src=%d", rc, e, B(slash && strcmp(slash + 1, "src.txt") == 0));
		errno = 0; rc = fcntl(fd, F_GETPATH, NULL); e = errno;
		P("f_getpath.nullbuf rc=%d errno=%d", rc, e);
		errno = 0; rc = fcntl(9999, F_GETPATH, pb); e = errno;
		P("f_getpath.badfd rc=%d errno=%d", rc, e);
		close(fd);
		int dd = open(".", O_RDONLY);
		memset(pb, 0, sizeof pb);
		errno = 0; rc = fcntl(dd, F_GETPATH, pb); e = errno;
		P("f_getpath.dir rc=%d errno=%d isabs=%d", rc, e, B(pb[0] == '/'));
		close(dd);
	}

	/* proc_pidpath */
	{
		char pb[1024]; memset(pb, 0, sizeof pb);
		errno = 0; rc = proc_pidpath(getpid(), pb, sizeof pb); e = errno;
		const char *slash = strrchr(pb, '/');
		P("proc_pidpath.self rc_pos=%d errno=%d tail_probe=%d", B(rc>0), e, B(slash && strstr(slash + 1, "C52probe") != NULL));
		errno = 0; rc = proc_pidpath(getpid(), pb, 0); e = errno;
		P("proc_pidpath.zerosize rc=%d errno=%d", rc, e);
		errno = 0; rc = proc_pidpath(getpid(), NULL, 1024); e = errno;
		P("proc_pidpath.nullbuf rc=%d errno=%d", rc, e);
		errno = 0; rc = proc_pidpath(999999, pb, sizeof pb); e = errno;
		P("proc_pidpath.badpid rc=%d errno=%d", rc, e);
		errno = 0; rc = proc_pidpath(0, pb, sizeof pb); e = errno;
		P("proc_pidpath.pid0 rc=%d errno=%d", rc, e);
	}

	/* posix_spawnattr */
	{
		posix_spawnattr_t attr;
		errno = 0; rc = posix_spawnattr_init(&attr); e = errno;
		P("spawnattr.init rc=%d errno=%d", rc, e);
		short fl = 0;
		rc = posix_spawnattr_getflags(&attr, &fl);
		P("spawnattr.getflags_default rc=%d flags=%d", rc, (int)fl);
		rc = posix_spawnattr_setflags(&attr, POSIX_SPAWN_WAITPID);
		short fl2 = 0; int rc2 = posix_spawnattr_getflags(&attr, &fl2);
		P("spawnattr.setgetflags rc=%d rc2=%d flags=%d", rc, rc2, (int)fl2);
		cpu_type_t ct[4] = {0,0,0,0}; cpu_subtype_t cst[4] = {0,0,0,0}; size_t nct = 0;
		errno = 0; rc = posix_spawnattr_getarchpref_np(&attr, 4, ct, cst, &nct); e = errno;
		P("spawnattr.getarchpref rc=%d errno=%d n=%zu cputype=%d", rc, e, nct, (int)(nct?ct[0]:0));
		cpu_type_t want[1] = { CPU_TYPE_ARM64 }; cpu_subtype_t wantsub[1] = { CPU_SUBTYPE_ARM64_ALL };
		size_t nwant = 1;
		errno = 0; rc = posix_spawnattr_setarchpref_np(&attr, 1, want, wantsub, &nwant); e = errno;
		cpu_type_t ct2[4] = {0,0,0,0}; cpu_subtype_t cst2[4] = {0,0,0,0}; size_t nct2 = 0;
		int rc2b = posix_spawnattr_getarchpref_np(&attr, 4, ct2, cst2, &nct2);
		(void)nct2;
		P("spawnattr.setarchpref rc=%d errno=%d rc2=%d cputype=%d", rc, e, rc2b, (int)(nct2?ct2[0]:0));
		errno = 0; rc = posix_spawnattr_setnosmt_np(&attr); e = errno;
		P("spawnattr.setnosmt rc=%d errno=%d", rc, e);
		errno = 0; rc = posix_spawnattr_set_csm_np(&attr, 0); e = errno;
		P("spawnattr.set_csm0 rc=%d errno=%d", rc, e);
		errno = 0; rc = posix_spawnattr_getflags(NULL, &fl); e = errno;
		P("spawnattr.getflags_null rc=%d errno=%d", rc, e);
		posix_spawnattr_destroy(&attr);
	}

	/* posix_spawn actual */
	{
		posix_spawnattr_t attr; posix_spawnattr_init(&attr);
		posix_spawn_file_actions_t fa; posix_spawn_file_actions_init(&fa);
		char *argv[] = { "/usr/bin/true", NULL };
		char *envp[] = { NULL };
		pid_t pid = 0;
		errno = 0; rc = posix_spawn(&pid, argv[0], &fa, &attr, argv, envp); e = errno;
		int status = 0; pid_t w = 0;
		if (rc == 0 && pid > 0) w = waitpid(pid, &status, 0);
		P("posix_spawn.true rc=%d errno=%d wait_ok=%d exited=%d code=%d", rc, e, B(w == pid), B(w > 0 && WIFEXITED(status)), B(w > 0 && WIFEXITED(status)) ? WEXITSTATUS(status) : -1);
		errno = 0; pid = 0; rc = posix_spawn(&pid, "/nonexistent-xyz", &fa, &attr, argv, envp); e = errno;
		P("posix_spawn.missing rc=%d errno=%d", rc, e);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}

	/* preadv/pwritev sanity (C29 wrappers) */
	{
		mkfile("pv.txt", "0123456789");
		int fd = open("pv.txt", O_RDWR);
		char b1[4] = {0}, b2[4] = {0};
		struct iovec iov[2] = {{b1, 3}, {b2, 3}};
		errno = 0; ssize_t r = preadv(fd, iov, 2, 2); e = errno;
		P("preadv.ok n=%zd errno=%d data123=%d offkept=%d", r, e, B(b1[0]=='2' && b1[1]=='3' && b2[0]=='5'), B(lseek(fd,0,SEEK_CUR)==0));
		errno = 0; r = preadv(fd, iov, 0, 0); e = errno;
		P("preadv.zerocnt n=%zd errno=%d", r, e);
		errno = 0; r = preadv(fd, NULL, 1, 0); e = errno;
		P("preadv.null n=%zd errno=%d", r, e);
		close(fd);
	}

	/* task_read_for_pid */
	{
		mach_port_name_t t = 0;
		errno = 0; rc = task_read_for_pid(mach_task_self(), getpid(), &t); e = errno;
		P("task_read_for_pid.self rc=%d errno=%d hasport=%d", rc, e, B(t != 0 && t != MACH_PORT_NULL));
		if (t) mach_port_deallocate(mach_task_self(), t);
		errno = 0; rc = task_read_for_pid(mach_task_self(), 999999, &t); e = errno;
		P("task_read_for_pid.badpid rc=%d errno=%d", rc, e);
	}

	/* debug_syscall_reject + openat_dprotected_np + reclaim trap */
	{
		extern int debug_syscall_reject(int);
		extern mach_error_t mach_vm_reclaim_update_kernel_accounting_trap(mach_port_name_t, uint64_t *);
		uint64_t bytes = 777;
		mach_error_t kr = mach_vm_reclaim_update_kernel_accounting_trap(mach_task_self(), &bytes);
		P("reclaim.self kr=%d bytes_changed=%d", (int)kr, B(bytes != 777));
		kr = mach_vm_reclaim_update_kernel_accounting_trap(0, &bytes);
		P("reclaim.badport kr=%d", (int)kr);
		int dpd = openat_dprotected_np(AT_FDCWD, "src.txt", O_RDONLY, 2, 0);
		P("openat_dp.rdonly ok=%d", B(dpd >= 0));
		if (dpd >= 0) close(dpd);
		errno = 0; dpd = openat_dprotected_np(9999, "src.txt", O_RDONLY, 2, 0); e = errno;
		P("openat_dp.badfd rc=%d errno=%d", dpd, e);
		errno = 0; dpd = openat_dprotected_np(AT_FDCWD, NULL, O_RDONLY, 2, 0); e = errno;
		P("openat_dp.nullpath rc=%d errno=%d", dpd, e);
	}
	/* symbol surface via weak imports (dlsym does not descend the
	 * libSystem umbrella re-export graph on modern dyld). */
	{
		void *h = dlopen("/usr/lib/system/libsystem_kernel.dylib", RTLD_NOW);
		P("dlopen.kernel %d", B(h != NULL));
#define CK(nm) P("sym." #nm " %d", B((void*)nm != NULL))
P("sym.___preadv_nocancel %d", B((void*)__preadv_nocancel != NULL));
P("sym.___pwritev_nocancel %d", B((void*)__pwritev_nocancel != NULL));
P("sym.___fstat %d", B((void*)__fstat != NULL));
P("sym.___lstat %d", B((void*)__lstat != NULL));
P("sym.___stat %d", B((void*)__stat != NULL));
P("sym.___fstatfs %d", B((void*)__fstatfs != NULL));
P("sym.___statfs %d", B((void*)__statfs != NULL));
P("sym.___getfsstat %d", B((void*)__getfsstat != NULL));
P("sym.___execve %d", B((void*)__execve != NULL));
P("sym.___openat_dprotected_np %d", B((void*)__openat_dprotected_np != NULL));
P("sym._openat_dprotected_np %d", B((void*)w_openat_dprotected != NULL));
P("sym.___proc_info_extended_id %d", B((void*)__proc_info_extended_id != NULL));
P("sym.___debug_syscall_reject %d", B((void*)__debug_syscall_reject != NULL));
P("sym._debug_syscall_reject %d", B((void*)w_debug_syscall_reject != NULL));
P("sym._mach_vm_reclaim_try_enter %d", B((void*)mach_vm_reclaim_try_enter != NULL));
P("sym._mach_eventlink_create %d", B((void*)mach_eventlink_create != NULL));
P("sym._os_channel_create %d", B((void*)os_channel_create != NULL));
P("sym._exclaves_boot %d", B((void*)exclaves_boot != NULL));
P("sym._clonefile %d", B((void*)w_clonefile != NULL));
P("sym._getattrlistbulk %d", B((void*)w_getattrlistbulk != NULL));
P("sym._proc_pidpath %d", B((void*)w_proc_pidpath != NULL));
P("sym._posix_spawnattr_getarchpref_np %d", B((void*)w_getarchpref != NULL));
P("sym._posix_spawnattr_setnosmt_np %d", B((void*)w_setnosmt != NULL));
P("sym._posix_spawnattr_set_csm_np %d", B((void*)w_setcsm != NULL));
P("sym._posix_spawnattr_set_conclave_id_np %d", B((void*)posix_spawnattr_set_conclave_id_np != NULL));
P("sym._posix_spawnattr_set_launch_type_np %d", B((void*)posix_spawnattr_set_launch_type_np != NULL));
P("sym._posix_spawnattr_set_platform_np %d", B((void*)posix_spawnattr_set_platform_np != NULL));
P("sym._posix_spawnattr_set_ptrauth_task_port_np %d", B((void*)posix_spawnattr_set_ptrauth_task_port_np != NULL));
P("sym._posix_spawnattr_set_alt_rosetta_np %d", B((void*)posix_spawnattr_set_alt_rosetta_np != NULL));
P("sym._mach_msg2_trap %d", B((void*)mach_msg2_trap != NULL));
P("sym._exc_server %d", B((void*)exc_server != NULL));
#undef CK
		const char *kstr = &___kernelVersionString != NULL ? ___kernelVersionString : NULL;
		const int *knum = &___kernelVersionNumber != NULL ? &___kernelVersionNumber : NULL;
		if (kstr == NULL || knum == NULL) {
			void *kh = dlopen("/usr/lib/system/libsystem_kernel.dylib", RTLD_NOW);
			if (kh != NULL) {
				if (kstr == NULL)
					kstr = (const char *)dlsym(kh, "____kernelVersionString");
				if (knum == NULL)
					knum = (const int *)dlsym(kh, "____kernelVersionNumber");
			}
		}
		P("kver.str_present=%d num_present=%d", B(kstr != NULL), B(knum != NULL));
		if (kstr != NULL)
			P("kver.str_has_libsyscall=%d", B(strstr(kstr, "Libsyscall-") != NULL));
		if (knum != NULL)
			P("kver.num_sentinel=%d", B((unsigned)*knum == 0xcccccccdU));
	}
	P("C52-DONE");
	return 0;
}
