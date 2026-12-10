/*
 * Y6-libproc.c -- libproc ABI/size/sanity parity probe.
 *
 * Compiled for host and guest.  We declare the four libproc entry points
 * ourselves so the same source builds against the host SDK (<libproc.h>) and
 * the ravynOS SDK (which exposes them under <apple/libproc.h>); the public
 * structures/constants come from <sys/proc_info.h> on both.
 *
 * Apple: xnu libsyscall/wrappers/libproc/libproc.c; SDK: <sys/proc_info.h>,
 * <libproc.h>; host probe macOS 26.0 (arm64).
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/proc_info.h>

extern int proc_listpids(uint32_t type, uint32_t typeinfo, void *buffer, int buffersize);
extern int proc_name(int pid, void *buffer, uint32_t buffersize);
extern int proc_pidpath(int pid, void *buffer, uint32_t buffersize);
extern int proc_pidinfo(int pid, int flavor, uint64_t arg, void *buffer, int buffersize);

int
main(void)
{
    struct proc_taskallinfo ti;
    char name[64], path[1024];
    int pids[64];
    int pid = (int)getpid();
    int ri, ni, pi, li;
    memset(&ti, 0, sizeof(ti));
    memset(name, 0, sizeof(name));
    memset(path, 0, sizeof(path));
    memset(pids, 0, sizeof(pids));

    printf("Y6-LIBPROC-BEGIN\n");
    printf("sizeof_proc_taskallinfo=%zu\n", sizeof(struct proc_taskallinfo));
    printf("sizeof_proc_bsdinfo=%zu\n", sizeof(struct proc_bsdinfo));
    printf("sizeof_proc_taskinfo=%zu\n", sizeof(struct proc_taskinfo));
    printf("PROC_PIDTASKALLINFO=%d\n", PROC_PIDTASKALLINFO);

    ri = proc_pidinfo(pid, PROC_PIDTASKALLINFO, 0, &ti, sizeof(ti));
    printf("pidinfo_ret=%d\n", ri);
    printf("pidinfo_size=%zu\n", sizeof(ti));
    printf("pbi_pid_ok=%d\n", (ri == (int)sizeof(ti) && ti.pbsd.pbi_pid == pid) ? 1 : 0);
    printf("ptinfo_ok=%d\n", (ri == (int)sizeof(ti) &&
        ti.ptinfo.pti_virtual_size >= ti.ptinfo.pti_resident_size) ? 1 : 0);

    ni = proc_name(pid, name, sizeof(name));
    printf("name_ret=%d\n", ni > 0 ? 1 : 0);
    printf("name_valid=%d\n", (ni > 0 && name[0] != '\0') ? 1 : 0);

    pi = proc_pidpath(pid, path, sizeof(path));
    printf("path_ret=%d\n", pi > 0 ? 1 : 0);
    printf("path_absolute=%d\n", (pi > 0 && path[0] == '/') ? 1 : 0);

    li = proc_listpids(PROC_ALL_PIDS, 0, pids, sizeof(pids));
    printf("listpids_ret=%d\n", li > 0 ? 1 : 0);
    printf("listpids_count_ge1=%d\n", (li >= (int)sizeof(int)) ? 1 : 0);
    printf("Y6-LIBPROC-END\n");
    return 0;
}
