/* warmvm-agent: tiny guest exec agent for tools/warmvm. Eden-original.
   Daemon polls request dirs, execs, returns stdout/stderr/rc as files
   (ESP/file transport) and as base64 console frames (serial transport).
   Modes: daemon | xfer <b64file> <dest> | enqueue <id> | have <path> | probe */
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE 1
#include <sys/types.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

#define WW_TMPDIR "/private/tmp/.warmvm"
#define WW_CACHE WW_TMPDIR "/cache"
#define WW_ESPMP "/warmvm"
#define WW_ESPIN WW_ESPMP "/inbox"
#define WW_MAXOUT (64u * 1024u * 1024u)
#define WW_MAXCONSOLE (1024u * 1024u)

/* Layout mirrors Kernel/Extensions/msdosfs/msdosfs.kextproj/msdosfs.kmodproj/msdosfsmount.h:257. */
struct ww_msdosfs_args {
    char *fspec;
    uid_t uid;
    gid_t gid;
    mode_t mask;
    uint32_t flags;
    uint32_t magic;
    int32_t secondsWest;
    uint8_t label[64];
};
#define WW_MSDOS_MAGIC 0xe4eff301u

static FILE *logf;
static void wlog(const char *fmt, ...) {
    va_list ap; char buf[1024];
    va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    if (logf) { fprintf(logf, "warmvm-agent: %s\n", buf); fflush(logf); }
    fprintf(stderr, "WARMVM-LOG %s\n", buf); fflush(stderr);
}
static void die(const char *m) { wlog("fatal: %s: %s", m, strerror(errno)); _exit(1); }

