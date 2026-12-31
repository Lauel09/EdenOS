/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Read-only privileged system process statistics service (/usr/libexec/eden-sysmond).
 * Serves process metrics (including root processes and pid 0 kernel_task) and
 * per-process open file/socket listings over /var/run/eden-sysmond.sock so
 * unprivileged clients such as Pulse never need root or setuid.
 */

#include "sysmond_proto.h"

#include <arpa/inet.h>
#include <errno.h>
#include <libproc.h>
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <mach/mach_time.h>
#include <mach/task_info.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/proc_info.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#define SYSMOND_MAX_CLIENTS 16

static volatile sig_atomic_t g_stop = 0;
static pthread_mutex_t g_clients_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_active_clients = 0;

static void on_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static bool read_full(int fd, void *buf, size_t len) {
    uint8_t *p = (uint8_t *)buf;
    size_t off = 0;
    while (off < len) {
        ssize_t n = read(fd, p + off, len - off);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (n == 0) return false;
        off += (size_t)n;
    }
    return true;
}

static bool write_full(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, p + off, len - off);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (n == 0) return false;
        off += (size_t)n;
    }
    return true;
}

static uint64_t ticks_to_ns(uint64_t ticks, const mach_timebase_info_data_t *tb) {
    if (tb->denom == 0) return ticks;
    return (ticks / tb->denom) * tb->numer + ((ticks % tb->denom) * tb->numer) / tb->denom;
}

static void fill_task_memory_and_ports(pid_t pid, sysmond_proc_t *out) {
    mach_port_t task = MACH_PORT_NULL;
    if (task_for_pid(mach_task_self(), pid, &task) != KERN_SUCCESS || task == MACH_PORT_NULL) {
        return;
    }

    task_vm_info_data_t vm;
    memset(&vm, 0, sizeof(vm));
    mach_msg_type_number_t vmCount = TASK_VM_INFO_COUNT;
    if (task_info(task, TASK_VM_INFO, (task_info_t)&vm, &vmCount) == KERN_SUCCESS) {
        out->private_bytes = (uint64_t)vm.internal;
        out->compressed_bytes = (uint64_t)vm.compressed;
        out->purgeable_bytes = (uint64_t)vm.purgeable_volatile_resident;
        uint64_t res = (uint64_t)vm.resident_size;
        if (res > 0 && out->rss_bytes == 0) out->rss_bytes = res;
        if (vm.phys_footprint > 0 && out->phys_footprint_bytes == 0)
            out->phys_footprint_bytes = (uint64_t)vm.phys_footprint;
        if (res > (uint64_t)vm.internal)
            out->shared_bytes = res - (uint64_t)vm.internal;
        else
            out->shared_bytes = 0;
        out->valid_mask |= SYSMOND_VALID_MEMORY_DETAIL;
    }

    mach_port_name_array_t names = NULL;
    mach_msg_type_number_t ncount = 0;
    mach_port_type_array_t types = NULL;
    mach_msg_type_number_t tcount = 0;
    if (mach_port_names(task, &names, &ncount, &types, &tcount) == KERN_SUCCESS) {
        out->port_count = (uint32_t)ncount;
        out->valid_mask |= SYSMOND_VALID_PORTS;
        if (names) vm_deallocate(mach_task_self(), (vm_address_t)names, ncount * sizeof(*names));
        if (types) vm_deallocate(mach_task_self(), (vm_address_t)types, tcount * sizeof(*types));
    }

    mach_port_deallocate(mach_task_self(), task);
}

