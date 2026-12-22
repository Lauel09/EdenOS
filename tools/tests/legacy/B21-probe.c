/* SPDX-License-Identifier: MPL-2.0 */
/* B21 libSystem small-members probe: LOAD/SYM/CALL lines, host golden vs guest. */
#include <dlfcn.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define LINE_MAX_ 512
#define MAX_DIFFS 20
#define MAX_LIBS 16
#define MAX_FIX 64

static void *handles[MAX_LIBS];
static char *libnames[MAX_LIBS];
static int nlibs;

static void *lib_handle(const char *lib) {
    for (int i = 0; i < nlibs; i++)
        if (strcmp(libnames[i], lib) == 0) return handles[i];
    char path[LINE_MAX_];
    snprintf(path, sizeof path, "/usr/lib/system/%s.dylib", lib);
    void *h = dlopen(path, RTLD_LAZY);
    if (nlibs < MAX_LIBS) { libnames[nlibs] = strdup(lib); handles[nlibs] = h; nlibs++; }
    return h;
}

static int load_lib(const char *lib) { return lib_handle(lib) != NULL; }

static int find_sym(const char *lib, const char *sym) {
    void *h = lib_handle(lib);
    return h != NULL && dlsym(h, sym) != NULL;
}

static void fmt_call(const char *lib, const char *fn, char *out, size_t n) {
    void *h = lib_handle(lib);
    void *s = h ? dlsym(h, fn) : NULL;
    if (s == NULL) { snprintf(out, n, "B21 CALL %s %s 0 0 0", lib, fn); return; }
    int p[2];
    if (pipe(p) != 0) { snprintf(out, n, "B21 CALL %s %s 0 0 0", lib, fn); return; }
    pid_t pid = fork();
    if (pid == 0) {
        close(p[0]);
        alarm(1);
        errno = 0;
        long r = ((long (*)(long, long, long, long))s)(0, 0, 0, 0);
        char buf[LINE_MAX_];
        int k = snprintf(buf, sizeof buf, "B21 CALL %s %s %d %d 0", lib, fn, r ? 1 : 0, errno);
        ssize_t w = write(p[1], buf, (size_t)k);
        (void)w;
        _exit(0);
    }
    close(p[1]);
    char buf[LINE_MAX_];
    ssize_t got = read(p[0], buf, sizeof buf - 1);
    int st = 0;
    waitpid(pid, &st, 0);
    close(p[0]);
    if (got > 0) { buf[got] = 0; snprintf(out, n, "%s", buf); }
    else if (WIFSIGNALED(st)) snprintf(out, n, "B21 CALL %s %s 0 0 %d", lib, fn, WTERMSIG(st));
    else snprintf(out, n, "B21 CALL %s %s 0 0 0", lib, fn);
}

static void emit(FILE *in, FILE *out) {
    char line[LINE_MAX_], kind[16], lib[128], name[256];
    while (fgets(line, sizeof line, in)) {
        name[0] = 0;
        if (sscanf(line, "%15s %127s %255s", kind, lib, name) < 2) continue;
        if (strcmp(kind, "LOAD") == 0) fprintf(out, "B21 LOAD %s %d\n", lib, load_lib(lib));
        else if (strcmp(kind, "SYM") == 0 && name[0]) fprintf(out, "B21 SYM %s %s %d\n", lib, name, find_sym(lib, name));
        else if (strcmp(kind, "CALL") == 0 && name[0]) {
            char full[LINE_MAX_];
            fmt_call(lib, name, full, sizeof full);
            fprintf(out, "%s\n", full);
        }
    }
}

static int split_line(const char *line, char *key, size_t kn, char *vals, size_t vn) {
    const char *s[9];
    int l[9];
    int n = 0;
    const char *p = line;
    while (*p && n < 9) {
        while (*p == ' ') p++;
        if (!*p) break;
        const char *e = p;
        while (*e && *e != ' ') e++;
        s[n] = p; l[n] = (int)(e - p); n++; p = e;
    }
    if (n < 3 || l[0] != 3 || strncmp(s[0], "B21", 3) != 0) return 0;
    int k;
    if (l[1] == 4 && strncmp(s[1], "LOAD", 4) == 0) k = 3;
    else if ((l[1] == 3 && strncmp(s[1], "SYM", 3) == 0) || (l[1] == 4 && strncmp(s[1], "CALL", 4) == 0)) k = 4;
    else return 0;
    if (n < k) return 0;
    size_t u = 0;
    key[0] = 0;
    for (int i = 0; i < k; i++) u += (size_t)snprintf(key + u, kn - u, "%s%.*s", i ? " " : "", l[i], s[i]);
    u = 0;
    vals[0] = 0;
    for (int i = k; i < n; i++) u += (size_t)snprintf(vals + u, vn - u, "%s%.*s", i > k ? " " : "", l[i], s[i]);
    return vals[0] != 0;
}