/* ---------- base64 ---------- */
static const char b64tab[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static int b64val(int c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62; if (c == '/') return 63; return -1;
}
static uint8_t *b64dec(const char *in, size_t len, size_t *outlen) {
    size_t cap = len * 3 / 4 + 4, n = 0; int acc = 0, nbits = 0;
    uint8_t *out = malloc(cap);
    if (!out) return NULL;
    for (size_t i = 0; i < len; i++) {
        int v = b64val((unsigned char)in[i]);
        if (v < 0) {
            if (in[i] == '=') break;
            continue;
        }
        acc = (acc << 6) | v; nbits += 6;
        if (nbits >= 8) { nbits -= 8; if (n >= cap) { cap *= 2; out = realloc(out, cap); } out[n++] = (acc >> nbits) & 0xff; }
    }
    *outlen = n; return out;
}
static void b64enc_write(FILE *f, const uint8_t *in, size_t len, const char *prefix) {
    /* emit prefix + 48-byte groups as separate lines so the host can chunk */
    size_t i = 0;
    if (len == 0) { fprintf(f, "%s\n", prefix); return; }
    while (i < len) {
        size_t chunk = len - i < 48 ? len - i : 48;
        char line[80]; size_t o = 0;
        for (size_t j = 0; j < chunk; j += 3) {
            uint32_t v = in[i + j] << 16;
            size_t rem = chunk - j;
            if (rem > 1) v |= in[i + j + 1] << 8;
            if (rem > 2) v |= in[i + j + 2];
            line[o++] = b64tab[(v >> 18) & 63]; line[o++] = b64tab[(v >> 12) & 63];
            line[o++] = rem > 1 ? b64tab[(v >> 6) & 63] : '=';
            line[o++] = rem > 2 ? b64tab[v & 63] : '=';
        }
        line[o] = 0;
        fprintf(f, "%s %s\n", prefix, line);
        i += chunk;
    }
}

/* ---------- small file helpers ---------- */
static uint8_t *readfile(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    size_t cap = 1 << 16, n = 0; uint8_t *b = malloc(cap);
    for (;;) {
        if (n == cap) { cap *= 2; b = realloc(b, cap); }
        size_t r = fread(b + n, 1, cap - n, f);
        n += r; if (r == 0) break;
    }
    fclose(f); *len = n; return b;
}
static int writefile(const char *path, const void *data, size_t len) {
    FILE *f = fopen(path, "wb"); if (!f) return -1;
    if (len && fwrite(data, 1, len, f) != len) { fclose(f); return -1; }
    if (fclose(f)) return -1;
    return 0;
}
static void mkdirp(const char *path) {
    char tmp[512]; snprintf(tmp, sizeof tmp, "%s", path);
    for (char *p = tmp + 1; *p; p++) if (*p == '/') { *p = 0; mkdir(tmp, 0755); *p = '/'; }
    mkdir(tmp, 0755);
}
static int copyfile(const char *src, const char *dst, mode_t mode) {
    size_t len; uint8_t *b = readfile(src, &len);
    if (!b) return -1;
    char parent[512]; snprintf(parent, sizeof parent, "%s", dst);
    char *s = strrchr(parent, '/'); if (s) { *s = 0; mkdirp(parent); }
    int rc = writefile(dst, b, len); free(b);
    if (rc == 0) chmod(dst, mode);
    return rc;
}

/* ---------- request parsing ---------- */
struct req {
    char id[128];
    char *path; char *argvb; char *envb; char *cwdb;
    size_t argvlen, envlen;
    char esp_file[256]; char dest[512];
    int timeout;
};
static int req_get(const char *buf, const char *key, char **val) {
    size_t kl = strlen(key);
    const char *p = buf;
    while (p && *p) {
        const char *eol = strchr(p, '\n');
        size_t ll = eol ? (size_t)(eol - p) : strlen(p);
        if (ll > kl && !strncmp(p, key, kl) && p[kl] == '=') {
            *val = strndup(p + kl + 1, ll - kl - 1);
            return 0;
        }
        p = eol ? eol + 1 : NULL;
    }
    return -1;
}
static uint8_t *req_b64(const char *buf, const char *key, size_t *len) {
    char *v; if (req_get(buf, key, &v)) return NULL;
    uint8_t *r = b64dec(v, strlen(v), len); free(v); return r;
}
static int parse_req(const char *dir, const char *file, struct req *r) {
    char full[1024]; snprintf(full, sizeof full, "%s/%s", dir, file);
    size_t len; uint8_t *b = readfile(full, &len);
    if (!b) return -1;
    char *text = strndup((char *)b, len); free(b);
    memset(r, 0, sizeof *r); r->timeout = 120;
    char *v;
    if (req_get(text, "id", &v)) { free(text); return -1; }
    snprintf(r->id, sizeof r->id, "%s", v); free(v);
    size_t l;
    uint8_t *d;
    if ((d = req_b64(text, "path_b64", &l))) r->path = strndup((char *)d, l), free(d);
    if ((d = req_b64(text, "argv_b64", &l))) { r->argvb = (char *)d; r->argvb[l] = 0; r->argvlen = l; }
    if ((d = req_b64(text, "env_b64", &l))) { r->envb = (char *)d; r->envb[l] = 0; r->envlen = l; }
    if ((d = req_b64(text, "cwd_b64", &l))) r->cwdb = strndup((char *)d, l), free(d);
    if ((d = req_b64(text, "dest_b64", &l))) { snprintf(r->dest, sizeof r->dest, "%.*s", (int)l, d); free(d); }
    if (!req_get(text, "esp_file", &v)) { snprintf(r->esp_file, sizeof r->esp_file, "%s", v); free(v); }
    if (!req_get(text, "timeout", &v)) { r->timeout = atoi(v); free(v); }
    free(text);
    return r->path || r->esp_file[0] ? 0 : -1;
}
static void free_req(struct req *r) { free(r->path); free(r->argvb); free(r->envb); free(r->cwdb); }

/* ---------- exec ---------- */
struct buf { uint8_t *p; size_t n, cap; int trunc; };
static void bufput(struct buf *b, const uint8_t *d, size_t n) {
    if (b->n + n > WW_MAXOUT) { b->trunc = 1; n = WW_MAXOUT > b->n ? WW_MAXOUT - b->n : 0; }
    if (b->n + n > b->cap) { b->cap = (b->n + n) * 2 + 4096; b->p = realloc(b->p, b->cap); }
    memcpy(b->p + b->n, d, n); b->n += n;
}
static int exec_capture(struct req *r, const char *inboxdir, struct buf *out, struct buf *err,
                        int *rc, int *sig) {
    char pathbuf[1024];
    const char *path = r->path;
    /* payload: settle esp_file into cache (or dest) before exec */
    if (r->esp_file[0]) {
        char src[1024]; snprintf(src, sizeof src, "%s/%s", inboxdir, r->esp_file);
        const char *dst = r->dest[0] ? r->dest : NULL;
        char cachep[1024];
        if (!dst) { snprintf(cachep, sizeof cachep, "%s/%s", WW_CACHE, r->esp_file); dst = cachep; }
        struct stat ss, sd;
        int need = stat(dst, &sd) || stat(src, &ss) || sd.st_size != ss.st_size;
        if (need && copyfile(src, dst, 0755)) { wlog("payload copy failed %s -> %s: %s", src, dst, strerror(errno)); return -1; }
        if (!r->dest[0]) { snprintf(pathbuf, sizeof pathbuf, "%s", dst); path = pathbuf; }
    }
    if (!path || !path[0]) return -1;
    /* argv: NUL-separated blob or [path] */
    char **argv; size_t argc = 0, argcap = 16;
    argv = malloc(argcap * sizeof *argv);
    if (r->argvb) { for (size_t i = 0; i < r->argvlen;) { if (argc == argcap) { argcap *= 2; argv = realloc(argv, argcap * sizeof *argv); } argv[argc++] = r->argvb + i; i += strlen(argv[argc - 1]) + 1; } }
    else { argv[argc++] = (char *)path; }
    argv[argc] = NULL;
    if (argc == 0) { argv[0] = (char *)path; argv[1] = NULL; }
    /* env: newline-separated NAME=VALUE blob over a base env */
    extern char **environ;
    size_t envcap = 32, envn = 0; char **envp = malloc(envcap * sizeof *envp);
    const char *base[] = {"PATH=/usr/local/bin:/usr/libexec:/bin:/usr/bin:/sbin:/usr/sbin", "HOME=/root", "USER=root", "LOGNAME=root", "TERM=dumb", NULL};
    for (int i = 0; base[i]; i++) envp[envn++] = (char *)base[i];
    if (r->envb) for (size_t i = 0; i < r->envlen;) { size_t l = strlen(r->envb + i); if (envn + 1 >= envcap) { envcap *= 2; envp = realloc(envp, envcap * sizeof *envp); } envp[envn++] = r->envb + i; i += l + 1; }
    envp[envn] = NULL;
    (void)environ;
    int op[2], ep[2];
    if (pipe(op) || pipe(ep)) return -1;
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) { dup2(devnull, 0); }
        dup2(op[1], 1); dup2(ep[1], 2);
        close(op[0]); close(op[1]); close(ep[0]); close(ep[1]);
        if (r->cwdb && r->cwdb[0]) chdir(r->cwdb);
        const char *cand[8]; int nc = 0;
        if (strchr(path, '/')) cand[nc++] = path;
        else {
            static char resolved[1024];
            const char *dirs[] = {"/usr/local/bin", "/usr/libexec", "/bin", "/usr/bin", "/sbin", "/usr/sbin", NULL};
            for (int i = 0; dirs[i]; i++) {
                snprintf(resolved, sizeof resolved, "%s/%s", dirs[i], path);
                if (access(resolved, X_OK) == 0) { cand[nc++] = strdup(resolved); break; }
            }
            if (!nc) cand[nc++] = path;
        }
        execve(cand[0], argv, envp);
        _exit(127);
    }
    close(op[1]); close(ep[1]);
    struct pollfd pf[2] = {{op[0], POLLIN, 0}, {ep[0], POLLIN, 0}};
    int openfds = 2; double start = 0;
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); start = ts.tv_sec + ts.tv_nsec / 1e9;
    while (openfds > 0) {
        double now; clock_gettime(CLOCK_MONOTONIC, &ts); now = ts.tv_sec + ts.tv_nsec / 1e9;
        if (now - start > r->timeout) { kill(-pid, SIGKILL); break; }
        int pr = poll(pf, 2, 100);
        if (pr <= 0) continue;
        for (int i = 0; i < 2; i++) {
            if (pf[i].fd < 0 || !(pf[i].revents & (POLLIN | POLLHUP | POLLERR))) continue;
            uint8_t tmp[65536]; ssize_t n = read(pf[i].fd, tmp, sizeof tmp);
            if (n > 0) bufput(i ? err : out, tmp, (size_t)n);
            else if (n == 0) { close(pf[i].fd); pf[i].fd = -1; openfds--; }
        }
    }
    for (int i = 0; i < 2; i++) if (pf[i].fd >= 0) close(pf[i].fd);
    int st; pid_t w;
    do { w = waitpid(pid, &st, 0); } while (w < 0 && errno == EINTR);
    *rc = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    *sig = WIFSIGNALED(st) ? WTERMSIG(st) : 0;
    free(argv); free(envp);
    return 0;
}

