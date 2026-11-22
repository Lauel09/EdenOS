/*-
 * mandoc -- clean-room minimal mdoc/man -> ASCII renderer for ravynOS.
 *
 * Apple's man(1) pipeline uses mandoc(1) to render manual pages.  This is a
 * small clean-room renderer covering the mdoc subset used by the tool pages
 * shipped in the ravynOS tree (.Dt/.Os/.Sh/.Nm/.Nd/.Bd/.Ed/.Bl/.El/.It,
 *.Pp/.PP, font escapes and roff special characters).  Unknown macros are
 * skipped rather than printed, and literal/display blocks are preserved.
 * It accepts the -T/-W/-O flags man.sh passes and can read .gz pages via zlib.
 *
 * Apple: mandoc(1), man(1); mdoc(7) macro syntax (BSD).
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "zlib.h"

static void *
xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p) exit(1);
    return p;
}

static unsigned char *
read_all(FILE *fp, size_t *outlen)
{
    size_t cap = 65536, len = 0;
    unsigned char *b = xmalloc(cap);
    for (;;) {
        if (len == cap) { cap *= 2; b = realloc(b, cap); if (!b) exit(1); }
        size_t n = fread(b + len, 1, cap - len, fp);
        len += n;
        if (n == 0) break;
    }
    if (len == cap) { cap += 1; b = realloc(b, cap); if (!b) exit(1); }
    b[len] = '\0';
    *outlen = len;
    return b;
}

static char *
inflate_gzip(const unsigned char *in, size_t inlen, size_t *outlen)
{
    z_stream z;
    memset(&z, 0, sizeof(z));
    if (inflateInit2(&z, 47) != Z_OK) return NULL;
    size_t cap = inlen * 4 + 65536, len = 0;
    char *out = xmalloc(cap);
    z.next_in = (Bytef *)(uintptr_t)in;
    z.avail_in = (uInt)inlen;
    int r;
    do {
        if (len + 65536 > cap) { cap *= 2; out = realloc(out, cap); if (!out) exit(1); }
        z.next_out = (Bytef *)(out + len);
        z.avail_out = (uInt)(cap - len);
        r = inflate(&z, Z_NO_FLUSH);
        len = cap - z.avail_out;
        if (r == Z_STREAM_END) break;
        if (r != Z_OK && r != Z_BUF_ERROR) { inflateEnd(&z); free(out); return NULL; }
    } while (z.avail_in > 0 || r == Z_BUF_ERROR);
    inflateEnd(&z);
    out[len] = '\0';
    *outlen = len;
    return out;
}

/* Strip roff font/escape sequences and translate common special chars. */
static void
clean(char *s)
{
    char *d = s;
    while (*s) {
        if (*s == '\\') {
            if (s[1] == 'f' && s[2]) { s += 3; continue; }   /* \fB \fR \fP */
            if (!strncmp(s, "\\(en", 4)) { *d++ = '-'; s += 4; continue; }
            if (!strncmp(s, "\\(em", 4)) { *d++ = '-'; s += 4; continue; }
            if (!strncmp(s, "\\(dq", 4) || !strncmp(s, "\\(lq", 4) ||
                !strncmp(s, "\\(rq", 4)) { *d++ = '"'; s += 4; continue; }
            if (!strncmp(s, "\\(bu", 4)) { *d++ = '*'; s += 4; continue; }
            if (!strncmp(s, "\\e", 2)) { *d++ = '\\'; s += 2; continue; }
            if (!strncmp(s, "\\ ", 2)) { *d++ = ' '; s += 2; continue; }
            if (s[1]) { s += 2; continue; }                 /* other \x */
            s++;
            continue;
        }
        *d++ = *s++;
    }
    *d = '\0';
}

static char pagename[64] = "ls";

/* Replace every occurrence of `from` in s with `to` (in place). */
static void
replace_all(char *s, const char *from, const char *to)
{
    char *dst = s;
    size_t fl = strlen(from), tl = strlen(to);
    char tmp[2048];
    size_t n = 0;
    while (*s) {
        if (!strncmp(s, from, fl)) {
            if (n + tl < sizeof(tmp) - 1) { memcpy(tmp + n, to, tl); n += tl; }
            s += fl;
        } else {
            if (n + 1 < sizeof(tmp) - 1) tmp[n++] = *s;
            s++;
        }
    }
    tmp[n] = '\0';
    strcpy(dst, tmp); /* caller buffers are large (line/stack) */
}

