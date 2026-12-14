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
#define WW_VCON "/dev/virtiocon0"

static char ww_tmp[512] = WW_TMPDIR;
static char ww_cache[512] = WW_CACHE;
static void ww_paths(void) {
    const char *t = getenv("WARMVM_TMPDIR");
    if (t && t[0]) {
        snprintf(ww_tmp, sizeof ww_tmp, "%s", t);
        snprintf(ww_cache, sizeof ww_cache, "%s/cache", t);
    }
}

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
static int parse_req_text(const char *text, struct req *r) {
    memset(r, 0, sizeof *r); r->timeout = 120;
    char *v;
    if (req_get(text, "id", &v)) return -1;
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
    return r->path || r->esp_file[0] ? 0 : -1;
}
static int parse_req(const char *dir, const char *file, struct req *r) {
    char full[1024]; snprintf(full, sizeof full, "%s/%s", dir, file);
    size_t len; uint8_t *b = readfile(full, &len);
    if (!b) return -1;
    char *text = strndup((char *)b, len); free(b);
    int rc = parse_req_text(text, r);
    free(text);
    return rc;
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
        if (!dst) { snprintf(cachep, sizeof cachep, "%s/%s", ww_cache, r->esp_file); dst = cachep; }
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
        signal(SIGPIPE, SIG_DFL);
        signal(SIGHUP, SIG_DFL);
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

/* ---------- virtio console transport ---------- */
/* Frame: "WMV1" magic, u32 type, u32 len (little endian), then len bytes.
   Both ends of the warm-VM link speak this; the device side is
   RavynVirtIOConsole (/dev/virtiocon0). */
#define VF_MAGIC 0x574d5631u
enum {
    VT_PING = 1, VT_PONG = 2,
    VT_XFER = 3, VT_XFEROK = 4,
    VT_EXEC = 5, VT_BEGIN = 6, VT_OUT = 7, VT_ERR = 8, VT_END = 9,
    VT_FETCH = 10, VT_DATA = 11, VT_FETCHOK = 12, VT_ACK = 13, VT_RESTART = 14,
};
/* The console chardev in QEMU silently drops guest->host bytes when the host
 * socket is full (hw/char/virtio-console.c flush_buf, console ports are not
 * throttled). Keep at most this much unacknowledged DATA in flight, and make
 * the stream seq-tagged so the host can ask for a restart after a drop. */
#define VWINDOW (64u * 1024u)
#define VCHUNK  (16u * 1024u)

struct sha256 {
    uint32_t h[8];
    uint64_t len;
    uint8_t buf[64];
    size_t n;
};
static const uint32_t sha_k[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2,
};
static uint32_t ror32(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
static void sha_block(struct sha256 *s, const uint8_t *p) {
    uint32_t w[64], a, b, c, d, e, f, g, h;
    for (int i = 0; i < 16; i++)
        w[i] = ((uint32_t)p[i*4] << 24) | ((uint32_t)p[i*4+1] << 16) | ((uint32_t)p[i*4+2] << 8) | p[i*4+3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ror32(w[i-15], 7) ^ ror32(w[i-15], 18) ^ (w[i-15] >> 3);
        uint32_t s1 = ror32(w[i-2], 17) ^ ror32(w[i-2], 19) ^ (w[i-2] >> 10);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    a=s->h[0]; b=s->h[1]; c=s->h[2]; d=s->h[3]; e=s->h[4]; f=s->h[5]; g=s->h[6]; h=s->h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = ror32(e, 6) ^ ror32(e, 11) ^ ror32(e, 25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t t1 = h + S1 + ch + sha_k[i] + w[i];
        uint32_t S0 = ror32(a, 2) ^ ror32(a, 13) ^ ror32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    s->h[0]+=a; s->h[1]+=b; s->h[2]+=c; s->h[3]+=d; s->h[4]+=e; s->h[5]+=f; s->h[6]+=g; s->h[7]+=h;
}
static void sha_init(struct sha256 *s) {
    static const uint32_t iv[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                                   0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    memcpy(s->h, iv, sizeof iv); s->len = 0; s->n = 0;
}
static void sha_update(struct sha256 *s, const void *data, size_t len) {
    const uint8_t *p = data;
    s->len += len;
    while (len) {
        size_t take = 64 - s->n; if (take > len) take = len;
        memcpy(s->buf + s->n, p, take);
        s->n += take; p += take; len -= take;
        if (s->n == 64) { sha_block(s, s->buf); s->n = 0; }
    }
}
static void sha_final(struct sha256 *s, uint8_t out[32]) {
    uint64_t bits = s->len * 8;
    uint8_t pad = 0x80;
    sha_update(s, &pad, 1);
    pad = 0;
    while (s->n != 56) sha_update(s, &pad, 1);
    uint8_t l[8];
    for (int i = 0; i < 8; i++) l[i] = (uint8_t)(bits >> (56 - i * 8));
    sha_update(s, l, 8);
    for (int i = 0; i < 8; i++) {
        out[i*4] = (uint8_t)(s->h[i] >> 24); out[i*4+1] = (uint8_t)(s->h[i] >> 16);
        out[i*4+2] = (uint8_t)(s->h[i] >> 8); out[i*4+3] = (uint8_t)s->h[i];
    }
}
static void hex32(const uint8_t *in, char out[65]) {
    static const char hx[] = "0123456789abcdef";
    for (int i = 0; i < 32; i++) { out[i*2] = hx[in[i] >> 4]; out[i*2+1] = hx[in[i] & 15]; }
    out[64] = 0;
}

static int vfd = -1;
static uint8_t vrxbuf[65536];
static size_t vrxlen;

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static double vnow(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}
static int vread_full(void *dst, size_t n) {
    uint8_t *p = dst;
    double deadline = vnow() + 30.0;
    while (n) {
        if (vrxlen) {
            size_t take = vrxlen < n ? vrxlen : n;
            memcpy(p, vrxbuf, take);
            memmove(vrxbuf, vrxbuf + take, vrxlen - take);
            vrxlen -= take; p += take; n -= take;
            continue;
        }
        ssize_t r = read(vfd, vrxbuf, sizeof vrxbuf);
        if (r > 0) { vrxlen = (size_t)r; continue; }
        if (r < 0 && errno == EINTR) continue;
        if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            if (vnow() > deadline) return -1;
            usleep(2000);
            continue;
        }
        return -1;
    }
    return 0;
}
static int vwrite_full(const void *src, size_t n) {
    const uint8_t *p = src;
    double deadline = vnow() + 30.0;
    while (n) {
        ssize_t r = write(vfd, p, n);
        if (r > 0) { p += r; n -= (size_t)r; continue; }
        if (r < 0 && errno == EINTR) continue;
        if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            if (vnow() > deadline) return -1;
            usleep(1000);
            continue;
        }
        return -1;
    }
    return 0;
}
static void vconsume(size_t n) {
    if (n >= vrxlen) { vrxlen = 0; return; }
    memmove(vrxbuf, vrxbuf + n, vrxlen - n);
    vrxlen -= n;
}
static int vwrite_frame(uint32_t type, const void *payload, size_t len) {
    uint8_t h[12];
    wr32(h, VF_MAGIC); wr32(h + 4, type); wr32(h + 8, (uint32_t)len);
    if (vwrite_full(h, sizeof h)) return -1;
    return len ? vwrite_full(payload, len) : 0;
}
/* Drop bytes until the stream starts with VF_MAGIC; 1 when aligned, 0 when
 * only a possible split magic (<= 3 bytes) is left. Keeps the link usable
 * after a misaligned frame instead of failing it. */
static int vresync(void) {
    size_t i = 0;
    while (i + 4 <= vrxlen) {
        if (rd32(vrxbuf + i) == VF_MAGIC) {
            if (i) {
                memmove(vrxbuf, vrxbuf + i, vrxlen - i);
                vrxlen -= i;
            }
            return 1;
        }
        i++;
    }
    if (vrxlen > 3) {
        size_t keep = 3;
        memmove(vrxbuf, vrxbuf + vrxlen - keep, keep);
        vrxlen = keep;
    }
    return 0;
}

static void vdrain(uint32_t n) {
    uint8_t buf[4096];
    while (n) {
        size_t take = n < sizeof buf ? n : sizeof buf;
        if (vread_full(buf, take)) return;
        n -= (uint32_t)take;
    }
}
static int vreply_text(uint32_t type, const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    return vwrite_frame(type, buf, strlen(buf));
}

static int vhandle_xfer(uint32_t len) {
    uint8_t pre[2], sz[40];
    char dest[1024];
    uint32_t consumed = 0;
    uint64_t size, left;
    struct sha256 sh;
    uint8_t digest[32];
    char hex[65];
    int err = 0;

    if (len < 2 + 40) { vdrain(len); return vreply_text(VT_XFEROK, "err short"); }
    if (vread_full(pre, 2)) return -1;
    consumed += 2;
    uint32_t dl = (uint32_t)pre[0] | ((uint32_t)pre[1] << 8);
    if (dl >= sizeof dest || len < 2 + dl + 40) { vdrain(len - consumed); return vreply_text(VT_XFEROK, "err dest"); }
    if (vread_full(dest, dl)) return -1;
    consumed += dl;
    dest[dl] = 0;
    if (vread_full(sz, sizeof sz)) return -1;
    consumed += 40;
    size = 0;
    for (int i = 7; i >= 0; i--) size = (size << 8) | sz[i];
    if (len - consumed != size) { vdrain(len - consumed); return vreply_text(VT_XFEROK, "err size"); }

    char parent[1024]; snprintf(parent, sizeof parent, "%s", dest);
    char *sl = strrchr(parent, '/'); if (sl) { *sl = 0; mkdirp(parent); }
    char tmp[1200]; snprintf(tmp, sizeof tmp, "%s.tmp%ld", dest, (long)getpid());
    FILE *f = fopen(tmp, "wb");
    sha_init(&sh);
    left = size;
    while (left) {
        uint8_t buf[65536];
        size_t chunk = left < sizeof buf ? (size_t)left : sizeof buf;
        if (vread_full(buf, chunk)) { err = 1; break; }
        consumed += (uint32_t)chunk;
        sha_update(&sh, buf, chunk);
        if (f && fwrite(buf, 1, chunk, f) != chunk) err = 1;
        left -= chunk;
    }
    if (len > consumed) vdrain(len - consumed);
    if (f) { if (fclose(f)) err = 1; }
    sha_final(&sh, digest);
    hex32(digest, hex);
    if (err || memcmp(digest, sz + 8, 32)) { unlink(tmp); return vreply_text(VT_XFEROK, "err write %llu", (unsigned long long)size); }
    chmod(tmp, 0755);
    if (rename(tmp, dest)) { unlink(tmp); return vreply_text(VT_XFEROK, "err rename"); }
    return vreply_text(VT_XFEROK, "ok %llu %s", (unsigned long long)size, hex);
}

static int vhandle_exec(uint32_t len) {
    if (len > 65536) { vdrain(len); return vreply_text(VT_END, "? 126 0"); }
    char *text = malloc(len + 1);
    if (!text) { vdrain(len); return -1; }
    if (vread_full(text, len)) { free(text); return -1; }
    text[len] = 0;
    struct req r;
    if (parse_req_text(text, &r)) { free(text); return vreply_text(VT_END, "? 126 0"); }
    free(text);
    struct buf out = {0}, err = {0};
    int rc = -1, sig = 0;
    if (exec_capture(&r, ww_tmp, &out, &err, &rc, &sig)) {
        rc = 126; sig = 0;
        const char *m = "warmvm-agent: exec setup failed\n";
        bufput(&err, (const uint8_t *)m, strlen(m));
    }
    vwrite_frame(VT_BEGIN, r.id, strlen(r.id));
    for (size_t off = 0; off < out.n;) {
        size_t chunk = out.n - off > 65536 ? 65536 : out.n - off;
        if (vwrite_frame(VT_OUT, out.p + off, chunk)) break;
        off += chunk;
    }
    for (size_t off = 0; off < err.n;) {
        size_t chunk = err.n - off > 65536 ? 65536 : err.n - off;
        if (vwrite_frame(VT_ERR, err.p + off, chunk)) break;
        off += chunk;
    }
    vreply_text(VT_END, "%s %d %d", r.id, rc, sig);
    if (rc != 0 || sig != 0 || err.n)
        wlog("exec %s rc=%d sig=%d out=%zu err=%zu", r.id, rc, sig, out.n, err.n);
    free(out.p); free(err.p); free_req(&r);
    return 0;
}

static uint64_t rd64(const uint8_t *p) {
    uint64_t v = 0;
    for (int i = 7; i >= 0; i--) v = (v << 8) | p[i];
    return v;
}
static void wr64(uint8_t *p, uint64_t v) {
    for (int i = 0; i < 8; i++) { p[i] = (uint8_t)v; v >>= 8; }
}

/* Wait for the host's next control frame: ACK advances *acked, RESTART gives
 * the offset to resume from. Returns 0 acked, 1 restart, -1 error/timeout. */
static int vwait_ctl(uint64_t *acked, uint64_t *restart) {
    double deadline = vnow() + 10.0;
    for (;;) {
        if (vrxlen >= 12) {
            uint32_t type, len;
            if (rd32(vrxbuf) != VF_MAGIC) {
                size_t before = vrxlen;
                int aligned = vresync();
                wlog("ctl resync: %zu -> %zu bytes (aligned=%d)", before, vrxlen, aligned);
                continue;
            }
            type = rd32(vrxbuf + 4);
            len = rd32(vrxbuf + 8);
            vconsume(12);
            if ((type == VT_ACK || type == VT_RESTART) && len == 8) {
                uint8_t b[8];
                uint64_t v;
                if (vread_full(b, 8)) return -1;
                v = rd64(b);
                if (type == VT_RESTART) { *restart = v; return 1; }
                if (v > *acked) *acked = v;
                return 0;
            }
            vdrain(len);
            continue;
        }
        if (vrxlen >= sizeof vrxbuf) return -1;
        if (vnow() > deadline) return -1;
        {
            ssize_t r = read(vfd, vrxbuf + vrxlen, sizeof vrxbuf - vrxlen);
            if (r > 0) { vrxlen += (size_t)r; continue; }
            if (r < 0 && errno == EINTR) continue;
            if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) { usleep(200); continue; }
            return -1;
        }
    }
}

static int vhandle_fetch(uint32_t len) {
    uint8_t pl[2], ob[8];
    char path[1024];
    uint32_t dl;
    struct stat sb;
    struct sha256 sh;
    uint8_t digest[32];
    char hex[65];
    uint64_t offset = 0, fsize, acked, pos;
    int fd, ok = 1;

    if (len < 2) { vdrain(len); return vreply_text(VT_FETCHOK, "err short"); }
    if (vread_full(pl, 2)) return -1;
    dl = (uint32_t)pl[0] | ((uint32_t)pl[1] << 8);
    if (dl >= sizeof path || len < 2 + dl) { vdrain(len - 2); return vreply_text(VT_FETCHOK, "err dest"); }
    if (vread_full(path, dl)) return -1;
    path[dl] = 0;
    if (len >= 2 + dl + 8) {
        if (vread_full(ob, 8)) return -1;
        offset = rd64(ob);
    }
    if (len > 2 + dl + 8) vdrain(len - 2 - dl - 8);
    else if (len > 2 + dl) vdrain(len - 2 - dl);
    fd = open(path, O_RDONLY);
    if (fd < 0) {
        wlog("fetch %s failed: %s", path, strerror(errno));
        return vreply_text(VT_FETCHOK, "err open: %s", strerror(errno));
    }
    if (fstat(fd, &sb)) {
        close(fd);
        return vreply_text(VT_FETCHOK, "err stat: %s", strerror(errno));
    }
    fsize = (uint64_t)sb.st_size;
    pos = acked = offset > fsize ? fsize : offset;
    for (;;) {
        int restarted = 0;
        while (ok && pos < fsize) {
            uint8_t buf[8 + VCHUNK];
            size_t want = fsize - pos < VCHUNK ? (size_t)(fsize - pos) : VCHUNK;
            ssize_t r = pread(fd, buf + 8, want, (off_t)pos);
            if (r < 0 && errno == EINTR) continue;
            if (r <= 0) {
                wlog("fetch %s read at %llu: %s", path, (unsigned long long)pos,
                    r ? strerror(errno) : "eof");
                ok = 0;
                break;
            }
            while (pos + (uint64_t)r > acked + VWINDOW) {
                uint64_t restart = 0;
                int w = vwait_ctl(&acked, &restart);
                if (w < 0) {
                    wlog("fetch %s wait failed at %llu", path, (unsigned long long)pos);
                    ok = 0;
                    break;
                }
                if (w == 1) {
                    /* A restart can be stale (sent before frames it asked for
                     * arrived): never move the host's window anchor backwards,
                     * or the resent prefix is discarded and both sides wait. */
                    uint64_t at = restart > fsize ? fsize : restart;
                    pos = at;
                    if (at > acked) acked = at;
                    restarted = 1;
                    break;
                }
            }
            if (!ok || restarted) break;
            wr64(buf, pos);
            if (vwrite_frame(VT_DATA, buf, 8 + (size_t)r)) {
                wlog("fetch %s send failed at %llu", path, (unsigned long long)pos);
                ok = 0;
                break;
            }
            pos += (uint64_t)r;
        }
        if (!ok) break;
        if (restarted) continue;
        /* The tail window must be acknowledged too: FETCHOK before that would
         * let a dropped tail frame end the fetch unrecoverably. */
        if (acked >= fsize) break;
        {
            uint64_t restart = 0;
            int w = vwait_ctl(&acked, &restart);
            if (w < 0) {
                wlog("fetch %s tail wait failed at %llu", path, (unsigned long long)acked);
                ok = 0;
                break;
            }
            if (w == 1) {
                uint64_t at = restart > fsize ? fsize : restart;
                pos = at;
                if (at > acked) acked = at;
            }
        }
    }
    if (ok) {
        sha_init(&sh);
        for (uint64_t o = 0; o < fsize;) {
            uint8_t b[65536];
            size_t want = fsize - o < sizeof b ? (size_t)(fsize - o) : sizeof b;
            ssize_t r = pread(fd, b, want, (off_t)o);
            if (r < 0 && errno == EINTR) continue;
            if (r <= 0) { ok = 0; break; }
            sha_update(&sh, b, (size_t)r);
            o += (uint64_t)r;
        }
    }
    close(fd);
    if (!ok) return vreply_text(VT_FETCHOK, "err stream");
    sha_final(&sh, digest);
    hex32(digest, hex);
    wlog("fetch %s -> %llu bytes", path, (unsigned long long)fsize);
    return vreply_text(VT_FETCHOK, "ok %llu %s", (unsigned long long)fsize, hex);
}

static int vhandle_frame(uint32_t type, uint32_t len) {
    switch (type) {
    case VT_PING:
        vdrain(len);
        return vwrite_frame(VT_PONG, 0, 0);
    case VT_XFER:
        return vhandle_xfer(len);
    case VT_EXEC:
        return vhandle_exec(len);
    case VT_FETCH:
        return vhandle_fetch(len);
    case VT_RESTART:
        vdrain(len);
        return 0;
    default:
        vdrain(len);
        return 0;
    }
}

static void try_virtio(void) {
    const char *path = getenv("WARMVM_VCON_PATH");
    if (!path || !path[0]) path = WW_VCON;
    vfd = open(path, O_RDWR | O_NONBLOCK);
    if (vfd >= 0) wlog("virtio console %s opened", path);
    else wlog("virtio console %s open failed: %s", path, strerror(errno));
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
    ww_paths();
    mkdirp(ww_tmp); mkdirp(ww_cache);
    logf = fopen("/private/var/log/warmvm-agent.log", "a");
    if (!logf) logf = fopen("/tmp/warmvm-agent.log", "a");
    setvbuf(stdout, NULL, _IOLBF, 0); setvbuf(stderr, NULL, _IOLBF, 0);
    signal(SIGPIPE, SIG_IGN); signal(SIGHUP, SIG_IGN);
    if (!getenv("WARMVM_AGENT_NOESP")) try_esp();
    try_virtio();
    char ready[256];
    snprintf(ready, sizeof ready, "WARMVM-AGENT-READY esp=%d virtio=%d", esp_mounted, vfd >= 0);
    wlog("%s", ready);
    if (esp_mounted) {
        char rf[256]; snprintf(rf, sizeof rf, "%s/agent.ready", WW_ESPMP "/outbox");
        writefile(rf, "ready\n", 6);
    }
    for (;;) {
        if (vfd < 0) {
            static int tries;
            if (++tries % 100 == 0) {
                try_virtio();
                if (vfd >= 0)
                    wlog("WARMVM-AGENT-READY esp=%d virtio=1", esp_mounted);
            }
        }
        if (vfd >= 0 && vrxlen < sizeof vrxbuf) {
            ssize_t r = read(vfd, vrxbuf + vrxlen, sizeof vrxbuf - vrxlen);
            if (r > 0) vrxlen += (size_t)r;
            else if (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
                close(vfd); vfd = -1; wlog("virtio console closed: %s", strerror(errno));
            }
            if (vfd >= 0 && vrxlen >= 12) {
                uint32_t type, len;
                static int frame_logs;
                if (rd32(vrxbuf) != VF_MAGIC) {
                    size_t before = vrxlen;
                    int aligned = vresync();
                    wlog("virtio resync: %zu -> %zu bytes (aligned=%d)",
                        before, vrxlen, aligned);
                } else {
                    type = rd32(vrxbuf + 4); len = rd32(vrxbuf + 8);
                    if (frame_logs < 10) { wlog("virtio frame type=%u len=%u", type, len); frame_logs++; }
                    vconsume(12);
                    vhandle_frame(type, len);
                }
            }
        }
        if (esp_mounted) scan_dir(WW_ESPIN);
        scan_dir(ww_tmp);
        usleep(20000);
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
    ww_paths();
    mkdirp(ww_tmp);
    char fin[512], tmp[512];
    snprintf(fin, sizeof fin, "%s/%s.req", ww_tmp, id);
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