/* ---------- request handling ---------- */
static void handle_req(const char *dir, const char *file) {
    struct req r;
    if (parse_req(dir, file, &r)) { wlog("bad req %s/%s", dir, file); return; }
    char runf[1024]; snprintf(runf, sizeof runf, "%s/%s", dir, file);
    char claim[1024]; snprintf(claim, sizeof claim, "%s.run", runf);
    if (rename(runf, claim)) { free_req(&r); return; }
    wlog("exec id=%s path=%s", r.id, r.path ? r.path : r.esp_file);
    struct buf out = {0}, err = {0}; int rc = -1, sig = 0;
    int xrc = exec_capture(&r, dir, &out, &err, &rc, &sig);
    if (xrc) { rc = sig = 0; const char *m = "warmvm-agent: exec setup failed\n"; bufput(&err, (const uint8_t *)m, strlen(m)); rc = 126; }
    char p[1024], hdr[256];
    snprintf(p, sizeof p, "%s/%s.out", dir, r.id); writefile(p, out.p, out.n);
    snprintf(p, sizeof p, "%s/%s.err", dir, r.id); writefile(p, err.p, err.n);
    snprintf(hdr, sizeof hdr, "rc=%d\nsignal=%d\ntrunc=%d\n%s", rc, sig, out.trunc || err.trunc,
             r.esp_file[0] && r.dest[0] ? "" : "");
    snprintf(p, sizeof p, "%s/%s.rc", dir, r.id); writefile(p, hdr, strlen(hdr));
    /* console framing (serial transport + command completion signal) */
    printf("WARMVM-BEGIN %s\n", r.id);
    char pre[160];
    size_t co = out.n > WW_MAXCONSOLE ? WW_MAXCONSOLE : out.n;
    size_t ce = err.n > WW_MAXCONSOLE ? WW_MAXCONSOLE : err.n;
    snprintf(pre, sizeof pre, "WARMVM-OUT %s", r.id); b64enc_write(stdout, out.p, co, pre);
    snprintf(pre, sizeof pre, "WARMVM-ERR %s", r.id); b64enc_write(stdout, err.p, ce, pre);
    printf("WARMVM-END %s rc=%d sig=%d\n", r.id, rc, sig);
    fflush(stdout);
    unlink(claim);
    free(out.p); free(err.p); free_req(&r);
}
static void scan_dir(const char *dir) {
    DIR *d = opendir(dir); if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        size_t l = strlen(e->d_name);
        if (l > 4 && !strcmp(e->d_name + l - 4, ".req")) handle_req(dir, e->d_name);
    }
    closedir(d);
}