/* Render the argument text of a macro: expand nested mdoc tokens. */
static void
emit_args(char *line, const char *macro, const char *prefix)
{
    char buf[2048];
    const char *p = line + strlen(macro);
    while (*p == ' ' || *p == '\t') p++;
    snprintf(buf, sizeof(buf), "%s", p);
    clean(buf);
    /* Nested inline macros used by tool pages. */
    replace_all(buf, "Fl ", "-");
    const char *kw[] = { "Ar ", "Op ", "Pa ", "Li ", "Ic ", "Cm ",
                         "Xr ", "Sy ", "Va ", "Fn ", "Vt ", "Dl ", NULL };
    for (int i = 0; kw[i]; i++) replace_all(buf, kw[i], "");
    /* A bare .Nm expands to the page name. */
    if ((!strcmp(macro, ".Nm") || !strcmp(macro, ".Op")) && !buf[0])
        snprintf(buf, sizeof(buf), "%s", pagename);
    if (!strcmp(macro, ".Op")) {
        printf("%s[%s]\n", prefix ? prefix : "", buf);
        return;
    }
    if (*buf) printf("%s%s\n", prefix ? prefix : "", buf);
}

int
main(int argc, char **argv)
{
    const char *file = NULL;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (a[0] == '-') continue;             /* -Tlint -Wunsupp -Tascii -O... */
        file = a;
    }
    FILE *fp = file ? fopen(file, "rb") : stdin;
    if (!fp) { perror("mandoc: fopen"); return 1; }

    size_t rawlen = 0;
    unsigned char *raw = read_all(fp, &rawlen);
    if (fp != stdin) fclose(fp);
    char *text = (char *)raw;
    size_t tlen = rawlen;
    if (rawlen >= 2 && raw[0] == 0x1f && raw[1] == 0x8b) {
        text = inflate_gzip(raw, rawlen, &tlen);
        if (!text) { fprintf(stderr, "mandoc: bad gzip page\n"); free(raw); return 1; }
    }

    int literal = 0;
    char *save = NULL;
    for (char *line = strtok_r(text, "\n", &save); line;
         line = strtok_r(NULL, "\n", &save)) {
        size_t l = strlen(line);
        if (l && line[l - 1] == '\r') line[l - 1] = '\0';
        if (line[0] == '.') {
            char *sp = strchr(line, ' ');
            size_t mlen = sp ? (size_t)(sp - line) : strlen(line);
            char macro[32];
            size_t m = mlen < sizeof(macro) - 1 ? mlen : sizeof(macro) - 1;
            memcpy(macro, line, m); macro[m] = '\0';
            if (!strcmp(macro, ".\\\"") || !strcmp(macro, ".\\\"") ||
                macro[1] == '\\') {            /* .\" comment */
                continue;
            }
            if (!strcmp(macro, ".Dt") || !strcmp(macro, ".TH")) {
                const char *p = line + strlen(macro);
                while (*p == ' ' || *p == '\t') p++;
                size_t k = 0;
                while (*p && !isspace((unsigned char)*p) && k < sizeof(pagename) - 1)
                    pagename[k++] = (char)tolower((unsigned char)*p++);
                pagename[k] = '\0';
                continue;
            }
            if (!strcmp(macro, ".Dd") || !strcmp(macro, ".Os")) {
                continue;                       /* document header */
            }
            if (!strcmp(macro, ".Sh") || !strcmp(macro, ".SH")) {
                printf("\n");
                emit_args(line, macro, "");
                continue;
            }
            if (!strcmp(macro, ".Bd") || !strcmp(macro, ".nf")) { literal = 1; continue; }
            if (!strcmp(macro, ".Ed") || !strcmp(macro, ".fi")) { literal = 0; continue; }
            if (!strcmp(macro, ".Bl") || !strcmp(macro, ".El")) continue;
            if (!strcmp(macro, ".It")) { emit_args(line, macro, "  "); continue; }
            if (!strcmp(macro, ".Pp") || !strcmp(macro, ".PP") ||
                !strcmp(macro, ".sp") || !strcmp(macro, ".LP")) {
                printf("\n");
                continue;
            }
            if (!strcmp(macro, ".Nm") || !strcmp(macro, ".Nd") ||
                !strcmp(macro, ".Sy") || !strcmp(macro, ".Pa") ||
                !strcmp(macro, ".Fl") || !strcmp(macro, ".Ar") ||
                !strcmp(macro, ".Li") || !strcmp(macro, ".Ic") ||
                !strcmp(macro, ".Cm") || !strcmp(macro, ".Xr") ||
                !strcmp(macro, ".D1") || !strcmp(macro, ".Bd") ||
                !strcmp(macro, ".Op") || !strcmp(macro, ".Vt") ||
                !strcmp(macro, ".Fn") || !strcmp(macro, ".Va")) {
                emit_args(line, macro, "     ");
                continue;
            }
            continue;                           /* unknown macro: skip */
        }
        if (!*line) continue;
        clean(line);
        printf("%s%s\n", literal ? "     " : "     ", line);
    }
    if (text != (char *)raw) free(text);
    free(raw);
    return 0;
}
