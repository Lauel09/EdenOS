/* SPDX-License-Identifier: MPL-2.0 */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/sem.h>
#include <sys/shm.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <unistd.h>

static int fails = 0;

static void check_ok(const char *tag, int cond, const char *detail) {
    if (cond) {
        printf("ok %s\n", tag);
    } else {
        printf("FAIL %s (%s)\n", tag, detail ? detail : "");
        fails++;
    }
}

static void check_sysv_sysctls(void) {
    static const char *const names[] = {
        "kern.sysv.shmmin",
        "kern.sysv.shmmax",
        "kern.sysv.shmmni",
        "kern.sysv.shmseg",
        "kern.sysv.shmall",
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        int64_t val = -1;
        size_t len = sizeof(val);
        errno = 0;
        int rc = sysctlbyname(names[i], &val, &len, NULL, 0);
        char buf[128], tag[64];
        snprintf(tag, sizeof(tag), "sysctl.%s", names[i] + 5);
        snprintf(buf, sizeof(buf), "rc=%d errno=%d len=%zu val=%lld", rc, errno, len, (long long)val);
        check_ok(tag, rc == 0 && len == sizeof(int64_t) && val > 0, buf);
    }
}

static void check_coredump_sysctls(void) {
    int coredump = -1;
    size_t len = sizeof(coredump);
    errno = 0;
    int rc = sysctlbyname("kern.coredump", &coredump, &len, NULL, 0);
    char buf[128];
    snprintf(buf, sizeof(buf), "rc=%d errno=%d val=%d", rc, errno, coredump);
    check_ok("sysctl.kern.coredump", rc == 0 && (coredump == 0 || coredump == 1), buf);

    int sugid = -1;
    len = sizeof(sugid);
    errno = 0;
    rc = sysctlbyname("kern.sugid_coredump", &sugid, &len, NULL, 0);
    snprintf(buf, sizeof(buf), "rc=%d errno=%d val=%d", rc, errno, sugid);
    check_ok("sysctl.kern.sugid_coredump", rc == 0 && sugid == 0, buf);

    char corefile[256];
    memset(corefile, 0, sizeof(corefile));
    len = sizeof(corefile);
    errno = 0;
    rc = sysctlbyname("kern.corefile", corefile, &len, NULL, 0);
    snprintf(buf, sizeof(buf), "rc=%d errno=%d val=%s", rc, errno, corefile);
    check_ok("sysctl.kern.corefile", rc == 0 && len > 1 && corefile[0] == '/', buf);
}

static void check_shm_roundtrip(void) {
    long sc = sysconf(_SC_XOPEN_SHM);
    char buf[128];
    snprintf(buf, sizeof(buf), "sc=%ld errno=%d", sc, errno);
    check_ok("sysconf.xopen_shm", sc == 1, buf);

    const size_t seg_sz = 16384;
    errno = 0;
    int shmid = shmget(IPC_PRIVATE, seg_sz, IPC_CREAT | IPC_EXCL | 0600);
    snprintf(buf, sizeof(buf), "shmid=%d errno=%d", shmid, errno);
    check_ok("shm.shmget", shmid >= 0, buf);
    if (shmid < 0) {
        return;
    }

    errno = 0;
    void *addr = shmat(shmid, NULL, 0);
    snprintf(buf, sizeof(buf), "addr=%p errno=%d", addr, errno);
    check_ok("shm.shmat_parent", addr != (void *)-1 && addr != NULL, buf);
    if (addr == (void *)-1 || addr == NULL) {
        (void)shmctl(shmid, IPC_RMID, NULL);
        return;
    }

    volatile uint64_t *words = (volatile uint64_t *)addr;
    words[0] = 0x4544454e53484d31ULL;
    words[1] = 0x1122334455667788ULL;

    struct shmid_ds ds;
    memset(&ds, 0, sizeof(ds));
    errno = 0;
    int ctl_rc = shmctl(shmid, IPC_STAT, &ds);
    snprintf(buf, sizeof(buf), "rc=%d errno=%d segsz=%zu nattch=%u",
             ctl_rc, errno, (size_t)ds.shm_segsz, (unsigned)ds.shm_nattch);
    check_ok("shm.ipc_stat", ctl_rc == 0 && (size_t)ds.shm_segsz >= seg_sz && ds.shm_nattch == 1, buf);

    pid_t pid = fork();
    if (pid == 0) {
        void *caddr = shmat(shmid, NULL, 0);
        if (caddr == (void *)-1 || caddr == NULL) {
            _exit(2);
        }
        volatile uint64_t *cw = (volatile uint64_t *)caddr;
        if (cw[0] != 0x4544454e53484d31ULL || cw[1] != 0x1122334455667788ULL) {
            _exit(3);
        }
        cw[2] = cw[1] ^ 0xdeadbeefcafebabeULL;
        if (shmdt(caddr) != 0) {
            _exit(4);
        }
        _exit(0);
    }

    int status = 0;
    pid_t w = (pid > 0) ? waitpid(pid, &status, 0) : -1;
    snprintf(buf, sizeof(buf), "pid=%d w=%d status=0x%x", (int)pid, (int)w, status);
    check_ok("shm.child_attach_rw",
             w == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0 &&
             words[2] == (0x1122334455667788ULL ^ 0xdeadbeefcafebabeULL),
             buf);

    errno = 0;
    int dt_rc = shmdt((void *)addr);
    snprintf(buf, sizeof(buf), "rc=%d errno=%d", dt_rc, errno);
    check_ok("shm.shmdt", dt_rc == 0, buf);

    errno = 0;
    int rm_rc = shmctl(shmid, IPC_RMID, NULL);
    snprintf(buf, sizeof(buf), "rc=%d errno=%d", rm_rc, errno);
    check_ok("shm.ipc_rmid", rm_rc == 0, buf);
}

int main(void) {
    check_sysv_sysctls();
    check_coredump_sysctls();
    check_shm_roundtrip();
    printf("SUMMARY fails=%d\n", fails);
    return fails == 0 ? 0 : 1;
}