/* ---------- ESP mount ---------- */
static int esp_mounted;
static void try_esp(void) {
    mkdir(WW_ESPMP, 0755);
    DIR *d = opendir("/dev"); if (!d) return;
    char names[64][64]; int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) && n < 64) {
        if (!strncmp(e->d_name, "disk", 4)) snprintf(names[n++], 64, "%s", e->d_name);
    }
    closedir(d);
    for (int i = 0; i < n && !esp_mounted; i++) {
        char dev[128]; snprintf(dev, sizeof dev, "/dev/%s", names[i]);
        for (int ro = 0; ro < 2 && !esp_mounted; ro++) {
            struct ww_msdosfs_args a; memset(&a, 0, sizeof a);
            a.fspec = dev; a.uid = 0; a.gid = 0; a.mask = 0755;
            a.magic = WW_MSDOS_MAGIC;
            if (mount("msdos", WW_ESPMP, ro ? MNT_RDONLY : 0, &a) == 0) {
                char tag[256]; snprintf(tag, sizeof tag, "%s/tag", WW_ESPMP);
                if (access(tag, F_OK) == 0) { esp_mounted = 1; wlog("esp mounted dev=%s ro=%d", dev, ro); }
                else { unmount(WW_ESPMP, MNT_FORCE); }
            }
        }
    }
    if (esp_mounted) { mkdir(WW_ESPIN, 0755); mkdir(WW_ESPMP "/outbox", 0755); }
}

