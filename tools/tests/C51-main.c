// SPDX-License-Identifier: MPL-2.0
// C51 dyld/Mach-O parity probe. Reads the fixture corpus in <dir>, prints
// deterministic FACTS lines (pure file parsing), then loads each fixture in a
// forked child and prints one CASE line per fixture (LOADED/FAILED/SIGNAL).
// Corpus dir occurrences in messages are normalised to @DIR@ so host and guest
// output compare directly.
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <mach-o/fixup-chains.h>
#include <mach-o/loader.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static const char* gDir;
static char gDirReal[4096];

struct fixture {
    const char* name;
    const char* sym;   // symbol to call after dlopen, or NULL
    const char* openAs; // dlopen string when it differs from the corpus file name
};

// Fixtures present in the corpus. Good ones export the symbol; malformed ones
// are expected to fail (the CASE line records how).
static const struct fixture kFixtures[] = {
    {"good-arm64-11.dylib", "c51_call", NULL},
    {"good-arm64-12.dylib", "c51_call", NULL},
    {"good-arm64-13.dylib", "c51_call", NULL},
    {"good-arm64-14.dylib", "c51_call", NULL},
    {"good-arm64-15.dylib", "c51_call", NULL},
    {"good-arm64-26.dylib", "c51_call", NULL},
    {"good-arm64e-11.dylib", "c51_call", NULL},
    {"good-arm64e-26.dylib", "c51_call", NULL},
    {"good-classic.dylib", "c51_call", NULL},
    {"good-weak.dylib", "c51_weak_result", NULL},
    {"good-reexport.dylib", "c51_dep", NULL},
    {"sub/librp.dylib", NULL, NULL},
    {"sub2/librp2.dylib", NULL, "@rpath/librp2.dylib"},
    {"good-unsigned.dylib", "c51_call", NULL},
    {"good-modified.dylib", "c51_call", NULL},
    {"bad-magic.dylib", NULL, NULL},
    {"bad-ncmds.dylib", NULL, NULL},
    {"bad-sizeofcmds.dylib", NULL, NULL},
    {"bad-cmdsize-zero.dylib", NULL, NULL},
    {"bad-cmdsize-huge.dylib", NULL, NULL},
    {"truncated.dylib", NULL, NULL},
    {"chained-dataoff-bad.dylib", NULL, NULL},
    {"chained-datasize-bad.dylib", NULL, NULL},
    {"chained-starts-bad.dylib", NULL, NULL},
    {"chained-segoff-bad.dylib", NULL, NULL},
    {"chained-cmd-gone.dylib", NULL, NULL},
    {"codesig-cmd-gone.dylib", NULL, NULL},
    {"codesig-dataoff-bad.dylib", NULL, NULL},
    {"dylib-name-bad.dylib", NULL, NULL},
    {"minos-99.dylib", NULL, NULL},
    {"platform-ios.dylib", NULL, NULL},
    {"platform-zero.dylib", NULL, NULL},
    {"segment-fileoff-bad.dylib", NULL, NULL},
};

#define NFIX ((int)(sizeof(kFixtures) / sizeof(kFixtures[0])))

static void normalize(char* s) {
    const char* patterns[2] = {gDirReal, gDir};
    for (int p = 0; p < 2; p++) {
        const char* pat = patterns[p];
        size_t plen = strlen(pat);
        if (plen == 0) continue;
        char* hit;
        while ((hit = strstr(s, pat)) != NULL) {
            size_t rest = strlen(hit + plen);
            if (plen >= 5) {
                memmove(hit + 5, hit + plen, rest + 1);
                memcpy(hit, "@DIR@", 5);
            } else {
                memmove(hit, hit + plen, rest + 1);
            }
        }
    }
    // ASLR addresses: 0x + 7 or more hex digits (flags like 0x0002 stay).
    char* q = s;
    while ((q = strstr(q, "0x")) != NULL) {
        char* h = q + 2;
        int n = 0;
        while ((h[n] >= '0' && h[n] <= '9') || (h[n] >= 'a' && h[n] <= 'f')) n++;
        if (n >= 7) {
            memmove(q + 6, h + n, strlen(h + n) + 1);
            memcpy(q + 2, "ADDR", 4);
            q += 6;
        } else {
            q = h + n;
        }
    }
    for (char* r = s; *r; r++) if (*r == '\n' || *r == '\r') *r = ' ';
}

