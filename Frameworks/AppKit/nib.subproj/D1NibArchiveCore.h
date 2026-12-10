/* Clean-room NIBArchive reader, implemented from Docs/specs/nib-archive.md.
 *
 * Pure C so the host probe (tools/tests/D1-nibdump.c) and the in-guest decoder
 * (NSNibArchiveDecoder.m) compile the exact same byte-walking logic and produce
 * identical output.  Interoperability facts only; no Apple code.
 */
#ifndef D1_NIBARCHIVE_CORE_H
#define D1_NIBARCHIVE_CORE_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint32_t classIndex;
    uint32_t firstValue;
    uint32_t valueCount;
} D1ObjectEntry;

typedef struct {
    uint32_t keyRef;      /* index into key table */
    uint8_t  type;        /* 0..10 (spec 1.5) */
    uint32_t offset;      /* byte offset of payload in the archive */
    uint32_t payloadLen;  /* decoded payload length (bytes for type 8) */
} D1ValueEntry;

typedef struct {
    uint32_t nameLen;     /* includes terminating NUL (spec 1.6) */
    const unsigned char *name;
    uint32_t fallbackCount;
    uint32_t fallbacksOffset;
} D1ClassEntry;

struct D1Archive {
    const unsigned char *data;
    uint32_t len;

    uint32_t formatVersion, coderVersion;
    uint32_t objectCount, objectOffset;
    uint32_t keyCount, keyOffset;
    uint32_t valueCount, valueOffset;
    uint32_t classCount, classOffset;
    int      hasLNETrailer;

    D1ObjectEntry *objects;
    const unsigned char **keys;
    uint32_t *keyLens;
    D1ValueEntry *values;
    D1ClassEntry *classes;
};
typedef struct D1Archive D1Archive;