struct fix { char key[LINE_MAX_]; char host[LINE_MAX_]; char guest[LINE_MAX_]; };

int main(int argc, char **argv) {
    if (argc == 3 && strcmp(argv[1], "--emit") == 0) {
        FILE *in = fopen(argv[2], "r");
        if (!in) { fprintf(stderr, "B21: cannot open %s\n", argv[2]); return 2; }
        emit(in, stdout);
        fclose(in);
        return 0;
    }
    if ((argc == 3 || argc == 4) && strcmp(argv[1], "--check") == 0) {
        FILE *g = fopen(argv[2], "r");
        if (!g) { fprintf(stderr, "B21: cannot open %s\n", argv[2]); return 2; }
        static struct fix fixes[MAX_FIX];
        int nfix = 0;
        if (argc == 4) {
            FILE *v = fopen(argv[3], "r");
            if (v) {
                char line[LINE_MAX_];
                while (fgets(line, sizeof line, v) && nfix < MAX_FIX) {
                    char *nl = strchr(line, '\n');
                    if (nl) *nl = 0;
                    if (line[0] == '#' || line[0] == 0) continue;
                    char *arrow = strstr(line, " => ");
                    if (!arrow) continue;
                    *arrow = 0;
                    snprintf(fixes[nfix].guest, LINE_MAX_, "%s", arrow + 4);
                    split_line(line, fixes[nfix].key, LINE_MAX_, fixes[nfix].host, LINE_MAX_);
                    if (fixes[nfix].key[0] && fixes[nfix].host[0]) nfix++;
                }
                fclose(v);
            }
        }
        char line[LINE_MAX_];
        int n = 0, used = 0, diffs = 0;
        while (fgets(line, sizeof line, g)) {
            char *nl = strchr(line, '\n');
            if (nl) *nl = 0;
            char key[LINE_MAX_], vals[LINE_MAX_];
            if (!split_line(line, key, sizeof key, vals, sizeof vals)) continue;
            n++;
            char got[LINE_MAX_];
            char kind[16], lib[128], name[256];
            if (sscanf(line, "B21 %15s %127s %255s", kind, lib, name) < 3) continue;
            if (strcmp(kind, "LOAD") == 0) snprintf(got, sizeof got, "%d", load_lib(lib));
            else if (strcmp(kind, "SYM") == 0) snprintf(got, sizeof got, "%d", find_sym(lib, name));
            else if (strcmp(kind, "CALL") == 0) {
                char full[LINE_MAX_], k2[LINE_MAX_], v2[LINE_MAX_];
                fmt_call(lib, name, full, sizeof full);
                split_line(full, k2, sizeof k2, v2, sizeof v2);
                snprintf(got, sizeof got, "%s", v2);
            } else continue;
            if (strcmp(got, vals) == 0) continue;
            int allowed = 0;
            for (int i = 0; i < nfix; i++)
                if (strcmp(fixes[i].key, key) == 0 && strcmp(fixes[i].host, vals) == 0 && strcmp(fixes[i].guest, got) == 0) { allowed = 1; break; }
            if (allowed) { used++; continue; }
            diffs++;
            if (diffs <= MAX_DIFFS) printf("B21 DIFF %s | host=%s guest=%s\n", key, vals, got);
        }
        fclose(g);
        if (diffs == 0) printf("B21-CHECK PASS n=%d variants=%d\n", n, used);
        else printf("B21-CHECK FAIL n=%d variants=%d diffs=%d\n", n, used, diffs);
        return diffs == 0 ? 0 : 1;
    }
    fprintf(stderr, "usage: B21-probe --emit LIST | --check GOLDEN [VARIANTS]\n");
    return 2;
}