static void handle_snapshot(int cfd) {
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0 };
    size_t bufSize = 0;
    if (sysctl(mib, 4, NULL, &bufSize, NULL, 0) != 0 || bufSize == 0) {
        sysmond_resp_hdr_t err = { SYSMOND_MAGIC, SYSMOND_VERSION, (uint32_t)errno, 0 };
        write_full(cfd, &err, sizeof(err));
        return;
    }
    bufSize = bufSize * 5 / 4 + sizeof(struct kinfo_proc) * 8;
    struct kinfo_proc *kprocs = (struct kinfo_proc *)malloc(bufSize);
    if (!kprocs) {
        sysmond_resp_hdr_t err = { SYSMOND_MAGIC, SYSMOND_VERSION, ENOMEM, 0 };
        write_full(cfd, &err, sizeof(err));
        return;
    }
    if (sysctl(mib, 4, kprocs, &bufSize, NULL, 0) != 0) {
        free(kprocs);
        sysmond_resp_hdr_t err = { SYSMOND_MAGIC, SYSMOND_VERSION, (uint32_t)errno, 0 };
        write_full(cfd, &err, sizeof(err));
        return;
    }

    size_t count = bufSize / sizeof(struct kinfo_proc);
    sysmond_proc_t *recs = (sysmond_proc_t *)calloc(count > 0 ? count : 1, sizeof(sysmond_proc_t));
    if (!recs) {
        free(kprocs);
        sysmond_resp_hdr_t err = { SYSMOND_MAGIC, SYSMOND_VERSION, ENOMEM, 0 };
        write_full(cfd, &err, sizeof(err));
        return;
    }

    mach_timebase_info_data_t tb = { 1, 1 };
    mach_timebase_info(&tb);

    /* Query VM compressor bytes once so PID 0 (kernel_task) can subtract
     * compressor pages held in kernel VA on behalf of user tasks. */
    uint64_t compressorBytes = 0;
    {
        vm_size_t pageSize = 4096;
        host_page_size(mach_host_self(), &pageSize);
        vm_statistics64_data_t vmstat;
        memset(&vmstat, 0, sizeof(vmstat));
        mach_msg_type_number_t vmc = HOST_VM_INFO64_COUNT;
        if (host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t)&vmstat, &vmc) == KERN_SUCCESS) {
            compressorBytes = (uint64_t)vmstat.compressor_page_count * (uint64_t)pageSize;
        }
    }

    size_t outCount = 0;
    for (size_t i = 0; i < count; i++) {
        pid_t pid = kprocs[i].kp_proc.p_pid;
        if (pid < 0) continue;

        sysmond_proc_t *r = &recs[outCount++];
        r->pid = (int32_t)pid;
        r->ppid = (int32_t)kprocs[i].kp_eproc.e_ppid;
        r->pgid = (int32_t)kprocs[i].kp_eproc.e_pgid;
        r->uid = (uint32_t)kprocs[i].kp_eproc.e_ucred.cr_uid;
        r->p_flag = (uint32_t)kprocs[i].kp_proc.p_flag;
        r->start_sec = (int64_t)kprocs[i].kp_proc.p_starttime.tv_sec;
        r->start_usec = (int32_t)kprocs[i].kp_proc.p_starttime.tv_usec;

        const char *comm = kprocs[i].kp_proc.p_comm;
        if (comm[0] != '\0') {
            strlcpy(r->name, comm, sizeof(r->name));
        } else if (pid == 0) {
            strlcpy(r->name, "kernel_task", sizeof(r->name));
        }

        char pathbuf[PROC_PIDPATHINFO_MAXSIZE];
        int plen = proc_pidpath(pid, pathbuf, sizeof(pathbuf));
        if (plen > 0) {
            strlcpy(r->exec_path, pathbuf, sizeof(r->exec_path));
            r->valid_mask |= SYSMOND_VALID_PATH;
        }

        struct proc_taskallinfo tai;
        memset(&tai, 0, sizeof(tai));
        int tsz = proc_pidinfo(pid, PROC_PIDTASKALLINFO, 0, &tai, (int)sizeof(tai));
        if (tsz == (int)sizeof(tai)) {
            r->valid_mask |= SYSMOND_VALID_TASKINFO;
            if (tai.pbsd.pbi_name[0] != '\0') {
                strlcpy(r->name, tai.pbsd.pbi_name, sizeof(r->name));
            }
            r->cpu_user_ns = ticks_to_ns(tai.ptinfo.pti_total_user, &tb);
            r->cpu_sys_ns = ticks_to_ns(tai.ptinfo.pti_total_system, &tb);
            r->thread_count = (uint32_t)(tai.ptinfo.pti_threadnum > 0 ? tai.ptinfo.pti_threadnum : 0);
            r->rss_bytes = (uint64_t)tai.ptinfo.pti_resident_size;
            r->virtual_bytes = (uint64_t)tai.ptinfo.pti_virtual_size;
            r->csw = (uint64_t)(tai.ptinfo.pti_csw > 0 ? tai.ptinfo.pti_csw : 0);
            r->faults = (uint64_t)(tai.ptinfo.pti_faults > 0 ? tai.ptinfo.pti_faults : 0);
            r->pageins = (uint64_t)(tai.ptinfo.pti_pageins > 0 ? tai.ptinfo.pti_pageins : 0);
            r->syscalls_mach = (uint64_t)(tai.ptinfo.pti_syscalls_mach > 0 ? tai.ptinfo.pti_syscalls_mach : 0);
            r->syscalls_unix = (uint64_t)(tai.ptinfo.pti_syscalls_unix > 0 ? tai.ptinfo.pti_syscalls_unix : 0);
        } else {
            struct proc_taskinfo ti;
            memset(&ti, 0, sizeof(ti));
            int tsz2 = proc_pidinfo(pid, PROC_PIDTASKINFO, 0, &ti, (int)sizeof(ti));
            if (tsz2 == (int)sizeof(ti)) {
                r->valid_mask |= SYSMOND_VALID_TASKINFO;
                r->cpu_user_ns = ticks_to_ns(ti.pti_total_user, &tb);
                r->cpu_sys_ns = ticks_to_ns(ti.pti_total_system, &tb);
                r->thread_count = (uint32_t)(ti.pti_threadnum > 0 ? ti.pti_threadnum : 0);
                r->rss_bytes = (uint64_t)ti.pti_resident_size;
                r->virtual_bytes = (uint64_t)ti.pti_virtual_size;
                r->csw = (uint64_t)(ti.pti_csw > 0 ? ti.pti_csw : 0);
                r->faults = (uint64_t)(ti.pti_faults > 0 ? ti.pti_faults : 0);
                r->pageins = (uint64_t)(ti.pti_pageins > 0 ? ti.pti_pageins : 0);
                r->syscalls_mach = (uint64_t)(ti.pti_syscalls_mach > 0 ? ti.pti_syscalls_mach : 0);
                r->syscalls_unix = (uint64_t)(ti.pti_syscalls_unix > 0 ? ti.pti_syscalls_unix : 0);
            }
        }

        struct rusage_info_v4 ru;
        memset(&ru, 0, sizeof(ru));
        if (proc_pid_rusage(pid, RUSAGE_INFO_V4, (rusage_info_t *)&ru) == 0) {
            r->valid_mask |= SYSMOND_VALID_RUSAGE | SYSMOND_VALID_DISK_IO;
            r->phys_footprint_bytes = ru.ri_phys_footprint;
            r->idle_wakeups = ru.ri_pkg_idle_wkups;
            r->interrupt_wakeups = ru.ri_interrupt_wkups;
            r->disk_read_bytes = ru.ri_diskio_bytesread;
            r->disk_write_bytes = ru.ri_diskio_byteswritten;
            if (r->rss_bytes == 0 && ru.ri_resident_size > 0)
                r->rss_bytes = ru.ri_resident_size;
            if (!(r->valid_mask & SYSMOND_VALID_TASKINFO)) {
                r->cpu_user_ns = ticks_to_ns(ru.ri_user_time, &tb);
                r->cpu_sys_ns = ticks_to_ns(ru.ri_system_time, &tb);
            }
        }

        if (pid > 0) {
            fill_task_memory_and_ports(pid, r);
        } else if (pid == 0 && r->rss_bytes > 0) {
            /* Match XNU's kernel_task accounting (task.c): use kernel_pmap
             * resident size minus VM compressor pages held for user tasks.
             * Never substitute system-wide wire_count (which includes user
             * mlock, IOSurface, and framebuffer pages). */
            uint64_t kernBytes = (r->rss_bytes > compressorBytes)
                ? (r->rss_bytes - compressorBytes) : r->rss_bytes;
            r->rss_bytes = kernBytes;
            if (r->phys_footprint_bytes == 0)
                r->phys_footprint_bytes = kernBytes;
            if (r->private_bytes == 0) {
                r->private_bytes = kernBytes;
                r->valid_mask |= SYSMOND_VALID_MEMORY_DETAIL;
            }
            r->valid_mask |= SYSMOND_VALID_TASKINFO;
        }
    }

    sysmond_resp_hdr_t hdr = {
        SYSMOND_MAGIC,
        SYSMOND_VERSION,
        0u,
        (uint32_t)outCount
    };
    if (write_full(cfd, &hdr, sizeof(hdr)) && outCount > 0) {
        write_full(cfd, recs, outCount * sizeof(sysmond_proc_t));
    }

    free(recs);
    free(kprocs);
}