static int d1_le32(const unsigned char *p) {
    return (int)((uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                 ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

static int d1_le16(const unsigned char *p) {
    return (int)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

/* VInt32: seven data bits per byte, little-endian significance, high bit of
 * the last byte set (spec 1.2).  Returns 0 and advances *pp past the encoded
 * bytes on success; -1 on a truncated/overlong encoding. */
static int d1_vint(const unsigned char *data, uint32_t len,
                   uint32_t *pos, uint32_t *out) {
    uint64_t value = 0;
    int shift = 0;
    unsigned char b;
    do {
        if (*pos >= len || shift > 28) return -1;
        b = data[(*pos)++];
        value |= (uint64_t)(b & 0x7f) << shift;
        shift += 7;
    } while (!(b & 0x80));
    *out = (uint32_t)value;
    return 0;
}

static int d1_in_range(uint32_t off, uint64_t need, uint32_t len) {
    return ((uint64_t)off + need <= (uint64_t)len);
}

/* Parse all four tables with bounds checks. Returns 0 on success, -1 if the
 * bytes are not a well-formed NIBArchive. */
static int d1_archive_parse(D1Archive *a, const unsigned char *data, uint32_t len) {
    uint32_t p, i;
    memset(a, 0, sizeof(*a));
    if (len < 50 || memcmp(data, "NIBArchive", 10) != 0) return -1;
    a->data = data;
    a->len = len;
    a->formatVersion = (uint32_t)d1_le32(data + 10);
    a->coderVersion  = (uint32_t)d1_le32(data + 14);
    a->objectCount   = (uint32_t)d1_le32(data + 18);
    a->objectOffset  = (uint32_t)d1_le32(data + 22);
    a->keyCount      = (uint32_t)d1_le32(data + 26);
    a->keyOffset     = (uint32_t)d1_le32(data + 30);
    a->valueCount    = (uint32_t)d1_le32(data + 34);
    a->valueOffset   = (uint32_t)d1_le32(data + 38);
    a->classCount    = (uint32_t)d1_le32(data + 42);
    a->classOffset   = (uint32_t)d1_le32(data + 46);

    if (a->objectOffset < 50 || a->objectOffset > len) return -1;
    if (a->keyOffset < a->objectOffset || a->keyOffset > len) return -1;
    if (a->valueOffset < a->keyOffset || a->valueOffset > len) return -1;
    if (a->classOffset < a->valueOffset || a->classOffset > len) return -1;
    if (len - a->classOffset >= 4 &&
        memcmp(data + len - 4, "LNE\0", 4) == 0) a->hasLNETrailer = 1;

    /* Objects table: three VInt32 per entry (spec 1.3). */
    a->objects = (D1ObjectEntry *)calloc(a->objectCount ? a->objectCount : 1,
                                         sizeof(D1ObjectEntry));
    p = a->objectOffset;
    for (i = 0; i < a->objectCount; i++) {
        if (d1_vint(data, len, &p, &a->objects[i].classIndex) != 0 ||
            d1_vint(data, len, &p, &a->objects[i].firstValue) != 0 ||
            d1_vint(data, len, &p, &a->objects[i].valueCount) != 0) {
            free(a->objects); a->objects = NULL; return -1;
        }
        if (a->objects[i].classIndex >= a->classCount ||
            (uint64_t)a->objects[i].firstValue + a->objects[i].valueCount > a->valueCount) {
            free(a->objects); a->objects = NULL; return -1;
        }
    }
    if (p > a->keyOffset) { free(a->objects); a->objects = NULL; return -1; }

    /* Key-name table: VInt32 length then bytes (spec 1.4). */
    a->keys = (const unsigned char **)calloc(a->keyCount ? a->keyCount : 1,
                                             sizeof(*a->keys));
    a->keyLens = (uint32_t *)calloc(a->keyCount ? a->keyCount : 1,
                                    sizeof(uint32_t));
    p = a->keyOffset;
    for (i = 0; i < a->keyCount; i++) {
        uint32_t n;
        if (d1_vint(data, len, &p, &n) != 0 || !d1_in_range(p, n, len)) {
            free(a->objects); free(a->keys); free(a->keyLens);
            a->objects = NULL; a->keys = NULL; a->keyLens = NULL; return -1;
        }
        a->keys[i] = data + p;
        a->keyLens[i] = n;
        p += n;
    }
    if (p > a->valueOffset) {
        free(a->objects); free(a->keys); free(a->keyLens);
        a->objects = NULL; a->keys = NULL; a->keyLens = NULL; return -1;
    }

    /* Coder-value table: VInt32 key ref, type byte, payload (spec 1.5). */
    a->values = (D1ValueEntry *)calloc(a->valueCount ? a->valueCount : 1,
                                       sizeof(D1ValueEntry));
    p = a->valueOffset;
    for (i = 0; i < a->valueCount; i++) {
        uint32_t n;
        if (d1_vint(data, len, &p, &a->values[i].keyRef) != 0 || p >= len) {
            free(a->objects); free(a->keys); free(a->keyLens); free(a->values);
            a->objects = NULL; a->keys = NULL; a->keyLens = NULL; a->values = NULL;
            return -1;
        }
        if (a->values[i].keyRef >= a->keyCount) {
            /* A few malformed archives use an out-of-range key; keep parsing
             * but the dump will render it as an index, never dereference. */
        }
        a->values[i].type = data[p++];
        switch (a->values[i].type) {
            case 0: n = 1; break;
            case 1: n = 2; break;
            case 2: n = 4; break;
            case 3: n = 8; break;
            case 4: case 5: case 9: n = 0; break;
            case 6: n = 4; break;
            case 7: n = 8; break;
            case 8:
                if (d1_vint(data, len, &p, &n) != 0) n = (uint32_t)-1;
                break;
            case 10: n = 4; break;
            default:
                free(a->objects); free(a->keys); free(a->keyLens); free(a->values);
                a->objects = NULL; a->keys = NULL; a->keyLens = NULL; a->values = NULL;
                return -1;
        }
        if (n == (uint32_t)-1 || !d1_in_range(p, n, len)) {
            free(a->objects); free(a->keys); free(a->keyLens); free(a->values);
            a->objects = NULL; a->keys = NULL; a->keyLens = NULL; a->values = NULL;
            return -1;
        }
        a->values[i].offset = p;
        a->values[i].payloadLen = n;
        p += n;
    }
    if (p > a->classOffset) {
        free(a->objects); free(a->keys); free(a->keyLens); free(a->values);
        a->objects = NULL; a->keys = NULL; a->keyLens = NULL; a->values = NULL;
        return -1;
    }

    /* Class-name table (spec 1.6). */
    a->classes = (D1ClassEntry *)calloc(a->classCount ? a->classCount : 1,
                                        sizeof(D1ClassEntry));
    p = a->classOffset;
    for (i = 0; i < a->classCount; i++) {
        uint32_t n, f, j;
        if (d1_vint(data, len, &p, &n) != 0 ||
            d1_vint(data, len, &p, &f) != 0 ||
            !d1_in_range(p, (uint64_t)f * 4 + n, len)) {
            free(a->objects); free(a->keys); free(a->keyLens); free(a->values); free(a->classes);
            a->objects = NULL; a->keys = NULL; a->keyLens = NULL;
            a->values = NULL; a->classes = NULL; return -1;
        }
        a->classes[i].nameLen = n;
        a->classes[i].name = data + p + (uint64_t)f * 4;
        a->classes[i].fallbackCount = f;
        a->classes[i].fallbacksOffset = p;
        p += (uint64_t)f * 4 + n;
        for (j = 0; j < f; j++) {
            uint32_t idx = (uint32_t)d1_le32(data + a->classes[i].fallbacksOffset + j * 4);
            if (idx >= a->classCount) {
                free(a->objects); free(a->keys); free(a->keyLens); free(a->values); free(a->classes);
                a->objects = NULL; a->keys = NULL; a->keyLens = NULL;
                a->values = NULL; a->classes = NULL; return -1;
            }
        }
    }
    return 0;
}

static void d1_archive_free(D1Archive *a) {
    free(a->objects); free((void *)a->keys); free(a->keyLens);
    free(a->values); free(a->classes);
    memset(a, 0, sizeof(*a));
}

/* Render a byte string: printable ASCII verbatim (with \\ and \" escaped),
 * everything else as \xHH.  Identical in host and guest. */
static void d1_emit_escaped(FILE *out, const unsigned char *s, uint32_t n) {
    uint32_t i;
    for (i = 0; i < n; i++) {
        unsigned char c = s[i];
        if (c == '\\' || c == '"') { fputc('\\', out); fputc(c, out); }
        else if (c >= 0x20 && c < 0x7f) fputc(c, out);
        else fprintf(out, "\\x%02x", c);
    }
}

static const char *d1_type_name(uint8_t t) {
    static const char *names[] = {
        "int8", "int16", "int32", "int64", "false", "true",
        "float", "double", "bytes", "nil", "reference"
    };
    return (t < 11) ? names[t] : "unknown";
}

/* Dump the decoded tree of one archive.  Layout:
 *   NIBARCHIVE format=<u> coder=<u> objects=<u> keys=<u> values=<u> classes=<u> trailer=<none|LNE>
 *   CLASS <i> <escaped-name> fallbacks=[<i>,...]
 *   KEY <i> <escaped-key>
 *   OBJ <i> class=<escaped-name> values=<u>
 *   VAL key=<escaped-key> type=<name> value=<rendered>
 *   ...
 *   END
 */
static void d1_archive_dump(FILE *out, const unsigned char *data, uint32_t len) {
    D1Archive a;
    uint32_t i, j;
    if (d1_archive_parse(&a, data, len) != 0) {
        fprintf(out, "NIBARCHIVE ERROR\nEND\n");
        return;
    }
    fprintf(out, "NIBARCHIVE format=%u coder=%u objects=%u keys=%u values=%u classes=%u trailer=%s\n",
            a.formatVersion, a.coderVersion, a.objectCount, a.keyCount,
            a.valueCount, a.classCount, a.hasLNETrailer ? "LNE" : "none");
    for (i = 0; i < a.classCount; i++) {
        fprintf(out, "CLASS %u ", i);
        d1_emit_escaped(out, a.classes[i].name, a.classes[i].nameLen);
        fprintf(out, " fallbacks=[");
        for (j = 0; j < a.classes[i].fallbackCount; j++) {
            uint32_t idx = (uint32_t)d1_le32(a.data + a.classes[i].fallbacksOffset + j * 4);
            if (j) fprintf(out, ",");
            fprintf(out, "%u", idx);
        }
        fprintf(out, "]\n");
    }
    for (i = 0; i < a.keyCount; i++) {
        fprintf(out, "KEY %u ", i);
        d1_emit_escaped(out, a.keys[i], a.keyLens[i]);
        fputc('\n', out);
    }
    for (i = 0; i < a.objectCount; i++) {
        const D1ObjectEntry *o = &a.objects[i];
        fprintf(out, "OBJ %u class=", i);
        d1_emit_escaped(out, a.classes[o->classIndex].name,
                        a.classes[o->classIndex].nameLen);
        fprintf(out, " values=%u\n", o->valueCount);
        for (j = 0; j < o->valueCount; j++) {
            const D1ValueEntry *v = &a.values[o->firstValue + j];
            const unsigned char *p = a.data + v->offset;
            fprintf(out, "VAL key=");
            if (v->keyRef < a.keyCount)
                d1_emit_escaped(out, a.keys[v->keyRef], a.keyLens[v->keyRef]);
            else
                fprintf(out, "?%u", v->keyRef);
            fprintf(out, " type=%s value=", d1_type_name(v->type));
            switch (v->type) {
                case 0: fprintf(out, "%d", (int)(int8_t)p[0]); break;
                case 1: fprintf(out, "%d", (int)(int16_t)(uint16_t)d1_le16(p)); break;
                case 2: fprintf(out, "%d", (int)(int32_t)(uint32_t)d1_le32(p)); break;
                case 3: {
                    uint32_t lo = (uint32_t)d1_le32(p), hi = (uint32_t)d1_le32(p + 4);
                    fprintf(out, "%lld", (long long)(((int64_t)(uint64_t)hi << 32) | lo));
                    break;
                }
                case 4: fprintf(out, "false"); break;
                case 5: fprintf(out, "true"); break;
                case 6: fprintf(out, "0x%08x", (unsigned)(uint32_t)d1_le32(p)); break;
                case 7: {
                    uint32_t lo = (uint32_t)d1_le32(p), hi = (uint32_t)d1_le32(p + 4);
                    fprintf(out, "0x%08x%08x", (unsigned)hi, (unsigned)lo);
                    break;
                }
                case 8: {
                    uint32_t n = v->payloadLen, k;
                    fprintf(out, "len=%u hex=", n);
                    for (k = 0; k < n; k++) fprintf(out, "%02x", p[k]);
                    break;
                }
                case 9: fprintf(out, "nil"); break;
                case 10: fprintf(out, "%u", (unsigned)(uint32_t)d1_le32(p)); break;
                default: fprintf(out, "?"); break;
            }
            fputc('\n', out);
        }
    }
    fprintf(out, "END\n");
    d1_archive_free(&a);
}

/* FNV-1a 64-bit digest of the full dump, for gates that cannot reliably carry
 * thousands of lines over a shared serial console.  Per-file digests are
 * compared individually, so a single differing nib is still identified. */
static void d1_archive_digest(const unsigned char *data, uint32_t len,
                              uint64_t *hash, uint32_t *lines) {
    FILE *tmp = tmpfile();
    int c;
    uint64_t h = 1469598103934665603ULL;
    uint32_t n = 0;
    if (tmp == NULL) { *hash = 0; *lines = 0; return; }
    d1_archive_dump(tmp, data, len);
    fflush(tmp);
    rewind(tmp);
    while ((c = fgetc(tmp)) != EOF) {
        h ^= (uint64_t)(unsigned char)c;
        h *= 1099511628211ULL;
        if (c == '\n') n++;
    }
    fclose(tmp);
    *hash = h;
    *lines = n;
}

#endif /* D1_NIBARCHIVE_CORE_H */