static int daemon_main(void) {
    if (!getenv("WARMVM_AGENT_NOCONSOLE")) {
        int cfd = open("/dev/console", O_RDWR);
        if (cfd >= 0) { dup2(cfd, 1); dup2(cfd, 2); if (cfd > 2) close(cfd); }
    }
    mkdirp(WW_TMPDIR); mkdirp(WW_CACHE);
    logf = fopen("/private/var/log/warmvm-agent.log", "a");
    if (!logf) logf = fopen("/tmp/warmvm-agent.log", "a");
    setvbuf(stdout, NULL, _IOLBF, 0); setvbuf(stderr, NULL, _IOLBF, 0);
    signal(SIGPIPE, SIG_IGN); signal(SIGHUP, SIG_IGN);
    if (!getenv("WARMVM_AGENT_NOESP")) try_esp();
    char ready[256];
    snprintf(ready, sizeof ready, "WARMVM-AGENT-READY esp=%d", esp_mounted);
    wlog("%s", ready);
    if (esp_mounted) {
        char rf[256]; snprintf(rf, sizeof rf, "%s/agent.ready", WW_ESPMP "/outbox");
        writefile(rf, "ready\n", 6);
    }
    for (;;) {
        if (esp_mounted) scan_dir(WW_ESPIN);
        scan_dir(WW_TMPDIR);
        usleep(100000);
    }
    return 0;
}

/* ---------- one-shot modes ---------- */
static int xfer_main(const char *b64file, const char *dest) {
    size_t blen; uint8_t *b = readfile(b64file, &blen);
    if (!b) die("xfer read");
    size_t len; uint8_t *d = b64dec((char *)b, blen, &len); free(b);
    if (!d) die("xfer decode");
    char parent[1024]; snprintf(parent, sizeof parent, "%s", dest);
    char *s = strrchr(parent, '/'); if (s) { *s = 0; mkdirp(parent); }
    char tmp[1200]; snprintf(tmp, sizeof tmp, "%s.tmp%ld", dest, (long)getpid());
    if (writefile(tmp, d, len)) die("xfer write");
    chmod(tmp, 0755);
    if (rename(tmp, dest)) die("xfer rename");
    printf("XFEROK %zu\n", len); fflush(stdout);
    free(d);
    return 0;
}
static int enqueue_main(const char *id) {
    size_t cap = 1 << 16, n = 0; uint8_t *b = malloc(cap);
    for (;;) { if (n == cap) { cap *= 2; b = realloc(b, cap); } ssize_t r = read(0, b + n, cap - n); if (r <= 0) break; n += (size_t)r; }
    size_t len; uint8_t *d = b64dec((char *)b, n, &len); free(b);
    if (!d) return 1;
    mkdirp(WW_TMPDIR);
    char fin[512], tmp[512];
    snprintf(fin, sizeof fin, "%s/%s.req", WW_TMPDIR, id);
    snprintf(tmp, sizeof tmp, "%s.tmp%ld", fin, (long)getpid());
    if (writefile(tmp, d, len)) return 1;
    free(d);
    return rename(tmp, fin) ? 1 : 0;
}
static int probe_main(void) {
    try_esp();
    printf("WARMVM-PROBE esp=%d\n", esp_mounted); fflush(stdout);
    return 0;
}
int main(int argc, char **argv) {
    if (argc >= 2 && !strcmp(argv[1], "daemon")) return daemon_main();
    if (argc >= 4 && !strcmp(argv[1], "xfer")) return xfer_main(argv[2], argv[3]);
    if (argc >= 3 && !strcmp(argv[1], "enqueue")) return enqueue_main(argv[2]);
    if (argc >= 3 && !strcmp(argv[1], "have")) return access(argv[2], F_OK) ? 1 : 0;
    if (argc >= 2 && !strcmp(argv[1], "probe")) return probe_main();
    fprintf(stderr, "usage: warmvm-agent daemon|xfer <b64> <dest>|enqueue <id>|have <path>|probe\n");
    return 2;
}