static void append_str(char **buf, size_t *len, size_t *cap, const char *s) {
    size_t slen = strlen(s);
    if (*len + slen + 1 > *cap) {
        size_t ncap = (*cap == 0) ? 4096 : (*cap * 2);
        while (ncap < *len + slen + 1) ncap *= 2;
        char *nb = (char *)realloc(*buf, ncap);
        if (!nb) return;
        *buf = nb;
        *cap = ncap;
    }
    memcpy(*buf + *len, s, slen);
    *len += slen;
    (*buf)[*len] = '\0';
}

static bool lookup_process_uid(pid_t pid, uid_t *out_uid) {
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, pid };
    struct kinfo_proc kp;
    size_t sz = sizeof(kp);
    memset(&kp, 0, sizeof(kp));
    if (sysctl(mib, 4, &kp, &sz, NULL, 0) != 0 || sz < sizeof(struct kinfo_proc)) {
        return false;
    }
    *out_uid = kp.kp_eproc.e_ucred.cr_uid;
    return true;
}

static void handle_open_files(int cfd, pid_t pid, uid_t caller_uid) {
    if (pid < 0) {
        sysmond_resp_hdr_t err = { SYSMOND_MAGIC, SYSMOND_VERSION, EINVAL, 0 };
        write_full(cfd, &err, sizeof(err));
        return;
    }
    if (caller_uid != 0) {
        uid_t target_uid = (uid_t)-1;
        if (!lookup_process_uid(pid, &target_uid)) {
            sysmond_resp_hdr_t err = { SYSMOND_MAGIC, SYSMOND_VERSION, ESRCH, 0 };
            write_full(cfd, &err, sizeof(err));
            return;
        }
        if (target_uid != caller_uid) {
            sysmond_resp_hdr_t err = { SYSMOND_MAGIC, SYSMOND_VERSION, EPERM, 0 };
            write_full(cfd, &err, sizeof(err));
            return;
        }
    }

    char *out = NULL;
    size_t outLen = 0, outCap = 0;

    if (pid >= 0) {
        int bufSz = proc_pidinfo(pid, PROC_PIDLISTFDS, 0, NULL, 0);
        if (bufSz > 0) {
            struct proc_fdinfo *fds = (struct proc_fdinfo *)malloc((size_t)bufSz);
            if (fds) {
                int got = proc_pidinfo(pid, PROC_PIDLISTFDS, 0, fds, bufSz);
                int n = (got > 0) ? (got / (int)sizeof(struct proc_fdinfo)) : 0;
                char line[512];
                for (int i = 0; i < n; i++) {
                    int32_t fd = fds[i].proc_fd;
                    uint32_t ftype = fds[i].proc_fdtype;
                    if (ftype == PROX_FDTYPE_VNODE) {
                        struct vnode_fdinfowithpath vfi;
                        memset(&vfi, 0, sizeof(vfi));
                        int vsz = proc_pidfdinfo(pid, fd, PROC_PIDFDVNODEPATHINFO, &vfi, (int)sizeof(vfi));
                        if (vsz > 0 && vfi.pvip.vip_path[0] != '\0') {
                            snprintf(line, sizeof(line), "fd %d: %s\n", fd, vfi.pvip.vip_path);
                        } else {
                            snprintf(line, sizeof(line), "fd %d: vnode\n", fd);
                        }
                    } else if (ftype == PROX_FDTYPE_SOCKET) {
                        struct socket_fdinfo sfi;
                        memset(&sfi, 0, sizeof(sfi));
                        int ssz = proc_pidfdinfo(pid, fd, PROC_PIDFDSOCKETINFO, &sfi, (int)sizeof(sfi));
                        if (ssz > 0) {
                            int fam = sfi.psi.soi_family;
                            if (fam == AF_UNIX) {
                                const char *upath = sfi.psi.soi_proto.pri_un.unsi_addr.ua_sun.sun_path;
                                if (upath[0] != '\0')
                                    snprintf(line, sizeof(line), "fd %d: unix %s\n", fd, upath);
                                else
                                    snprintf(line, sizeof(line), "fd %d: unix socket\n", fd);
                            } else if (fam == AF_INET) {
                                char lip[INET_ADDRSTRLEN] = "0.0.0.0";
                                inet_ntop(AF_INET, &sfi.psi.soi_proto.pri_in.insi_laddr.ina_46.i46a_addr4, lip, sizeof(lip));
                                int lport = ntohs((uint16_t)sfi.psi.soi_proto.pri_in.insi_lport);
                                snprintf(line, sizeof(line), "fd %d: %s %s:%d\n", fd,
                                         sfi.psi.soi_protocol == IPPROTO_TCP ? "tcp" :
                                         (sfi.psi.soi_protocol == IPPROTO_UDP ? "udp" : "inet"),
                                         lip, lport);
                            } else {
                                snprintf(line, sizeof(line), "fd %d: socket (family %d)\n", fd, fam);
                            }
                        } else {
                            snprintf(line, sizeof(line), "fd %d: socket\n", fd);
                        }
                    } else if (ftype == PROX_FDTYPE_PIPE) {
                        snprintf(line, sizeof(line), "fd %d: pipe\n", fd);
                    } else if (ftype == PROX_FDTYPE_KQUEUE) {
                        snprintf(line, sizeof(line), "fd %d: kqueue\n", fd);
                    } else {
                        snprintf(line, sizeof(line), "fd %d: type %u\n", fd, ftype);
                    }
                    append_str(&out, &outLen, &outCap, line);
                }
                free(fds);
            }
        }
    }

    sysmond_resp_hdr_t hdr = {
        SYSMOND_MAGIC,
        SYSMOND_VERSION,
        0u,
        (uint32_t)outLen
    };
    if (write_full(cfd, &hdr, sizeof(hdr)) && outLen > 0) {
        write_full(cfd, out, outLen);
    }
    free(out);
}