static void oneline(char* s) {
    for (char* q = s; *q; q++) if (*q == '\n' || *q == '\r') *q = ' ';
}

static uint32_t rd32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint16_t rd16(const uint8_t* p) { uint16_t v; memcpy(&v, p, 2); return v; }

static void printVersion(const char* tag, uint32_t v) {
    printf(" %s=%u.%u.%u", tag, v >> 16, (v >> 8) & 0xff, v & 0xff);
}

static uint8_t* readFile(const char* path, size_t* outLen) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long n = ftell(f);
    if (n < 0) { fclose(f); return NULL; }
    rewind(f);
    uint8_t* b = malloc((size_t)n ? (size_t)n : 1);
    if (!b) { fclose(f); return NULL; }
    size_t got = fread(b, 1, (size_t)n, f);
    fclose(f);
    *outLen = got;
    return b;
}

static void facts(const char* name) {
    char path[4096];
    snprintf(path, sizeof(path), "%s/%s", gDir, name);
    size_t len = 0;
    uint8_t* d = readFile(path, &len);
    printf("FACT %s", name);
    if (!d || len < 32) {
        printf(" read=0 size=%zu\n", len);
        free(d);
        return;
    }
    uint32_t magic = rd32(d);
    if (magic != 0xfeedfacf) {
        printf(" magic=0x%08x size=%zu\n", magic, len);
        free(d);
        return;
    }
    uint32_t ncmds = rd32(d + 16);
    printf(" ncmds=%u size=%zu", ncmds, len);
    size_t off = 32;
    int64_t chained = -1;
    int classic = 0, sig = 0, platform = -1, minos = -1;
    uint32_t cputype = rd32(d + 4);
    uint32_t subtype = rd32(d + 8);
    uint32_t filetype = rd32(d + 12);
    printf(" cputype=0x%x subtype=0x%x filetype=%u", cputype, subtype, filetype);
    for (uint32_t i = 0; i < ncmds && off + 8 <= len; i++) {
        if (off + 8 > len) break;
        uint32_t cmd = rd32(d + off), cs = rd32(d + off + 4);
        if (cs < 8 || off + cs > len) break;
        if (cmd == LC_BUILD_VERSION && cs >= 24) {
            platform = (int)rd32(d + off + 8);
            minos = (int)rd32(d + off + 12);
        } else if (cmd == LC_DYLD_INFO_ONLY) {
            classic = 1;
        } else if (cmd == LC_DYLD_CHAINED_FIXUPS && cs >= 16) {
            uint32_t dataoff = rd32(d + off + 8);
            uint32_t datasize = rd32(d + off + 12);
            if ((size_t)dataoff + 32 <= len && datasize >= 32) {
                uint32_t starts = rd32(d + dataoff + 4);
                size_t sb = (size_t)dataoff + starts;
                if (sb + 4 <= len) {
                    uint32_t segCount = rd32(d + sb);
                    chained = 0;
                    for (uint32_t s = 0; s < segCount && sb + 8 + 4 * s <= len; s++) {
                        uint32_t so = rd32(d + sb + 4 + 4 * s);
                        if (!so) continue;
                        size_t si = sb + so;
                        if (si + 8 <= len) chained = rd16(d + si + 6);
                    }
                }
            }
        } else if (cmd == LC_CODE_SIGNATURE && cs >= 16) {
            sig = (int)rd32(d + off + 12);
        }
        off += cs;
    }
    printf(" chained=%lld classic=%d sig=%d", (long long)chained, classic, sig);
    if (platform >= 0) printf(" platform=%d", platform);
    if (minos >= 0) printVersion("minos", (uint32_t)minos);
    printf("\n");
    free(d);
}