static void *client_worker(void *arg) {
    int cfd = (int)(intptr_t)arg;
    struct timeval tv = { 2, 0 };
    setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(cfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    uid_t caller_uid = (uid_t)-1;
    gid_t caller_gid = (gid_t)-1;
    bool have_peer = (getpeereid(cfd, &caller_uid, &caller_gid) == 0);

    sysmond_req_t req;
    if (read_full(cfd, &req, sizeof(req)) &&
        req.magic == SYSMOND_MAGIC &&
        req.version == SYSMOND_VERSION) {
        if (req.op == SYSMOND_OP_SNAPSHOT) {
            handle_snapshot(cfd);
        } else if (req.op == SYSMOND_OP_OPEN_FILES) {
            if (!have_peer) {
                sysmond_resp_hdr_t err = { SYSMOND_MAGIC, SYSMOND_VERSION, EPERM, 0 };
                write_full(cfd, &err, sizeof(err));
            } else {
                handle_open_files(cfd, (pid_t)req.pid, caller_uid);
            }
        } else {
            sysmond_resp_hdr_t err = { SYSMOND_MAGIC, SYSMOND_VERSION, EINVAL, 0 };
            write_full(cfd, &err, sizeof(err));
        }
    }
    close(cfd);

    pthread_mutex_lock(&g_clients_lock);
    if (g_active_clients > 0) g_active_clients--;
    pthread_mutex_unlock(&g_clients_lock);
    return NULL;
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);

    int lfd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (lfd < 0) {
        perror("eden-sysmond: socket");
        return 1;
    }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strlcpy(addr.sun_path, SYSMOND_SOCK_PATH, sizeof(addr.sun_path));

    unlink(SYSMOND_SOCK_PATH);
    if (bind(lfd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        perror("eden-sysmond: bind");
        close(lfd);
        return 1;
    }
    chmod(SYSMOND_SOCK_PATH, 0666);

    if (listen(lfd, 16) != 0) {
        perror("eden-sysmond: listen");
        unlink(SYSMOND_SOCK_PATH);
        close(lfd);
        return 1;
    }

    while (!g_stop) {
        int cfd = accept(lfd, NULL, NULL);
        if (cfd < 0) {
            if (errno == EINTR) continue;
            break;
        }

        pthread_mutex_lock(&g_clients_lock);
        if (g_active_clients >= SYSMOND_MAX_CLIENTS) {
            pthread_mutex_unlock(&g_clients_lock);
            sysmond_resp_hdr_t busy = { SYSMOND_MAGIC, SYSMOND_VERSION, EBUSY, 0 };
            write_full(cfd, &busy, sizeof(busy));
            close(cfd);
            continue;
        }
        g_active_clients++;
        pthread_mutex_unlock(&g_clients_lock);

        pthread_t tid;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        if (pthread_create(&tid, &attr, client_worker, (void *)(intptr_t)cfd) != 0) {
            pthread_attr_destroy(&attr);
            pthread_mutex_lock(&g_clients_lock);
            if (g_active_clients > 0) g_active_clients--;
            pthread_mutex_unlock(&g_clients_lock);
            close(cfd);
            continue;
        }
        pthread_attr_destroy(&attr);
    }

    close(lfd);
    unlink(SYSMOND_SOCK_PATH);
    return 0;
}