static void selfFacts(void) {
    printf("SELF images_ge2=%d", _dyld_image_count() >= 2 ? 1 : 0);
    const char* me = _dyld_get_image_name(0);
    printf(" main=%s", me ? strrchr(me, '/') ? strrchr(me, '/') + 1 : me : "(null)");
    typedef bool (*contains_t)(const char*);
    contains_t contains = (contains_t)dlsym(RTLD_DEFAULT, "dyld_shared_cache_contains_path");
    if (contains) {
        printf(" cache-libsystem=%d cache-bogus=%d", contains("/usr/lib/libSystem.B.dylib") ? 1 : 0,
               contains("/usr/lib/libC51NoSuch.dylib") ? 1 : 0);
    } else {
        printf(" cache-spi=absent");
    }
    printf("\n");
}

static void runCase(const struct fixture* fx) {
    char path[4096];
    snprintf(path, sizeof(path), "%s/%s", gDir, fx->name);
    fflush(stdout);
    int pfd[2];
    if (pipe(pfd) != 0) { printf("CASE %s PIPEFAIL\n", fx->name); return; }
    pid_t pid = fork();
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], 2);
        close(pfd[1]);
        signal(SIGSEGV, SIG_DFL);
        signal(SIGBUS, SIG_DFL);
        signal(SIGILL, SIG_DFL);
        signal(SIGABRT, SIG_DFL);
        signal(SIGFPE, SIG_DFL);
        alarm(5);
        const char* openPath = fx->openAs ? fx->openAs : path;
        void* h = dlopen(openPath, RTLD_NOW);
        if (h == NULL) {
            const char* e = dlerror();
            char buf[4096];
            snprintf(buf, sizeof(buf), "%s", e ? e : "(null)");
            oneline(buf);
            normalize(buf);
            printf("CASE %s FAILED err=%s\n", fx->name, buf);
        } else if (fx->sym != NULL) {
            int (*fn)(void) = (int (*)(void))dlsym(h, fx->sym);
            if (fn == NULL) {
                printf("CASE %s LOADED nosym=%s\n", fx->name, fx->sym);
            } else {
                printf("CASE %s LOADED %s=%d\n", fx->name, fx->sym, fn());
            }
        } else {
            printf("CASE %s LOADED\n", fx->name);
        }
        fflush(stdout);
        _exit(0);
    }
    close(pfd[1]);
    char err[8192];
    ssize_t n = 0, got;
    while (n < (ssize_t)sizeof(err) - 1 && (got = read(pfd[0], err + n, sizeof(err) - 1 - n)) > 0) n += got;
    err[n > 0 ? n : 0] = 0;
    close(pfd[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    if (WIFSIGNALED(st)) {
        int sig = WTERMSIG(st);
        printf("CASE %s %s %d\n", fx->name, sig == SIGALRM ? "TIMEOUT" : "SIGNAL", sig);
    } else if (WEXITSTATUS(st) != 0) {
        printf("CASE %s EXIT %d\n", fx->name, WEXITSTATUS(st));
    }
    if (n > 0) {
        char* nl = strchr(err, '\n');
        if (nl) *nl = 0;
        oneline(err);
        normalize(err);
        printf("STDERR %s %s\n", fx->name, err);
    }
}

int main(int argc, char** argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: %s <corpus-dir>\n", argv[0]);
        return 2;
    }
    gDir = argv[1];
    if (realpath(gDir, gDirReal) == NULL) gDirReal[0] = 0;
    printf("C51-START\n");
    for (int i = 0; i < NFIX; i++) facts(kFixtures[i].name);
    selfFacts();
    for (int i = 0; i < NFIX; i++) runCase(&kFixtures[i]);
    printf("C51-END\n");
    fflush(stdout);
    return 0;
}
